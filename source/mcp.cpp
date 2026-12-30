#include "mcp.hpp"

#include "fsutil.hpp"
#include "http.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace alkuone {
namespace {

std::string toLowerCopy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

int parseIntFlexible(const Json& v, int fallback = 0) {
    if (v.isNumber()) {
        return v.integer(fallback);
    }
    if (v.isString()) {
        std::string s = trim(v.str());
        if (s.empty()) {
            return fallback;
        }
        return std::atoi(s.c_str());
    }
    return fallback;
}

std::string stringFlexible(const Json& v, const std::string& fallback = "") {
    if (v.isString()) {
        return v.str();
    }
    if (v.isNumber()) {
        int n = v.integer();
        return std::to_string(n);
    }
    return fallback;
}

std::string apiErrorMessage(const Json& data, const std::string& fallback) {
    if (data.isObject()) {
        const Json& err = data["error"];
        if (err.isString() && !err.str().empty()) {
            return err.str();
        }
        if (err.isObject()) {
            const Json& msg = err["message"];
            if (msg.isString() && !msg.str().empty()) {
                return msg.str();
            }
        }
        const Json& msg = data["message"];
        if (msg.isString() && !msg.str().empty()) {
            return msg.str();
        }
    }
    return fallback;
}

std::string joinNames(const std::vector<std::string>& names, size_t limit) {
    std::string out;
    for (size_t i = 0; i < names.size() && i < limit; ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += names[i];
    }
    if (names.size() > limit) {
        out += ", ...";
    }
    return out;
}

std::string normalizeServerState(const std::string& raw) {
    const std::string s = toLowerCopy(raw);
    if (s == "online" || s == "running" || s == "up" || s == "ready" || s == "listening") {
        return "online";
    }
    if (s == "starting" || s == "booting" || s == "launching" || s == "pending") {
        return "starting";
    }
    if (s == "stopped" || s == "offline" || s == "down" || s == "exited" || s == "idle") {
        return "stopped";
    }
    if (s == "error" || s == "failed" || s == "crashed") {
        return "error";
    }
    return "unknown";
}

std::string formatPresetValue(const Json& v) {
    if (v.isString()) {
        return v.str();
    }
    if (v.isBool()) {
        return v.boolean() ? "Yes" : "No";
    }
    if (v.isNumber()) {
        const double d = v.number();
        char buf[40];
        if (d == static_cast<double>(static_cast<long long>(d)) && d > -1e12 && d < 1e12) {
            std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(d));
        } else {
            std::snprintf(buf, sizeof(buf), "%.4g", d);
        }
        return buf;
    }
    return "";
}

void collectPresetValues(const Json& obj, const std::string& prefix, int depth,
                         std::vector<std::pair<std::string, std::string>>& out) {
    for (const auto& kv : obj.members()) {
        if (depth == 0 && (kv.first == "id" || kv.first == "name" || kv.first == "title" || kv.first == "label" ||
                           kv.first == "description" || kv.first == "desc" || kv.first == "summary" ||
                           kv.first == "active" || kv.first == "file")) {
            continue;
        }
        const std::string key = prefix.empty() ? kv.first : (prefix + "." + kv.first);
        if (kv.second.isObject() && depth < 2) {
            collectPresetValues(kv.second, key, depth + 1, out);
            continue;
        }
        const std::string value = formatPresetValue(kv.second);
        if (!value.empty()) {
            out.emplace_back(key, value);
        }
    }
}

} // namespace

McpEndpoint configEndpoint(const Config& cfg) {
    McpEndpoint ep;
    ep.host = cfg.serverIp;
    ep.port = cfg.backendPort > 0 ? cfg.backendPort : 3551;
    ep.apiKey = cfg.apiKey;
    return ep;
}

McpEndpoint slotEndpoint(const BackendSlot& slot) {
    McpEndpoint ep;
    ep.host = slot.host;
    ep.port = slot.port > 0 ? slot.port : 3551;
    ep.apiKey = slot.apiKey;
    return ep;
}

bool parseBackendAddress(const std::string& input, std::string& hostOut, int& portOut) {
    std::string s = trim(input);
    portOut = 0;
    if (s.empty()) {
        return false;
    }
    std::string lower = toLowerCopy(s);
    if (lower.rfind("http://", 0) == 0) {
        s = s.substr(7);
    } else if (lower.rfind("https://", 0) == 0) {
        s = s.substr(8);
    }
    size_t slash = s.find('/');
    if (slash != std::string::npos) {
        s = s.substr(0, slash);
    }
    s = trim(s);
    if (s.empty()) {
        return false;
    }
    size_t colon = s.rfind(':');
    if (colon != std::string::npos && s.find(':') == colon) {
        std::string portStr = s.substr(colon + 1);
        if (!portStr.empty()) {
            int p = std::atoi(portStr.c_str());
            if (p > 0 && p <= 65535) {
                portOut = p;
            }
        }
        s = s.substr(0, colon);
    }
    hostOut = trim(s);
    if (hostOut.empty() || hostOut.size() > 64) {
        return false;
    }
    for (char c : hostOut) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                  c == '.' || c == '-' || c == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool resolveIPv4(const std::string& host, std::string& ipOut) {
    std::string h = trim(host);
    if (isValidIPv4(h)) {
        ipOut = h;
        return true;
    }
    if (h.empty()) {
        return false;
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(h.c_str(), nullptr, &hints, &res) != 0 || res == nullptr) {
        return false;
    }
    bool ok = false;
    for (addrinfo* p = res; p != nullptr; p = p->ai_next) {
        if (p->ai_family != AF_INET || p->ai_addr == nullptr) {
            continue;
        }
        const auto* sin = reinterpret_cast<const sockaddr_in*>(p->ai_addr);
        char buf[64] = {};
        if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf)) != nullptr) {
            ipOut = buf;
            ok = true;
            break;
        }
    }
    freeaddrinfo(res);
    return ok;
}

std::string McpClient::baseUrl() const {
    std::string scheme = endpoint_.useTls ? "https" : "http";
    return scheme + "://" + endpoint_.host + ":" + std::to_string(endpoint_.port);
}

McpClient::HttpJson McpClient::requestJson(const std::string& method, const std::string& path,
                                           const std::string& body) const {
    HttpJson out;
    std::vector<std::string> headers;
    headers.push_back("Accept: application/json");
    if (!body.empty() || method == "POST") {
        headers.push_back("Content-Type: application/json");
    }
    if (!endpoint_.apiKey.empty()) {
        headers.push_back("X-API-Key: " + endpoint_.apiKey);
        headers.push_back("Authorization: Bearer " + endpoint_.apiKey);
    }
    HttpResponse res = httpRequest(method, baseUrl() + path, headers, body, 512 * 1024, timeoutSeconds_, endpoint_.useTls);
    out.transportOk = res.status > 0;
    out.status = res.status;
    out.latencyMs = res.latencyMs;
    out.raw = res.body;
    if (res.status == 0) {
        out.transportOk = false;
        out.error = res.error.empty() ? "connection failed" : res.error;
        return out;
    }
    if (!res.body.empty()) {
        std::string jsonErr;
        if (!Json::parse(res.body, out.data, &jsonErr)) {
            out.data = Json();
        }
    }
    if (!res.ok) {
        // Refused API key and backend failures keep the short network message:
        // the server's raw text is often too long for a launcher dialog.
        const bool authOrServer = res.status == 401 || res.status == 403 || res.status >= 500;
        out.error = authOrServer ? res.error : apiErrorMessage(out.data, res.error.empty() ? ("HTTP " + std::to_string(res.status)) : res.error);
    }
    return out;
}

McpClient::McpClient(McpEndpoint endpoint, long timeoutSeconds)
    : endpoint_(std::move(endpoint)), timeoutSeconds_(timeoutSeconds) {}

McpClient::Result McpClient::get(const std::string& path) const {
    Result r;
    HttpJson h = requestJson("GET", path, "");
    r.httpStatus = static_cast<int>(h.status);
    r.latencyMs = h.latencyMs;
    r.error = h.error;
    r.data = h.data;
    r.ok = h.transportOk && h.status >= 200 && h.status < 300;
    return r;
}

McpClient::Result McpClient::post(const std::string& path, const Json& body) const {
    Result r;
    HttpJson h = requestJson("POST", path, body.dump());
    r.httpStatus = static_cast<int>(h.status);
    r.latencyMs = h.latencyMs;
    r.error = h.error;
    r.data = h.data;
    r.ok = h.transportOk && h.status >= 200 && h.status < 300;
    return r;
}

McpClient::Result McpClient::rpc(const std::string& method, const Json& params) const {
    Result r;
    Json req = Json::object();
    req["jsonrpc"] = Json("2.0");
    req["id"] = Json(1);
    req["method"] = Json(method);
    req["params"] = params;
    HttpJson h = requestJson("POST", mcpPaths::kMcp, req.dump());
    r.httpStatus = static_cast<int>(h.status);
    r.latencyMs = h.latencyMs;
    if (!h.transportOk) {
        r.error = h.error;
        return r;
    }
    if (h.status < 200 || h.status >= 300) {
        r.error = h.error.empty() ? ("HTTP " + std::to_string(h.status)) : h.error;
        return r;
    }
    if (!h.data.isObject()) {
        r.error = "invalid MCP response";
        return r;
    }
    if (h.data.contains("error") && !h.data["error"].isNull()) {
        r.error = apiErrorMessage(h.data, "MCP error");
        return r;
    }
    r.data = h.data.contains("result") ? h.data["result"] : h.data;
    r.ok = true;
    return r;
}

McpClient::Result McpClient::listTools(std::vector<std::string>& namesOut) const {
    namesOut.clear();
    Result r = rpc("tools/list", Json::object());
    if (!r.ok) {
        return r;
    }
    const Json& tools = r.data.isArray() ? r.data : r.data["tools"];
    if (tools.isArray()) {
        for (const auto& t : tools.items()) {
            if (t.isString()) {
                namesOut.push_back(t.str());
            } else if (t.isObject()) {
                std::string name = t.any({ "name", "id", "tool" }).str();
                if (!name.empty()) {
                    namesOut.push_back(name);
                }
            }
        }
    }
    return r;
}

McpClient::Result McpClient::callTool(const std::string& name, const Json& args) const {
    Json params = Json::object();
    params["name"] = Json(name);
    params["arguments"] = args.isObject() ? args : Json::object();
    Result r = rpc("tools/call", params);
    if (!r.ok) {
        return r;
    }
    if (r.data.isObject() && r.data.contains("isError") && r.data["isError"].boolean(false)) {
        const Json& content = r.data["content"];
        std::string msg = "tool error";
        if (content.isArray() && !content.items().empty()) {
            msg = content.items().front().any({ "text", "message" }).str(msg);
        }
        r.ok = false;
        r.error = msg;
        return r;
    }
    // MCP tools usually return {"content":[{"type":"text","text":"<json>"}]}.
    if (r.data.isObject() && r.data.contains("content") && r.data["content"].isArray() &&
        !r.data["content"].items().empty()) {
        const Json& first = r.data["content"].items().front();
        if (first.isObject()) {
            std::string text = first["text"].str();
            if (!text.empty()) {
                Json parsed;
                std::string err;
                if (Json::parse(text, parsed, &err)) {
                    r.data = parsed;
                } else {
                    Json wrapped = Json::object();
                    wrapped["text"] = Json(text);
                    r.data = wrapped;
                }
            }
        }
    }
    return r;
}

std::string normalizeFortniteBuild(const std::string& raw) {
    const std::string s = trim(raw);
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] < '0' || s[i] > '9') {
            ++i;
            continue;
        }
        // Only start on the first digit of a number, not in the middle of one ("9380822").
        if (i > 0 && ((s[i - 1] >= '0' && s[i - 1] <= '9') || s[i - 1] == '.')) {
            ++i;
            continue;
        }
        size_t j = i;
        int parts[3] = { 0, 0, 0 };
        int count = 0;
        bool valid = true;
        while (count < 3) {
            const size_t start = j;
            int value = 0;
            while (j < s.size() && s[j] >= '0' && s[j] <= '9') {
                if (j - start >= 4) {
                    valid = false;
                }
                value = value * 10 + (s[j] - '0');
                ++j;
            }
            if (j == start) {
                valid = false;
                break;
            }
            parts[count++] = value;
            if (j + 1 < s.size() && s[j] == '.' && s[j + 1] >= '0' && s[j + 1] <= '9') {
                ++j;
                continue;
            }
            break;
        }
        if (valid && count > 0 && parts[0] >= 1 && parts[0] <= 99) {
            bool ok = true;
            for (int k = 1; k < count; ++k) {
                if (parts[k] > 999) {
                    ok = false;
                }
            }
            if (ok) {
                return s.substr(i, j - i);
            }
        }
        i = j > i ? j : i + 1;
    }
    return "";
}

SlotHealth mcpProbe(const McpEndpoint& endpoint, long timeoutSeconds) {
    SlotHealth h;
    h.tested = true;
    McpClient client(endpoint, timeoutSeconds);
    McpClient::Result health = client.get(mcpPaths::kHealth);
    if (health.ok) {
        h.online = true;
        h.latencyMs = health.latencyMs;
        const Json& ver = health.data.any({ "version", "serverVersion", "backendVersion" });
        if (ver.isString()) {
            h.version = ver.str();
        } else if (health.data["server"].isObject()) {
            h.version = health.data["server"].any({ "version", "name" }).str();
        }
        if (h.version.empty()) {
            const Json servers = health.data["servers"];
            if (servers.isObject() && servers["backend"].isObject()) {
                h.version = servers["backend"]["version"].str();
            }
        }
    } else {
        // Backend without the health route: a JSON-RPC ping also proves it is up.
        McpClient::Result ping = client.rpc("ping", Json::object());
        if (ping.ok) {
            h.online = true;
            h.latencyMs = ping.latencyMs;
        } else {
            h.online = false;
            h.latencyMs = health.latencyMs;
            h.error = health.error.empty() ? ping.error : health.error;
            return h;
        }
    }
    std::vector<std::string> tools;
    McpClient::Result list = client.listTools(tools);
    if (list.ok) {
        h.toolsCount = static_cast<int>(tools.size());
        h.toolsSummary = joinNames(tools, 5);
    } else {
        h.toolsCount = -1;
        h.error = list.error;
    }
    return h;
}

bool mcpGameServers(const Config& cfg, std::vector<GameServerInfo>& out, std::string& error) {
    out.clear();
    error.clear();
    McpClient client(configEndpoint(cfg), 4);
    McpClient::Result r = client.get(mcpPaths::kGameServers);
    if (!r.ok) {
        error = r.error.empty() ? ("HTTP " + std::to_string(r.httpStatus)) : r.error;
        return false;
    }
    const Json& list = r.data.isArray() ? r.data : r.data.any({ "servers", "gameServers", "items" });
    if (!list.isArray()) {
        error = "no server list in API response";
        return false;
    }
    for (const auto& s : list.items()) {
        if (!s.isObject()) {
            continue;
        }
        GameServerInfo gs;
        gs.host = s.any({ "host", "ip", "address" }).str(cfg.serverIp);
        gs.port = parseIntFlexible(s.any({ "port", "gamePort" }), 7777);
        gs.name = s.any({ "name", "title", "id" }).str(gs.host + ":" + std::to_string(gs.port));
        const std::string rawVersion =
            stringFlexible(s.any({ "version", "fortniteVersion", "fortniteBuild", "buildVersion", "build" }));
        const std::string normVersion = normalizeFortniteBuild(rawVersion);
        gs.version = normVersion.empty() ? trim(rawVersion) : normVersion;
        gs.players = s.contains("players") ? parseIntFlexible(s["players"], -1) : parseIntFlexible(s["currentPlayers"], -1);
        gs.maxPlayers = parseIntFlexible(s.any({ "maxPlayers", "max" }), -1);
        gs.online = s.contains("online") ? s["online"].boolean(true) : true;
        gs.fromLan = false;
        out.push_back(gs);
    }
    return true;
}

ShopCatalog mcpShopCatalog(const Config& cfg) {
    ShopCatalog cat;
    McpClient client(configEndpoint(cfg), 5);
    McpClient::Result r = client.get(mcpPaths::kShopCatalog);
    if (!r.ok) {
        if (r.httpStatus == 404 || r.httpStatus == 501) {
            cat.unsupported = true;
            cat.error = "Shop catalog endpoint not available (HTTP " + std::to_string(r.httpStatus) + ")";
        } else {
            cat.error = r.error.empty() ? ("HTTP " + std::to_string(r.httpStatus)) : r.error;
        }
        return cat;
    }
    const Json& list = r.data.isArray() ? r.data : r.data.any({ "items", "catalog", "entries" });
    if (!list.isArray()) {
        cat.error = "No item list in shop catalog response";
        return cat;
    }
    for (const auto& it : list.items()) {
        if (!it.isObject()) {
            continue;
        }
        ShopItem item;
        item.id = stringFlexible(it.any({ "id", "itemId", "templateId", "offerId" }));
        if (item.id.empty()) {
            continue;
        }
        item.name = it.any({ "name", "title", "displayName" }).str(item.id);
        item.rarity = toLowerCopy(it.any({ "rarity", "tier" }).str("common"));
        item.imageUrl = it.any({ "image", "imageUrl", "icon", "iconUrl" }).str();
        item.description = it.any({ "description", "desc" }).str();
        const Json& price = it["price"];
        if (price.isObject()) {
            item.price = parseIntFlexible(price.any({ "finalPrice", "regularPrice", "value", "amount" }), 0);
        } else {
            item.price = parseIntFlexible(it.any({ "price", "cost", "vbucks" }), 0);
        }
        item.owned = it.contains("owned") ? it["owned"].boolean(false) : it["isOwned"].boolean(false);
        cat.items.push_back(item);
    }
    cat.ok = true;
    return cat;
}

ShopBalance mcpShopBalance(const Config& cfg) {
    ShopBalance b;
    McpClient client(configEndpoint(cfg), 4);
    McpClient::Result r = client.get(mcpPaths::kShopBalance);
    if (!r.ok) {
        b.error = r.error.empty() ? ("HTTP " + std::to_string(r.httpStatus)) : r.error;
        return b;
    }
    const Json& v = r.data.any({ "vbucks", "balance", "vBucks", "amount" });
    if (!v.isNumber() && !v.isString()) {
        b.error = "No V-Bucks balance in API response";
        return b;
    }
    b.vbucks = parseIntFlexible(v, 0);
    b.ok = true;
    return b;
}

ShopPurchaseResult mcpShopPurchase(const Config& cfg, const std::string& itemId, int price) {
    (void)price;
    ShopPurchaseResult out;
    McpClient client(configEndpoint(cfg), 6);
    Json body = Json::object();
    body["itemId"] = Json(itemId);
    McpClient::Result r = client.post(mcpPaths::kShopPurchase, body);
    if (r.httpStatus == 409) {
        out.status = ShopPurchaseResult::Status::AlreadyOwned;
        out.message = apiErrorMessage(r.data, "Item already owned");
        return out;
    }
    if (r.httpStatus == 402 || r.httpStatus == 403) {
        out.status = ShopPurchaseResult::Status::Refused;
        out.message = apiErrorMessage(r.data, "Purchase refused");
        return out;
    }
    if (!r.ok) {
        out.status = ShopPurchaseResult::Status::Error;
        out.message = r.error.empty() ? ("HTTP " + std::to_string(r.httpStatus)) : r.error;
        return out;
    }
    std::string status = toLowerCopy(r.data.any({ "status", "result", "state" }).str());
    out.message = r.data.any({ "message", "reason" }).str();
    if (r.data.contains("balance")) {
        out.balance = parseIntFlexible(r.data["balance"], -1);
    } else if (r.data.contains("vbucks")) {
        out.balance = parseIntFlexible(r.data["vbucks"], -1);
    }
    if (status == "success" || status == "ok" || status == "purchased" || status == "granted") {
        out.status = ShopPurchaseResult::Status::Success;
    } else if (status == "already_owned" || status == "already-owned" || status == "owned" ||
               status == "alreadyowned") {
        out.status = ShopPurchaseResult::Status::AlreadyOwned;
    } else if (status == "refused" || status == "denied" || status == "insufficient_funds" ||
               status == "insufficient-funds" || status == "not_enough_vbucks") {
        out.status = ShopPurchaseResult::Status::Refused;
    } else if (r.data.contains("success") && !r.data["success"].boolean(true)) {
        out.status = ShopPurchaseResult::Status::Refused;
    } else if (status.empty() && r.data.contains("owned") && r.data["owned"].boolean(false)) {
        out.status = ShopPurchaseResult::Status::AlreadyOwned;
    } else {
        out.status = ShopPurchaseResult::Status::Success;
    }
    if (out.message.empty()) {
        out.message = out.status == ShopPurchaseResult::Status::Success ? "Purchase complete" : "Purchase not completed";
    }
    return out;
}

LockerResult mcpLocker(const Config& cfg) {
    LockerResult out;
    McpClient client(configEndpoint(cfg), 4);
    McpClient::Result r = client.get(mcpPaths::kLocker);
    if (!r.ok) {
        out.error = r.error.empty() ? ("HTTP " + std::to_string(r.httpStatus)) : r.error;
        return out;
    }
    const Json& list = r.data.isArray() ? r.data : r.data.any({ "items", "itemIds", "owned", "locker" });
    if (!list.isArray()) {
        out.error = "No item list in locker response";
        return out;
    }
    for (const auto& it : list.items()) {
        if (it.isString()) {
            if (!it.str().empty()) {
                out.items.push_back(it.str());
            }
        } else if (it.isObject()) {
            std::string id = stringFlexible(it.any({ "id", "itemId", "templateId", "offerId" }));
            if (!id.empty()) {
                out.items.push_back(id);
            }
        }
    }
    out.ok = true;
    return out;
}

GameServerStatus mcpGameServerStatus(const Config& cfg) {
    GameServerStatus out;
    McpClient client(configEndpoint(cfg), 4);
    McpClient::Result r = client.get(mcpPaths::kGameServerStatus);
    if (!r.ok) {
        if (r.httpStatus == 404 || r.httpStatus == 501) {
            out.unsupported = true;
            out.error = "Game server control is not provided by this backend (HTTP " + std::to_string(r.httpStatus) + ")";
        } else {
            out.error = r.error.empty() ? ("HTTP " + std::to_string(r.httpStatus)) : r.error;
        }
        return out;
    }
    if (!r.data.isObject()) {
        out.error = "No server state in API response";
        return out;
    }
    std::string rawState = stringFlexible(r.data.any({ "state", "status" }));
    if (rawState.empty() && r.data.contains("running")) {
        rawState = r.data["running"].boolean(false) ? "online" : "stopped";
    }
    out.state = normalizeServerState(rawState);
    out.port = parseIntFlexible(r.data.any({ "port", "gamePort" }), 0);
    if (r.data.contains("players")) {
        out.players = parseIntFlexible(r.data["players"], -1);
    } else if (r.data.contains("currentPlayers")) {
        out.players = parseIntFlexible(r.data["currentPlayers"], -1);
    } else if (r.data.contains("playerCount")) {
        out.players = parseIntFlexible(r.data["playerCount"], -1);
    }
    out.maxPlayers = parseIntFlexible(r.data.any({ "maxPlayers", "max", "capacity" }), -1);
    out.message = stringFlexible(r.data.any({ "message", "detail", "reason", "error" }));
    out.ok = true;
    return out;
}

GameServerAction mcpGameServerAction(const Config& cfg, const std::string& action, int port, long timeoutSeconds) {
    GameServerAction out;
    const char* path = mcpPaths::kGameServerStart;
    if (action == "stop") {
        path = mcpPaths::kGameServerStop;
    } else if (action == "restart") {
        path = mcpPaths::kGameServerRestart;
    }
    McpClient client(configEndpoint(cfg), timeoutSeconds > 0 ? timeoutSeconds : 8);
    Json body = Json::object();
    if (port > 0) {
        body["port"] = port;
    }
    McpClient::Result r = client.post(path, body);
    if (!r.ok) {
        if (r.httpStatus == 404 || r.httpStatus == 501) {
            out.unsupported = true;
            out.error = "Game server control is not provided by this backend (HTTP " + std::to_string(r.httpStatus) + ")";
        } else {
            out.error = r.error.empty() ? apiErrorMessage(r.data, "HTTP " + std::to_string(r.httpStatus)) : r.error;
        }
        return out;
    }
    if (r.data.isObject() && r.data.contains("success") && !r.data["success"].boolean(true)) {
        out.error = apiErrorMessage(r.data, "The backend refused the action");
        return out;
    }
    const std::string rawState = stringFlexible(r.data.any({ "state", "status" }));
    out.state = rawState.empty() ? "" : normalizeServerState(rawState);
    out.message = stringFlexible(r.data.any({ "message", "detail" }));
    out.ok = true;
    return out;
}

BotsPresets mcpBotsPresets(const Config& cfg) {
    BotsPresets out;
    McpClient client(configEndpoint(cfg), 5);
    McpClient::Result r = client.get(mcpPaths::kBotsPresets);
    if (!r.ok) {
        if (r.httpStatus == 404 || r.httpStatus == 501) {
            out.unsupported = true;
            out.error = "Bot presets are not provided by this backend (HTTP " + std::to_string(r.httpStatus) + ")";
        } else {
            out.error = r.error.empty() ? ("HTTP " + std::to_string(r.httpStatus)) : r.error;
        }
        return out;
    }
    const Json& active = r.data.any({ "active", "activeId", "activePreset" });
    if (active.isString()) {
        out.activeId = active.str();
    } else if (active.isObject()) {
        out.activeId = stringFlexible(active.any({ "id", "preset", "name" }));
    }
    const Json& list = r.data.isArray() ? r.data : r.data.any({ "presets", "bots", "items", "files" });
    if (!list.isArray()) {
        out.error = "No preset list in bot presets response";
        return out;
    }
    for (const auto& it : list.items()) {
        if (!it.isObject()) {
            continue;
        }
        BotPreset p;
        p.id = stringFlexible(it.any({ "id", "file", "key", "name" }));
        if (p.id.empty()) {
            continue;
        }
        p.name = it.any({ "name", "title", "label" }).str(p.id);
        p.description = it.any({ "description", "desc", "summary" }).str();
        const Json& values = it.contains("values") ? it["values"]
                             : it.contains("settings") ? it["settings"]
                             : it.contains("difficulty") ? it["difficulty"]
                             : it;
        if (values.isObject()) {
            collectPresetValues(values, "", 0, p.values);
        }
        p.active = it.contains("active") ? it["active"].boolean(false) : (p.id == out.activeId);
        if (out.activeId.empty() && p.active) {
            out.activeId = p.id;
        }
        out.presets.push_back(std::move(p));
    }
    for (auto& p : out.presets) {
        p.active = (p.id == out.activeId) || p.active;
    }
    out.ok = true;
    return out;
}

bool mcpBotsApply(const Config& cfg, const std::string& id, std::string& activeId, std::string& error) {
    activeId.clear();
    error.clear();
    McpClient client(configEndpoint(cfg), 6);
    Json body = Json::object();
    body["id"] = id;
    McpClient::Result r = client.post(mcpPaths::kBotsApply, body);
    if (!r.ok) {
        if (r.httpStatus == 404 || r.httpStatus == 501) {
            error = "Bot preset apply route not available (HTTP " + std::to_string(r.httpStatus) + ")";
        } else {
            error = r.error.empty() ? apiErrorMessage(r.data, "HTTP " + std::to_string(r.httpStatus)) : r.error;
        }
        return false;
    }
    if (r.data.isObject() && r.data.contains("success") && !r.data["success"].boolean(true)) {
        error = apiErrorMessage(r.data, "The backend refused the preset");
        return false;
    }
    const Json& active = r.data.any({ "active", "activeId", "activePreset", "id" });
    activeId = active.isString() ? active.str() : (active.isObject() ? stringFlexible(active.any({ "id", "preset" })) : "");
    if (activeId.empty()) {
        activeId = id;
    }
    return true;
}

PlayersList mcpPlayers(const Config& cfg) {
    PlayersList out;
    McpClient client(configEndpoint(cfg), 5);
    McpClient::Result r = client.get(mcpPaths::kPlayers);
    if (!r.ok) {
        if (r.httpStatus == 404 || r.httpStatus == 501) {
            out.unsupported = true;
            out.error = "Online players are not provided by this backend (HTTP " + std::to_string(r.httpStatus) + ")";
        } else {
            out.error = r.error.empty() ? apiErrorMessage(r.data, "HTTP " + std::to_string(r.httpStatus)) : r.error;
        }
        return out;
    }
    const Json& list = r.data.isArray() ? r.data : r.data.any({ "players", "friends", "online", "users", "list" });
    if (!list.isArray()) {
        out.error = "No player list in the players response";
        return out;
    }
    for (const auto& it : list.items()) {
        OnlinePlayer p;
        if (it.isString()) {
            p.name = it.str();
        } else if (it.isObject()) {
            p.name = stringFlexible(it.any({ "name", "displayName", "username", "accountName", "playerName" }));
            const std::string s = toLowerCopy(trim(stringFlexible(it.any({ "state", "status", "presence", "availability" }))));
            if (s == "lobby" || s == "menu" || s == "in_lobby" || s == "in-lobby") {
                p.state = "in lobby";
            } else if (s == "online" || s == "available" || s == "ready" || s == "connected") {
                p.state = "online";
            } else if (s == "in_match" || s == "in-match" || s == "in match" || s == "playing" || s == "ingame" ||
                       s == "in_game" || s == "match") {
                p.state = "in match";
            } else if (s == "away" || s == "idle" || s == "afk" || s == "brb") {
                p.state = "away";
            } else if (s == "offline") {
                p.state = "offline";
            } else if (!s.empty()) {
                p.state = s;
            } else if (it.contains("online")) {
                p.state = it["online"].boolean(true) ? "online" : "offline";
            }
            if (it.contains("level")) {
                const Json& lvl = it["level"];
                if (lvl.isNumber() || lvl.isString()) {
                    p.level = parseIntFlexible(lvl, 0);
                }
            }
            p.platform = stringFlexible(it.any({ "platform", "device", "console" }));
        } else {
            continue;
        }
        if (p.name.empty()) {
            continue;
        }
        out.players.push_back(std::move(p));
    }
    out.ok = true;
    return out;
}

} // namespace alkuone
