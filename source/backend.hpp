#pragma once

#include <functional>
#include <string>
#include <vector>

namespace alkuone {

struct BackendInfo {
    std::string ip;
    std::string name;       // e.g. "Retilted", "CoreV2", "Neonite", "LawinServer / Reboot"
    std::string kind;       // "retilted", "corev2", "neonite", "lawin", "unknown"
    int httpPort = 0;       // 3551, 8080, 3000, 80...
    int wsPort = 80;        // XMPP / matchmaker WebSocket port
    bool hasTlsProxy = false;
    bool hasHttp = false;
    bool hasXmpp = false;
    bool hasMcp = false;
    int latencyMs = 0;
    std::string statusText; // e.g. "Accessible" or "Partiel"
    std::string detail;     // short technical summary
};

struct ConnectionReport {
    bool backendReachable = false;
    bool proxyReachable = false;
    bool mcpOk = false;
    bool xmppOk = false;
    std::string backendName;
    std::string summary;
    std::vector<std::string> lines;
};

// Detect the Switch's local IPv4 address (empty if unavailable).
std::string getLocalIpAddress();

// Extract the "A.B.C" /24 subnet prefix from an IPv4 address (empty on error).
std::string subnetPrefix(const std::string& ipv4);

// Probe a single host IP for Reboot-compatible backends (Retilted, CoreV2, Neonite, Lawin)
// and test HTTP, TLS 443 proxy, MCP routes, and XMPP/WebSocket upgrade.
bool probeBackendHost(const std::string& ip, BackendInfo& out, int tcpTimeoutMs = 200);

// Scan the local /24 subnet (plus hintIp if set) and invoke onProgress(0.0..1.0).
// Returns only hosts with at least one reachable backend/proxy service.
std::vector<BackendInfo> scanLocalBackends(const std::string& hintIp,
                                           const std::function<void(double)>& onProgress = nullptr);

// Full end-to-end verification of the selected backend: Switch -> Proxy 443 -> Backend HTTP -> MCP -> XMPP/WS.
ConnectionReport verifyBackendConnection(const std::string& ip, int backendPort, int wsPort);

} // namespace alkuone
