#pragma once

// Local backend API layer: backend slots health, MCP JSON-RPC client
// (initialize / tools/list / tools/call), REST routes for game servers, shop
// catalog, balance, purchase and locker. Every HTTP request to a backend goes
// through this file; no endpoint URL lives in the UI pages.

#include "config.hpp"
#include "json.hpp"

#include <string>
#include <vector>

namespace alkuone {

// Single source of truth for every backend HTTP path (API layer + LAN detection).
namespace mcpPaths {
constexpr const char* kHealth = "/api/health";
constexpr const char* kGameServers = "/api/game-servers";
constexpr const char* kShopCatalog = "/api/shop/catalog";
constexpr const char* kShopBalance = "/api/shop/balance";
constexpr const char* kShopPurchase = "/api/shop/purchase";
constexpr const char* kLocker = "/api/locker";
constexpr const char* kGameServerStatus = "/api/game-server/status";
constexpr const char* kGameServerStart = "/api/game-server/start";
constexpr const char* kGameServerStop = "/api/game-server/stop";
constexpr const char* kGameServerRestart = "/api/game-server/restart";
constexpr const char* kBotsPresets = "/api/bots/presets";
constexpr const char* kBotsApply = "/api/bots/presets/apply";
constexpr const char* kPlayers = "/api/players";
constexpr const char* kMcp = "/mcp";
constexpr const char* kRoot = "/";
constexpr const char* kVersionCheck = "/fortnite/api/v2/versioncheck/Windows";
constexpr const char* kFortniteVersion = "/fortnite/api/version";
constexpr const char* kLightswitchStatus = "/lightswitch/api/service/Fortnite/status";
constexpr const char* kLegacyHealth = "/__alkuone_health";
} // namespace mcpPaths

struct McpEndpoint {
    std::string host;
    int port = 3551;
    std::string apiKey;
    bool useTls = false;
};

struct SlotHealth {
    bool tested = false;
    bool online = false;
    std::string version;
    int latencyMs = 0;
    int toolsCount = -1;
    std::string toolsSummary;
    std::string error;
};

struct GameServerInfo {
    std::string name;
    std::string host;
    int port = 0;
    std::string version;
    int players = -1;
    int maxPlayers = -1;
    bool online = false;
    bool fromLan = false; // detected by the LAN port scan (not from the API)
};

struct ShopItem {
    std::string id;
    std::string name;
    std::string rarity;
    std::string imageUrl;
    std::string description;
    int price = 0;
    bool owned = false;
};

struct ShopCatalog {
    bool ok = false;
    bool unsupported = false; // backend answered but has no catalog endpoint
    std::string error;
    std::vector<ShopItem> items;
};

struct ShopBalance {
    bool ok = false;
    int vbucks = 0;
    std::string error;
};

struct ShopPurchaseResult {
    enum class Status { Success, Refused, AlreadyOwned, Error };
    Status status = Status::Error;
    std::string message;
    int balance = -1;
};

struct LockerResult {
    bool ok = false;
    std::string error;
    std::vector<std::string> items;
};

// Local game server state driven through the backend API.
struct GameServerStatus {
    bool ok = false;
    bool unsupported = false; // backend has no game server control route (HTTP 404/501)
    std::string state = "unknown"; // stopped, starting, online, error, unknown
    int port = 0;
    int players = -1;
    int maxPlayers = -1;
    std::string message;
    std::string error;
};

struct GameServerAction {
    bool ok = false;
    bool unsupported = false;
    std::string state; // state echoed by the backend, empty when not sent
    std::string message;
    std::string error;
};

// Bot difficulty preset listed by the backend (one preset file per entry).
struct BotPreset {
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::pair<std::string, std::string>> values; // key -> readable value
    bool active = false;
};

struct BotsPresets {
    bool ok = false;
    bool unsupported = false; // backend has no bot presets route (HTTP 404/501)
    std::string activeId;
    std::string error;
    std::vector<BotPreset> presets;
};

// Player online on the backend (Players & friends page).
struct OnlinePlayer {
    std::string name;
    std::string state = "online"; // online, in lobby, in match, away, offline or the backend value
    int level = 0;
    std::string platform;
};

struct PlayersList {
    bool ok = false;
    bool unsupported = false; // backend has no players route (HTTP 404/501)
    std::string error;
    std::vector<OnlinePlayer> players;
};

// Active backend endpoint (derived from config_.serverIp / backendPort / apiKey).
McpEndpoint configEndpoint(const Config& cfg);
// Endpoint of a saved backend slot.
McpEndpoint slotEndpoint(const BackendSlot& slot);

// Normalize a user-entered URL or host: strips http(s):// and path, extracts an
// optional :port. Returns false if the host is empty or invalid.
bool parseBackendAddress(const std::string& input, std::string& hostOut, int& portOut);
// Resolve a host name to an IPv4 address (returns the input when it is already IPv4).
bool resolveIPv4(const std::string& host, std::string& ipOut);

// Probe health and MCP tool discovery (blocking; call from a worker thread).
SlotHealth mcpProbe(const McpEndpoint& endpoint, long timeoutSeconds = 4);

// Normalize a Fortnite build string to its version ("10.40", "Release-18.30",
// "++Fortnite+Release-27.10-CL-1234" -> "10.40", "18.30", "27.10"). Empty
// when the text contains no plausible version (major 1-99, up to 3 parts).
std::string normalizeFortniteBuild(const std::string& raw);

// Local game servers exposed by the backend API (GET /api/game-servers).
bool mcpGameServers(const Config& cfg, std::vector<GameServerInfo>& out, std::string& error);
// Local shop (GET /api/shop/catalog, /api/shop/balance, POST /api/shop/purchase, GET /api/locker).
ShopCatalog mcpShopCatalog(const Config& cfg);
ShopBalance mcpShopBalance(const Config& cfg);
ShopPurchaseResult mcpShopPurchase(const Config& cfg, const std::string& itemId, int price);
LockerResult mcpLocker(const Config& cfg);

// Local game server control: GET /api/game-server/status,
// POST /api/game-server/start|stop|restart (body {"port": N}).
GameServerStatus mcpGameServerStatus(const Config& cfg);
GameServerAction mcpGameServerAction(const Config& cfg, const std::string& action, int port, long timeoutSeconds = 8);

// Bot difficulty presets: GET /api/bots/presets (list + active id),
// POST /api/bots/presets/apply (body {"id": "<preset>"}).
BotsPresets mcpBotsPresets(const Config& cfg);
bool mcpBotsApply(const Config& cfg, const std::string& id, std::string& activeId, std::string& error);

// Online players: GET /api/players -> list of {name, state, level, platform}.
PlayersList mcpPlayers(const Config& cfg);

// Raw MCP JSON-RPC client (POST /mcp), with auth headers from the endpoint.
class McpClient {
  public:
    explicit McpClient(McpEndpoint endpoint, long timeoutSeconds = 5);

    struct Result {
        bool ok = false;
        int httpStatus = 0;
        int latencyMs = 0;
        std::string error;
        Json data;
    };

    Result rpc(const std::string& method, const Json& params) const;
    Result listTools(std::vector<std::string>& namesOut) const;
    Result callTool(const std::string& name, const Json& args) const;
    Result get(const std::string& path) const;
    Result post(const std::string& path, const Json& body) const;
    std::string baseUrl() const;

  private:
    struct HttpJson {
        bool transportOk = false;
        long status = 0;
        int latencyMs = 0;
        std::string error;
        Json data;
        std::string raw;
    };
    HttpJson requestJson(const std::string& method, const std::string& path, const std::string& body) const;

    McpEndpoint endpoint_;
    long timeoutSeconds_;
};

} // namespace alkuone
