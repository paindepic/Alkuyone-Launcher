#pragma once

#include <functional>
#include <string>
#include <vector>

namespace alkuone {

struct BackendInfo {
    std::string ip;
    std::string name;       // e.g. "Retilted", "CoreV2", "Neonite", "LawinServer / Reboot", "Game server"
    std::string kind;       // "retilted", "corev2", "neonite", "lawin", "game", "unknown"
    int httpPort = 0;       // HTTP API port (3551, 5595, 8080, 3000, 80, any detected port)
    int wsPort = 80;        // XMPP / matchmaker WebSocket port
    int gamePort = 0;       // Game server port when detected (7777, 7778, 5595...)
    bool hasTlsProxy = false;
    bool hasHttp = false;
    bool hasXmpp = false;
    bool hasMcp = false;
    bool hasGameServer = false;
    std::string fortniteBuild; // Fortnite version served by the backend (e.g. "10.40"), empty if unknown
    int latencyMs = 0;
    std::string statusText; // e.g. "Online", "Partial", "Game detected"
    std::string detail;     // short technical summary
};

struct ConnectionReport {
    bool backendReachable = false;
    bool proxyReachable = false;
    bool mcpOk = false;
    bool xmppOk = false;
    bool gameServerOk = false;
    int httpPort = 0;
    int wsPort = 0;
    int gamePort = 0;
    std::string backendName;
    std::string fortniteBuild; // Fortnite version detected on the backend, empty if unknown
    std::string summary;
    std::vector<std::string> lines;
};

// Detect the Switch's local IPv4 address (empty if unavailable).
std::string getLocalIpAddress();

// Extract the "A.B.C" /24 subnet prefix from an IPv4 address (empty on error).
std::string subnetPrefix(const std::string& ipv4);

// Probe a single host IP for any Reboot-compatible backend or game server (Retilted,
// CoreV2, Neonite, LawinServer, Reboot, generic Fortnite backends) on any known port
// plus preferredPort. Tests HTTP, MCP routes, TLS 443 proxy, XMPP/WebSocket and game
// server ports. thorough=true keeps probing every candidate port even when the host
// does not answer the quick discovery ports (used for the configured server IP).
bool probeBackendHost(const std::string& ip, BackendInfo& out, int tcpTimeoutMs = 200,
                      int preferredPort = 0, bool thorough = false);

// Scan the local /24 subnet (plus hintIp and 127.0.0.1) and invoke onProgress(0.0..1.0).
// Returns hosts with at least one reachable backend, game server or proxy service.
std::vector<BackendInfo> scanLocalBackends(const std::string& hintIp,
                                           const std::function<void(double)>& onProgress = nullptr,
                                           int preferredPort = 0);

// Full end-to-end verification of the selected backend: Switch -> Proxy 443 -> Backend HTTP -> MCP -> XMPP/WS,
// plus game server port detection. Auto-detects the real port when backendPort is wrong/closed.
ConnectionReport verifyBackendConnection(const std::string& ip, int backendPort, int wsPort);

} // namespace alkuone
