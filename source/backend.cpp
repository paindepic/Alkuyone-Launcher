#include "backend.hpp"

#include "config.hpp"
#include "fsutil.hpp"
#include "mcp.hpp"
#include "version.hpp"

#include <switch.h>

#include <arpa/inet.h>
#include <curl/curl.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sstream>
#include <thread>

namespace alkuone {
namespace {

using Clock = std::chrono::steady_clock;

enum class TcpState { Timeout, Open, Refused };

TcpState tcpProbe(const std::string& ip, int port, int timeoutMs, int* outLatencyMs = nullptr) {
    if (port <= 0 || port > 65535) {
        return TcpState::Timeout;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return TcpState::Timeout;
    }
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        close(fd);
        return TcpState::Timeout;
    }

    auto t0 = Clock::now();
    int rc = connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    TcpState state = TcpState::Timeout;
    if (rc == 0) {
        state = TcpState::Open;
    } else if (errno == EINPROGRESS) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(fd, &wfds);
        timeval tv{};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
        if (select(fd + 1, nullptr, &wfds, nullptr, &tv) > 0) {
            int err = 0;
            socklen_t len = sizeof(err);
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0) {
                if (err == 0) {
                    state = TcpState::Open;
                } else if (err == ECONNREFUSED) {
                    state = TcpState::Refused;
                }
            }
        }
    } else if (errno == ECONNREFUSED) {
        state = TcpState::Refused;
    }
    if (state == TcpState::Open && outLatencyMs != nullptr && *outLatencyMs == 0) {
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
        *outLatencyMs = static_cast<int>(ms < 1 ? 1 : ms);
    }
    close(fd);
    return state;
}

bool tcpOpen(const std::string& ip, int port, int timeoutMs, int* outLatencyMs = nullptr) {
    return tcpProbe(ip, port, timeoutMs, outLatencyMs) == TcpState::Open;
}

// Probe several ports of the same host at once. All connections are started in
// parallel (small batches, one select() per batch), so a host that drops packets
// costs one timeout per batch instead of one per port.
std::vector<TcpState> tcpProbeMany(const std::string& ip, const std::vector<int>& ports, int timeoutMs,
                                   std::vector<int>* outLatencies = nullptr) {
    std::vector<TcpState> states(ports.size(), TcpState::Timeout);
    if (outLatencies != nullptr) {
        outLatencies->assign(ports.size(), 0);
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        return states;
    }

    constexpr size_t kBatch = 4; // keep the number of open sockets (and fd_set size) small
    const auto t0 = Clock::now();
    auto recordLatency = [&](size_t idx) {
        if (outLatencies == nullptr) {
            return;
        }
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
        (*outLatencies)[idx] = static_cast<int>(ms < 1 ? 1 : ms);
    };

    for (size_t base = 0; base < ports.size(); base += kBatch) {
        const size_t end = std::min(ports.size(), base + kBatch);
        struct PendingConn {
            int fd;
            size_t idx;
        };
        std::vector<PendingConn> pending;
        for (size_t i = base; i < end; ++i) {
            const int port = ports[i];
            if (port <= 0 || port > 65535) {
                continue;
            }
            int fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd < 0) {
                continue;
            }
            int flags = fcntl(fd, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(fd, F_SETFL, flags | O_NONBLOCK);
            }
            sockaddr_in target = addr;
            target.sin_port = htons(static_cast<uint16_t>(port));
            int rc = connect(fd, reinterpret_cast<sockaddr*>(&target), sizeof(target));
            if (rc == 0) {
                states[i] = TcpState::Open;
                recordLatency(i);
                close(fd);
            } else if (errno == ECONNREFUSED) {
                states[i] = TcpState::Refused;
                close(fd);
            } else if (errno == EINPROGRESS) {
                pending.push_back({ fd, i });
            } else {
                close(fd);
            }
        }
        if (pending.empty()) {
            continue;
        }
        const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);
        while (!pending.empty()) {
            const auto now = Clock::now();
            if (now >= deadline) {
                break;
            }
            const long long remainUs = std::chrono::duration_cast<std::chrono::microseconds>(deadline - now).count();
            fd_set wfds;
            FD_ZERO(&wfds);
            int maxFd = -1;
            for (const auto& e : pending) {
                FD_SET(e.fd, &wfds);
                if (e.fd > maxFd) {
                    maxFd = e.fd;
                }
            }
            timeval tv{};
            tv.tv_sec = static_cast<long>(remainUs / 1000000);
            tv.tv_usec = static_cast<long>(remainUs % 1000000);
            const int sel = select(maxFd + 1, nullptr, &wfds, nullptr, &tv);
            if (sel <= 0) {
                break;
            }
            for (size_t k = 0; k < pending.size();) {
                const PendingConn e = pending[k];
                if (!FD_ISSET(e.fd, &wfds)) {
                    ++k;
                    continue;
                }
                int err = 0;
                socklen_t len = sizeof(err);
                if (getsockopt(e.fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0) {
                    if (err == 0) {
                        states[e.idx] = TcpState::Open;
                        recordLatency(e.idx);
                    } else if (err == ECONNREFUSED || err == ECONNRESET) {
                        states[e.idx] = TcpState::Refused;
                    }
                }
                close(e.fd);
                pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(k));
            }
        }
        for (const auto& e : pending) {
            close(e.fd);
        }
    }
    return states;
}

size_t writeCapture(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    size_t total = size * nmemb;
    if (out->size() + total > 16384) {
        size_t allow = 16384 - out->size();
        out->append(ptr, allow);
        return total; // keep curl happy without storing huge bodies
    }
    out->append(ptr, total);
    return total;
}

struct LanHttpResult {
    bool ok = false; // HTTP response received (any status)
    long status = 0;
    std::string body;
    std::string headers;
};

LanHttpResult lanHttpGet(const std::string& url, bool allowSelfSigned, long timeoutMs = 1500) {
    LanHttpResult res;
    CURL* c = curl_easy_init();
    if (!c) {
        return res;
    }
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeCapture);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &res.body);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, writeCapture);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &res.headers);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, timeoutMs);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, timeoutMs + 700);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Alkuone/" ALKUONE_VERSION);
    if (allowSelfSigned) {
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    // One automatic retry when the first attempt fails at transport level.
    for (int attempt = 0; attempt < 2; ++attempt) {
        res.body.clear();
        res.headers.clear();
        res.status = 0;
        res.ok = curl_easy_perform(c) == CURLE_OK;
        if (res.ok) {
            curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
            break;
        }
        if (attempt == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
    }
    curl_easy_cleanup(c);
    return res;
}

bool probeXmppWebSocket(const std::string& ip, int port, int timeoutMs = 600) {
    if (!tcpOpen(ip, port, timeoutMs)) {
        return false;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return false;
    }
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1 ||
        connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        close(fd);
        return false;
    }

    std::string req = "GET / HTTP/1.1\r\n"
                      "Host: " + ip + "\r\n"
                      "Upgrade: websocket\r\n"
                      "Connection: Upgrade\r\n"
                      "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                      "Sec-WebSocket-Version: 13\r\n"
                      "Sec-WebSocket-Protocol: xmpp\r\n\r\n";
    ssize_t sent = send(fd, req.data(), req.size(), 0);
    bool wsOk = false;
    if (sent > 0) {
        char buf[512] = {};
        ssize_t got = recv(fd, buf, sizeof(buf) - 1, 0);
        if (got > 0) {
            std::string resp = toLower(std::string(buf, static_cast<size_t>(got)));
            if (resp.find("101") != std::string::npos || resp.find("upgrade") != std::string::npos ||
                resp.find("xmpp") != std::string::npos || resp.find("http/1.") != std::string::npos) {
                wsOk = true;
            }
        }
    }
    close(fd);
    return wsOk;
}

void classifyBackend(const std::string& combinedLower, std::string& kind, std::string& name) {
    if (combinedLower.find("retilted") != std::string::npos) {
        kind = "retilted";
        name = "Retilted";
    } else if (combinedLower.find("corev2") != std::string::npos ||
               combinedLower.find("core v2") != std::string::npos ||
               combinedLower.find("core-v2") != std::string::npos) {
        kind = "corev2";
        name = "CoreV2";
    } else if (combinedLower.find("neonite") != std::string::npos) {
        kind = "neonite";
        name = "Neonite";
    } else if (combinedLower.find("lawin") != std::string::npos ||
               combinedLower.find("projectreboot") != std::string::npos ||
               combinedLower.find("reboot") != std::string::npos ||
               combinedLower.find("fortnite") != std::string::npos ||
               combinedLower.find("epic") != std::string::npos ||
               combinedLower.find("lightswitch") != std::string::npos) {
        kind = "lawin";
        name = "LawinServer / Reboot";
    } else if (kind.empty()) {
        kind = "unknown";
        name = "LAN backend";
    }
}

bool looksLikeMcpResponse(const LanHttpResult& r) {
    if (!r.ok) {
        return false;
    }
    if (r.status == 200 || r.status == 401 || r.status == 403) {
        return true;
    }
    if (r.status == 404) {
        std::string b = toLower(r.body);
        return b.find("errorcode") != std::string::npos || b.find("epic") != std::string::npos ||
               b.find("route") != std::string::npos;
    }
    return false;
}

bool hasBackendMarker(const std::string& lower) {
    static const char* kMarkers[] = { "alkuone", "retilted", "corev2", "core v2", "neonite", "lawin",
                                      "reboot",  "fortnite", "epic",   "lightswitch", "xmpp",
                                      "matchmak", "gameserver", "game server" };
    for (const char* m : kMarkers) {
        if (lower.find(m) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Ports commonly used by Fortnite private-server backends (HTTP/MCP and XMPP/matchmaking).
bool isKnownBackendPort(int p) {
    switch (p) {
        case 3551:
        case 5595:
        case 8080:
        case 3000:
        case 8000:
        case 5000:
        case 8081:
        case 8443:
        case 8888:
        case 9000:
        case 9001:
        case 4000:
        case 4567:
        case 5050:
        case 50000:
            return true;
        default:
            return false;
    }
}

// Ports commonly used by Unreal / Fortnite game servers (UDP 7777 in Unreal, TCP probes here).
bool isGamePort(int p) {
    return p == 7777 || p == 7778 || p == 7779 || p == 7770 || p == 7000;
}

std::string buildFromText(const Json& v) {
    if (v.isString()) {
        return normalizeFortniteBuild(v.str());
    }
    if (v.isNumber()) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", v.integer());
        return normalizeFortniteBuild(buf);
    }
    return "";
}

// Fortnite version exposed by a JSON object: explicit build fields, a nested
// fortnite / game / build object or list, and (when allowVersion) the plain
// version / branch fields used by /fortnite/api/version and /api/game-servers.
std::string buildFromObject(const Json& obj, bool allowVersion) {
    if (!obj.isObject()) {
        return "";
    }
    static const char* kBuildKeys[] = { "fortniteVersion", "fortnite_version", "fortniteBuild", "fortnite_build",
                                        "gameVersion",     "game_version",     "gameBuild",     "game_build",
                                        "buildVersion",    "build_version" };
    for (const char* key : kBuildKeys) {
        const Json& value = obj[key];
        const std::string build = value.isObject() ? buildFromObject(value, true) : buildFromText(value);
        if (!build.empty()) {
            return build;
        }
    }
    static const char* kNestedKeys[] = { "fortnite", "game", "build" };
    for (const char* key : kNestedKeys) {
        const Json& nested = obj[key];
        const std::string build = nested.isObject() ? buildFromObject(nested, true) : buildFromText(nested);
        if (!build.empty()) {
            return build;
        }
    }
    const Json& builds = obj["builds"];
    if (builds.isArray()) {
        for (const auto& item : builds.items()) {
            const std::string build = item.isObject() ? buildFromObject(item, true) : buildFromText(item);
            if (!build.empty()) {
                return build;
            }
        }
    }
    if (allowVersion) {
        static const char* kVersionKeys[] = { "version", "branch" };
        for (const char* key : kVersionKeys) {
            const std::string build = buildFromText(obj[key]);
            if (!build.empty()) {
                return build;
            }
        }
    }
    return "";
}

std::string jsonBuildFromRoute(const std::string& url, bool allowSelfSigned, bool allowVersion) {
    LanHttpResult r = lanHttpGet(url, allowSelfSigned, 650);
    if (!r.ok || r.status != 200 || r.body.empty()) {
        return "";
    }
    Json data;
    if (!Json::parse(r.body, data)) {
        return "";
    }
    if (data.isArray()) {
        for (const auto& item : data.items()) {
            const std::string build = item.isObject() ? buildFromObject(item, allowVersion) : buildFromText(item);
            if (!build.empty()) {
                return build;
            }
        }
        return "";
    }
    if (!data.isObject()) {
        return "";
    }
    static const char* kListKeys[] = { "servers", "gameServers", "items", "builds" };
    for (const char* key : kListKeys) {
        const Json& list = data[key];
        if (!list.isArray()) {
            continue;
        }
        for (const auto& item : list.items()) {
            const std::string build = item.isObject() ? buildFromObject(item, allowVersion) : buildFromText(item);
            if (!build.empty()) {
                return build;
            }
        }
    }
    return buildFromObject(data, allowVersion);
}

// Fortnite build served by a backend found on the LAN: the Reboot API routes
// first (/api/health, /api/game-servers, /api/game-server/status), then the
// Lawin / Reboot route /fortnite/api/version. Empty when it does not say.
std::string detectFortniteBuild(const std::string& ip, int httpPort, bool tls) {
    if (httpPort <= 0) {
        return "";
    }
    const std::string base = (tls ? "https://" : "http://") + ip + ":" + std::to_string(httpPort);
    std::string build = jsonBuildFromRoute(base + mcpPaths::kHealth, tls, false);
    if (build.empty()) {
        build = jsonBuildFromRoute(base + mcpPaths::kGameServers, tls, true);
    }
    if (build.empty()) {
        build = jsonBuildFromRoute(base + mcpPaths::kGameServerStatus, tls, true);
    }
    if (build.empty()) {
        build = jsonBuildFromRoute(base + mcpPaths::kFortniteVersion, tls, true);
    }
    return build;
}

} // namespace

std::string getLocalIpAddress() {
    u32 raw = 0;
    if (R_FAILED(nifmGetCurrentIpAddress(&raw)) || raw == 0) {
        return "";
    }
    in_addr addr{};
    addr.s_addr = raw;
    char buf[64] = {};
    if (inet_ntop(AF_INET, &addr, buf, sizeof(buf)) == nullptr) {
        return "";
    }
    return buf;
}

std::string subnetPrefix(const std::string& ipv4) {
    if (!isValidIPv4(ipv4)) {
        return "";
    }
    size_t lastDot = ipv4.find_last_of('.');
    if (lastDot == std::string::npos) {
        return "";
    }
    return ipv4.substr(0, lastDot);
}

bool probeBackendHost(const std::string& ip, BackendInfo& out, int tcpTimeoutMs, int preferredPort,
                      bool thorough) {
    if (!isValidIPv4(ip)) {
        return false;
    }
    out = BackendInfo{};
    out.ip = ip;
    int lat = 0;

    // Every candidate port is probed in parallel batches (discovery first), so an
    // unreachable host costs one timeout per batch instead of one timeout per port.
    std::vector<int> candidates;
    auto addCand = [&candidates](int p) {
        if (p > 0 && p <= 65535 && std::find(candidates.begin(), candidates.end(), p) == candidates.end()) {
            candidates.push_back(p);
        }
    };
    addCand(preferredPort);
    for (int p : { 3551, 5595, 8080, 3000, 8000, 5000, 8081, 8443, 8888, 9000, 9001, 4000, 4567, 5050, 50000, 80,
                   443 }) {
        addCand(p);
    }
    for (int p : { 7777, 7778, 7779, 7770, 7000, 5595 }) {
        addCand(p);
    }

    std::vector<int> testedPorts;
    std::vector<TcpState> testedStates;
    auto getState = [&](int port) -> TcpState {
        for (size_t i = 0; i < testedPorts.size(); ++i) {
            if (testedPorts[i] == port) {
                return testedStates[i];
            }
        }
        return TcpState::Timeout;
    };

    // Quick discovery: on a live LAN host closed ports answer with RST (Refused).
    // Ports 80 / 3551 / 5595 / 443 and the configured port are tested together.
    std::vector<int> discovery = { 80, 3551, 5595, 443 };
    if (preferredPort > 0 && preferredPort != 80 && preferredPort != 3551 && preferredPort != 5595 &&
        preferredPort != 443) {
        discovery.push_back(preferredPort);
    }
    std::vector<int> discoveryLat;
    std::vector<TcpState> discoveryStates = tcpProbeMany(ip, discovery, std::max(40, tcpTimeoutMs), &discoveryLat);
    bool alive = false;
    for (size_t i = 0; i < discovery.size(); ++i) {
        testedPorts.push_back(discovery[i]);
        testedStates.push_back(discoveryStates[i]);
        if (discoveryStates[i] == TcpState::Open && lat == 0 && discoveryLat[i] > 0) {
            lat = discoveryLat[i];
        }
        if (discoveryStates[i] != TcpState::Timeout) {
            alive = true;
        }
    }
    if (!alive) {
        if (!thorough) {
            return false;
        }
        // The configured host may drop the discovery ports (firewall): test every candidate.
        alive = true;
    }
    (void)alive;

    // Remaining candidates, still in parallel batches; closed ports settle at once.
    std::vector<int> rest;
    for (int p : candidates) {
        if (std::find(testedPorts.begin(), testedPorts.end(), p) == testedPorts.end()) {
            rest.push_back(p);
        }
    }
    const int probeTimeout = thorough ? 150 : 90;
    std::vector<int> restLat;
    std::vector<TcpState> restStates = tcpProbeMany(ip, rest, probeTimeout, &restLat);
    for (size_t i = 0; i < rest.size(); ++i) {
        testedPorts.push_back(rest[i]);
        testedStates.push_back(restStates[i]);
        if (restStates[i] == TcpState::Open && lat == 0 && restLat[i] > 0) {
            lat = restLat[i];
        }
    }
    out.latencyMs = lat;

    std::vector<int> openPorts;
    for (int p : candidates) {
        if (getState(p) == TcpState::Open) {
            openPorts.push_back(p);
        }
    }
    if (openPorts.empty()) {
        return false;
    }

    // Prefer the configured port, then common backend ports, then the rest.
    std::stable_sort(openPorts.begin(), openPorts.end(), [preferredPort](int a, int b) {
        auto rank = [preferredPort](int p) {
            if (p == preferredPort) return 0;
            if (p == 3551) return 1;
            if (p == 5595) return 2;
            if (isKnownBackendPort(p)) return 3;
            if (p == 7777) return 4;
            if (isGamePort(p)) return 5;
            if (p == 80) return 6;
            if (p == 443) return 7;
            return 8;
        };
        return rank(a) < rank(b);
    });

    std::string combined;
    bool anyHttp = false;
    bool gameOnly = false;

    for (int p : openPorts) {
        if (p == 443) {
            continue; // TLS checked below
        }
        if (isGamePort(p) && p != preferredPort) {
            // Dedicated game ports rarely speak HTTP: do not wait on them.
            out.hasGameServer = true;
            if (out.gamePort == 0) {
                out.gamePort = p;
            }
            continue;
        }
        std::string base = "http://" + ip + ":" + std::to_string(p);
        LanHttpResult root = lanHttpGet(base + mcpPaths::kRoot, false, 650);
        if (!root.ok) {
            // Open TCP port that does not speak HTTP: probable game server.
            if (isGamePort(p) || p == 5595) {
                out.hasGameServer = true;
                if (out.gamePort == 0) {
                    out.gamePort = p;
                }
            }
            continue;
        }
        // Any other open server that is not a Fortnite backend is ignored on random ports.
        std::string portCombined = toLower(root.headers + "\n" + root.body) + "\n";
        LanHttpResult ver = lanHttpGet(base + mcpPaths::kVersionCheck, false, 650);
        bool mcp = false;
        if (ver.ok) {
            portCombined += toLower(ver.headers + "\n" + ver.body) + "\n";
            mcp = looksLikeMcpResponse(ver);
        }
        if (!mcp) {
            LanHttpResult ls = lanHttpGet(base + mcpPaths::kLightswitchStatus, false, 650);
            if (looksLikeMcpResponse(ls)) {
                mcp = true;
                portCombined += toLower(ls.headers + "\n" + ls.body) + "\n";
            }
        }
        const bool marker = hasBackendMarker(portCombined);
        const bool accepted = mcp || marker || (isKnownBackendPort(p) && (root.status > 0));
        if (accepted) {
            anyHttp = true;
            if (out.httpPort == 0) {
                out.httpPort = p;
                out.hasHttp = true;
                out.hasMcp = mcp;
                combined += portCombined;
            } else if (mcp && !out.hasMcp) {
                out.hasMcp = true;
                combined += portCombined;
            }
        } else if (isGamePort(p)) {
            out.hasGameServer = true;
            if (out.gamePort == 0) {
                out.gamePort = p;
            }
        }
    }

    // TLS proxy on 443 (pc/reboot-lan-proxy.py or HTTPS backend).
    bool p443Open = false;
    for (size_t i = 0; i < testedPorts.size(); ++i) {
        if (testedPorts[i] == 443 && testedStates[i] == TcpState::Open) {
            p443Open = true;
        }
    }
    if (p443Open) {
        LanHttpResult health = lanHttpGet("https://" + ip + mcpPaths::kLegacyHealth, true, 650);
        if (health.ok && health.status > 0) {
            out.hasTlsProxy = true;
        } else {
            LanHttpResult hv = lanHttpGet("https://" + ip + mcpPaths::kVersionCheck, true, 650);
            if (hv.ok && (hv.status > 0 || looksLikeMcpResponse(hv))) {
                out.hasTlsProxy = true;
            }
        }
        if (out.httpPort == 0) {
            LanHttpResult ver = lanHttpGet("https://" + ip + mcpPaths::kVersionCheck, true, 650);
            std::string tlsCombined = toLower(ver.headers + "\n" + ver.body) + "\n";
            if (looksLikeMcpResponse(ver) || hasBackendMarker(tlsCombined)) {
                out.hasHttp = true;
                out.hasMcp = looksLikeMcpResponse(ver);
                out.httpPort = 443;
                combined += tlsCombined;
            }
        }
    }

    if (!anyHttp && out.httpPort == 0 && !out.hasGameServer) {
        return false;
    }

    // XMPP / matchmaking WebSocket: check the usual ports (80, backend port, then other HTTP-ish ports).
    out.hasXmpp = false;
    out.wsPort = out.httpPort > 0 ? out.httpPort : 80;
    const int wsCandidates[] = { 80, out.httpPort, 8080, 3000, 5000, 8000, 5595, 8081, 9000 };
    std::vector<int> wsTested;
    for (int wp : wsCandidates) {
        if (wp <= 0 || std::find(wsTested.begin(), wsTested.end(), wp) != wsTested.end()) {
            continue;
        }
        wsTested.push_back(wp);
        TcpState wsState = getState(wp);
        if (wsState == TcpState::Timeout) {
            wsState = tcpProbe(ip, wp, 250); // port outside the candidate list: probe once
        }
        if (wsState != TcpState::Open) {
            continue;
        }
        if (probeXmppWebSocket(ip, wp, 400)) {
            out.hasXmpp = true;
            out.wsPort = wp;
            break;
        }
    }

    if (out.httpPort > 0) {
        out.fortniteBuild = detectFortniteBuild(ip, out.httpPort, out.httpPort == 443);
        classifyBackend(combined, out.kind, out.name);
        if (out.kind == "lawin" || out.kind == "unknown") {
            // A backend that answered on a known port without a brand marker is still a Reboot backend.
            if (out.httpPort == 3551 || out.httpPort == 5595) {
                out.kind = "lawin";
                out.name = "LawinServer / Reboot";
            }
        }
        if (out.hasHttp && out.hasMcp) {
            out.statusText = "Online";
        } else if (out.hasHttp || out.hasMcp) {
            out.statusText = "Partial";
        } else {
            out.statusText = "Pending";
        }
    } else {
        gameOnly = true;
        out.kind = "game";
        out.name = "Game server";
        out.statusText = "Game detected";
    }

    std::string d = ip;
    if (out.httpPort > 0) {
        d += ":" + std::to_string(out.httpPort);
    }
    if (out.hasGameServer && out.gamePort > 0) {
        d += " · game:" + std::to_string(out.gamePort);
    }
    if (!out.fortniteBuild.empty()) {
        d += " · Fortnite " + out.fortniteBuild;
    }
    if (!gameOnly) {
        d += out.hasTlsProxy ? " · TLS OK" : " · no TLS";
        d += out.hasXmpp ? " · XMPP OK" : " · XMPP ?";
        d += out.hasMcp ? " · MCP OK" : " · MCP ?";
    }
    if (out.latencyMs > 0) {
        d += " · " + std::to_string(out.latencyMs) + " ms";
    }
    out.detail = d;
    return true;
}

std::vector<BackendInfo> scanLocalBackends(const std::string& hintIp,
                                           const std::function<void(double)>& onProgress, int preferredPort) {
    std::string localIp = getLocalIpAddress();
    std::string prefix = subnetPrefix(localIp);
    if (prefix.empty()) {
        prefix = subnetPrefix(hintIp);
    }

    std::vector<std::string> targets;
    auto addUnique = [&targets](const std::string& ip) {
        if (!isValidIPv4(ip)) {
            return;
        }
        if (std::find(targets.begin(), targets.end(), ip) == targets.end()) {
            targets.push_back(ip);
        }
    };

    addUnique("127.0.0.1");
    if (isValidIPv4(hintIp)) {
        addUnique(hintIp);
    }
    if (!prefix.empty()) {
        for (int host = 1; host <= 254; ++host) {
            std::string ip = prefix + "." + std::to_string(host);
            if (ip != localIp) {
                addUnique(ip);
            }
        }
    }

    std::vector<BackendInfo> found;
    if (targets.empty()) {
        return found;
    }

    std::atomic<size_t> nextIdx{0};
    std::atomic<size_t> done{0};
    std::mutex mu;
    const size_t total = targets.size();
    const unsigned int workerCount = std::min<unsigned int>(10, static_cast<unsigned int>(total));

    std::vector<std::thread> workers;
    workers.reserve(workerCount);
    for (unsigned int w = 0; w < workerCount; ++w) {
        workers.emplace_back([&]() {
            for (;;) {
                size_t i = nextIdx.fetch_add(1);
                if (i >= total) {
                    break;
                }
                const std::string& ip = targets[i];
                const bool thorough = (ip == hintIp || ip == "127.0.0.1");
                BackendInfo info;
                if (probeBackendHost(ip, info, thorough ? 180 : 80, preferredPort, thorough)) {
                    std::lock_guard<std::mutex> lock(mu);
                    found.push_back(info);
                }
                size_t d = done.fetch_add(1) + 1;
                if (onProgress && (d % 2 == 0 || d == total)) {
                    onProgress(static_cast<double>(d) / static_cast<double>(total));
                }
            }
        });
    }
    for (auto& t : workers) {
        t.join();
    }

    std::sort(found.begin(), found.end(), [](const BackendInfo& a, const BackendInfo& b) {
        int scoreA = (a.hasMcp ? 6 : 0) + (a.hasXmpp ? 2 : 0) + (a.hasTlsProxy ? 2 : 0) + (a.hasHttp ? 2 : 0) +
                     (a.hasGameServer ? 1 : 0) + (a.httpPort > 0 ? 1 : 0);
        int scoreB = (b.hasMcp ? 6 : 0) + (b.hasXmpp ? 2 : 0) + (b.hasTlsProxy ? 2 : 0) + (b.hasHttp ? 2 : 0) +
                     (b.hasGameServer ? 1 : 0) + (b.httpPort > 0 ? 1 : 0);
        if (scoreA != scoreB) {
            return scoreA > scoreB;
        }
        return a.latencyMs < b.latencyMs;
    });
    return found;
}

ConnectionReport verifyBackendConnection(const std::string& ip, int backendPort, int wsPort) {
    ConnectionReport rep;
    if (!isValidIPv4(ip)) {
        rep.summary = "Invalid IPv4 address";
        rep.lines.push_back("Invalid server address: " + ip);
        return rep;
    }

    int httpPort = backendPort > 0 ? backendPort : 3551;
    int xmppPort = wsPort > 0 ? wsPort : 80;
    int gamePort = 0;
    std::string combined;

    // 1. Explicit HTTP check on the configured backend port.
    {
        std::string base = "http://" + ip + ":" + std::to_string(httpPort);
        LanHttpResult root = lanHttpGet(base + mcpPaths::kRoot, false, 700);
        if (root.ok) {
            rep.backendReachable = true;
            combined += toLower(root.headers + "\n" + root.body) + "\n";
            LanHttpResult ver = lanHttpGet(base + mcpPaths::kVersionCheck, false, 700);
            rep.mcpOk = looksLikeMcpResponse(ver);
            if (ver.ok) {
                combined += toLower(ver.headers + "\n" + ver.body) + "\n";
            }
            if (!rep.mcpOk) {
                LanHttpResult ls = lanHttpGet(base + mcpPaths::kLightswitchStatus, false, 700);
                rep.mcpOk = looksLikeMcpResponse(ls);
            }
        }
    }

    // 2. Deep probe of the host: finds the real backend port (e.g. 5595), game server, TLS, XMPP.
    BackendInfo info;
    if (probeBackendHost(ip, info, 180, backendPort > 0 ? backendPort : 0, true)) {
        if (info.hasHttp || info.hasMcp) {
            if (!rep.backendReachable && info.httpPort > 0) {
                rep.backendReachable = true;
                httpPort = info.httpPort;
            }
            if (info.hasMcp) {
                rep.mcpOk = true;
            }
            combined += toLower(info.detail) + "\n";
        }
        if (info.hasTlsProxy) {
            rep.proxyReachable = true;
        }
        if (info.hasGameServer) {
            rep.gameServerOk = true;
            gamePort = info.gamePort;
        }
        if (info.hasXmpp) {
            rep.xmppOk = true;
            xmppPort = info.wsPort;
        }
        if (rep.backendName.empty() && info.kind != "game" && !info.name.empty()) {
            rep.backendName = info.name;
        }
        rep.fortniteBuild = info.fortniteBuild;
    }
    if (rep.backendName.empty()) {
        std::string kind;
        std::string name;
        classifyBackend(combined, kind, name);
        rep.backendName = name;
    }

    // 3. TLS 443 proxy.
    if (!rep.proxyReachable) {
        LanHttpResult h = lanHttpGet("https://" + ip + mcpPaths::kLegacyHealth, true, 700);
        if (h.ok) {
            rep.proxyReachable = true;
        } else {
            LanHttpResult hv = lanHttpGet("https://" + ip + mcpPaths::kVersionCheck, true, 700);
            rep.proxyReachable = hv.ok;
        }
    }

    // 4. XMPP / matchmaking WebSocket: configured port then common ones.
    if (!rep.xmppOk) {
        const int xmppCandidates[] = { xmppPort, httpPort, 80, 8080, 3000, 8000, 5000, 5595 };
        for (int p : xmppCandidates) {
            if (p <= 0) {
                continue;
            }
            if (!tcpOpen(ip, p, 350)) {
                continue;
            }
            if (probeXmppWebSocket(ip, p, 450)) {
                rep.xmppOk = true;
                xmppPort = p;
                break;
            }
        }
    }

    // 5. Game server port (7777 / 7778 / 7779 / 5595 when not the HTTP port).
    if (!rep.gameServerOk) {
        const int gameCandidates[] = { 7777, 7778, 7779, 7770, 5595 };
        for (int p : gameCandidates) {
            if (p == httpPort && rep.backendReachable) {
                continue;
            }
            if (tcpOpen(ip, p, 350)) {
                rep.gameServerOk = true;
                gamePort = p;
                break;
            }
        }
    }

    rep.httpPort = httpPort;
    rep.wsPort = xmppPort;
    rep.gamePort = gamePort;

    rep.lines.push_back(std::string("Backend (HTTP:") + std::to_string(httpPort) + "): " +
                        (rep.backendReachable ? "OK" : "Unreachable"));
    rep.lines.push_back(std::string("Game server (:") + std::to_string(gamePort > 0 ? gamePort : 7777) + "): " +
                        (rep.gameServerOk ? "OK" : "Missing"));
    rep.lines.push_back(std::string("Fortnite build: ") +
                        (rep.fortniteBuild.empty() ? "Unknown" : rep.fortniteBuild));
    rep.lines.push_back(std::string("TLS proxy (:443): ") +
                        (rep.proxyReachable ? "OK" : "Missing. Run pc/reboot-lan-proxy.py"));
    rep.lines.push_back(std::string("MCP API (/fortnite/api): ") + (rep.mcpOk ? "OK" : "Unconfirmed"));
    rep.lines.push_back(std::string("XMPP / Matchmaking (WS:") + std::to_string(xmppPort) + "): " +
                        (rep.xmppOk ? "OK" : "Unreachable"));

    if (rep.backendReachable && rep.proxyReachable && rep.mcpOk && rep.xmppOk) {
        rep.summary = (rep.backendName.empty() ? "Backend" : rep.backendName) + " ready (HTTP + TLS + MCP + XMPP)";
    } else if (rep.backendReachable && rep.gameServerOk) {
        rep.summary = "Backend and game server reachable";
    } else if (rep.backendReachable) {
        rep.summary = "Backend reachable, check TLS 443 proxy / XMPP";
    } else if (rep.gameServerOk) {
        rep.summary = "Game server detected (HTTP backend not found)";
    } else {
        rep.summary = "Backend unreachable on " + ip;
    }
    return rep;
}

} // namespace alkuone
