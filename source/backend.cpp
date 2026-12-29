#include "backend.hpp"

#include "config.hpp"
#include "fsutil.hpp"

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
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sstream>
#include <thread>

namespace alkuone {
namespace {

using Clock = std::chrono::steady_clock;

bool tcpOpen(const std::string& ip, int port, int timeoutMs, int* outLatencyMs = nullptr) {
    if (port <= 0 || port > 65535) {
        return false;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return false;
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
        return false;
    }

    auto t0 = Clock::now();
    int rc = connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    bool ok = false;
    if (rc == 0) {
        ok = true;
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
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) {
                ok = true;
            }
        }
    }
    if (ok && outLatencyMs != nullptr) {
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
        *outLatencyMs = static_cast<int>(ms < 1 ? 1 : ms);
    }
    close(fd);
    return ok;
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
    bool ok = false;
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
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Alcyone/0.2.0");
    if (allowSelfSigned) {
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    if (curl_easy_perform(c) == CURLE_OK) {
        res.ok = true;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &res.status);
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
        name = "Backend LAN";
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

bool probeBackendHost(const std::string& ip, BackendInfo& out, int tcpTimeoutMs) {
    if (!isValidIPv4(ip)) {
        return false;
    }
    out = BackendInfo{};
    out.ip = ip;

    int lat = 0;
    const bool p443  = tcpOpen(ip, 443, tcpTimeoutMs, lat == 0 ? &lat : nullptr);
    const bool p3551 = tcpOpen(ip, 3551, tcpTimeoutMs, lat == 0 ? &lat : nullptr);
    const bool p80   = tcpOpen(ip, 80, tcpTimeoutMs, lat == 0 ? &lat : nullptr);
    const bool p8080 = !p3551 && tcpOpen(ip, 8080, tcpTimeoutMs, lat == 0 ? &lat : nullptr);
    const bool p3000 = !p3551 && !p8080 && tcpOpen(ip, 3000, tcpTimeoutMs, lat == 0 ? &lat : nullptr);

    if (!p443 && !p3551 && !p8080 && !p3000 && !p80) {
        return false;
    }

    out.latencyMs = lat;
    out.hasTlsProxy = p443;
    if (p3551) {
        out.httpPort = 3551;
    } else if (p8080) {
        out.httpPort = 8080;
    } else if (p3000) {
        out.httpPort = 3000;
    } else if (p80) {
        out.httpPort = 80;
    }

    std::string combined;
    bool apiResponded = false;

    if (p443) {
        LanHttpResult health = lanHttpGet("https://" + ip + "/__alkuone_health", true, 900);
        if (health.ok && health.status == 200 && health.body.find("alkuone") != std::string::npos) {
            out.hasTlsProxy = true;
            combined += toLower(health.body) + "\n";
            apiResponded = true;
        }
    }

    if (out.httpPort > 0) {
        std::string base = "http://" + ip + ":" + std::to_string(out.httpPort);
        LanHttpResult root = lanHttpGet(base + "/", false, 900);
        if (root.ok) {
            out.hasHttp = true;
            combined += toLower(root.headers + "\n" + root.body) + "\n";
            apiResponded = true;
        }
        LanHttpResult ver = lanHttpGet(base + "/fortnite/api/v2/versioncheck/Windows", false, 900);
        if (ver.ok) {
            out.hasHttp = true;
            combined += toLower(ver.headers + "\n" + ver.body) + "\n";
            if (looksLikeMcpResponse(ver)) {
                out.hasMcp = true;
                apiResponded = true;
            }
        }
        if (!out.hasMcp) {
            LanHttpResult ls = lanHttpGet(base + "/lightswitch/api/service/Fortnite/status", false, 900);
            if (looksLikeMcpResponse(ls)) {
                out.hasMcp = true;
                out.hasHttp = true;
                combined += toLower(ls.headers + "\n" + ls.body) + "\n";
                apiResponded = true;
            }
        }
    } else if (p443) {
        LanHttpResult ver = lanHttpGet("https://" + ip + "/fortnite/api/v2/versioncheck/Windows", true, 900);
        if (looksLikeMcpResponse(ver)) {
            out.hasMcp = true;
            out.hasHttp = true;
            out.httpPort = 443;
            combined += toLower(ver.headers + "\n" + ver.body) + "\n";
            apiResponded = true;
        }
    }

    // Avoid listing random routers/printers that only expose port 80/443 with no Reboot/Fortnite API.
    if (!p3551 && !out.hasMcp && !apiResponded) {
        return false;
    }
    if (!p3551 && !out.hasMcp && combined.find("alkuone") == std::string::npos &&
        combined.find("retilted") == std::string::npos && combined.find("corev2") == std::string::npos &&
        combined.find("neonite") == std::string::npos && combined.find("lawin") == std::string::npos &&
        combined.find("reboot") == std::string::npos && combined.find("fortnite") == std::string::npos) {
        return false;
    }

    if (p80) {
        out.wsPort = 80;
        out.hasXmpp = probeXmppWebSocket(ip, 80, 500);
    } else if (out.httpPort > 0) {
        out.wsPort = out.httpPort;
        out.hasXmpp = probeXmppWebSocket(ip, out.httpPort, 500);
    }

    classifyBackend(combined, out.kind, out.name);

    if (out.hasHttp && out.hasTlsProxy && out.hasXmpp && out.hasMcp) {
        out.statusText = "Accessible";
    } else if (out.hasHttp || out.hasMcp) {
        out.statusText = "Partiel";
    } else {
        out.statusText = "En attente";
    }

    std::string d;
    d += ip;
    if (out.httpPort > 0) {
        d += ":" + std::to_string(out.httpPort);
    }
    d += out.hasTlsProxy ? " · TLS OK" : " · TLS manquant";
    d += out.hasXmpp ? " · XMPP OK" : " · XMPP ?";
    d += out.hasMcp ? " · MCP OK" : " · MCP ?";
    if (out.latencyMs > 0) {
        d += " · " + std::to_string(out.latencyMs) + " ms";
    }
    out.detail = d;
    return true;
}

std::vector<BackendInfo> scanLocalBackends(const std::string& hintIp,
                                           const std::function<void(double)>& onProgress) {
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
    const unsigned int workerCount = std::min<unsigned int>(6, static_cast<unsigned int>(total));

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
                BackendInfo info;
                if (probeBackendHost(ip, info, 160)) {
                    std::lock_guard<std::mutex> lock(mu);
                    found.push_back(info);
                }
                size_t d = done.fetch_add(1) + 1;
                if (onProgress && (d % 4 == 0 || d == total)) {
                    onProgress(static_cast<double>(d) / static_cast<double>(total));
                }
            }
        });
    }
    for (auto& t : workers) {
        t.join();
    }

    std::sort(found.begin(), found.end(), [](const BackendInfo& a, const BackendInfo& b) {
        int scoreA = (a.hasMcp ? 4 : 0) + (a.hasXmpp ? 2 : 0) + (a.hasTlsProxy ? 2 : 0) + (a.hasHttp ? 1 : 0);
        int scoreB = (b.hasMcp ? 4 : 0) + (b.hasXmpp ? 2 : 0) + (b.hasTlsProxy ? 2 : 0) + (b.hasHttp ? 1 : 0);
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
        rep.summary = "Adresse IPv4 invalide";
        rep.lines.push_back("Adresse serveur invalide : " + ip);
        return rep;
    }

    const int httpPort = backendPort > 0 ? backendPort : 3551;
    const int xmppPort = wsPort > 0 ? wsPort : 80;

    // 1. Direct backend HTTP check
    BackendInfo info;
    if (probeBackendHost(ip, info, 450)) {
        rep.backendReachable = info.hasHttp || info.hasMcp;
        rep.proxyReachable = info.hasTlsProxy;
        rep.mcpOk = info.hasMcp;
        rep.xmppOk = info.hasXmpp;
        rep.backendName = info.name;
    }

    // Explicit checks for custom ports
    if (!rep.backendReachable) {
        LanHttpResult r = lanHttpGet("http://" + ip + ":" + std::to_string(httpPort) + "/fortnite/api/v2/versioncheck/Windows", false, 1200);
        if (r.ok) {
            rep.backendReachable = true;
            rep.mcpOk = looksLikeMcpResponse(r);
        }
    }
    if (!rep.proxyReachable) {
        LanHttpResult h = lanHttpGet("https://" + ip + "/__alkuone_health", true, 1200);
        rep.proxyReachable = h.ok && (h.status == 200 || h.status == 404);
    }
    if (!rep.xmppOk) {
        rep.xmppOk = probeXmppWebSocket(ip, xmppPort, 700);
    }

    rep.lines.push_back(std::string("Backend (HTTP :") + std::to_string(httpPort) + ") : " +
                        (rep.backendReachable ? "OK" : "Inaccessible"));
    rep.lines.push_back(std::string("Proxy TLS (:443) : ") +
                        (rep.proxyReachable ? "OK" : "Absent — lance pc/reboot-lan-proxy.py"));
    rep.lines.push_back(std::string("MCP API (/fortnite/api) : ") +
                        (rep.mcpOk ? "OK" : "Non confirmé"));
    rep.lines.push_back(std::string("XMPP / Matchmaking (WS :") + std::to_string(xmppPort) + ") : " +
                        (rep.xmppOk ? "OK" : "Inaccessible"));

    if (rep.backendReachable && rep.proxyReachable && rep.mcpOk && rep.xmppOk) {
        rep.summary = (rep.backendName.empty() ? "Backend" : rep.backendName) + " prêt (HTTP + TLS + MCP + XMPP)";
    } else if (rep.backendReachable) {
        rep.summary = "Backend joint, vérifie proxy 443 / XMPP";
    } else {
        rep.summary = "Backend inaccessible sur " + ip;
    }
    return rep;
}

} // namespace alkuone
