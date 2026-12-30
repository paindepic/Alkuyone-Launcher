#include "selfcheck.hpp"

#include "artwork.hpp"
#include "fsutil.hpp"
#include "http.hpp"
#include "mcp.hpp"
#include "paths.hpp"

#include <switch.h>

#include <cstdio>
#include <ctime>

namespace alkuone::selfcheck {
namespace {

std::string humanBytes(long long bytes) {
    char buf[40];
    if (bytes >= 1000000000LL) {
        std::snprintf(buf, sizeof(buf), "%.1f GB", static_cast<double>(bytes) / 1000000000.0);
    } else if (bytes >= 1000000LL) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / 1000000.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%lld KB", (bytes + 500LL) / 1000LL);
    }
    return buf;
}

std::string dateText(long long epoch) {
    std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm tmBuf{};
    localtime_r(&tt, &tmBuf);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d", tmBuf.tm_year + 1900, tmBuf.tm_mon + 1,
                  tmBuf.tm_mday, tmBuf.tm_hour, tmBuf.tm_min);
    return buf;
}

CheckResult make(std::string code, std::string title, bool ok, std::string detail, std::string action) {
    CheckResult r;
    r.code = std::move(code);
    r.title = std::move(title);
    r.ok = ok;
    r.detail = std::move(detail);
    if (!ok) {
        r.action = std::move(action);
    }
    return r;
}

// A network check that could not run (offline, Epic mode, no backend). Not a
// failure: the rest of the self check still runs and the summary counts it
// apart.
CheckResult makeSkipped(std::string code, std::string title, std::string detail) {
    CheckResult r;
    r.code = std::move(code);
    r.title = std::move(title);
    r.ok = false;
    r.skipped = true;
    r.detail = std::move(detail);
    return r;
}

const char* kBackendAction = "Start the backend on the PC, check the address in Backend (PC IP and port), then run the check again.";

std::string backendFailAction(long status) {
    if (status == 401 || status == 403) {
        return "The backend refused the API key: check the key of the active slot in Backend, then run the check again.";
    }
    if (status == 404) {
        return "This backend does not provide this route: update the backend, or check the address in Backend.";
    }
    return kBackendAction;
}

std::string endpointText(const McpEndpoint& ep) {
    return ep.host + ":" + std::to_string(ep.port);
}

} // namespace

std::vector<CheckResult> runAll(const Config& cfg) {
    std::vector<CheckResult> out;
    const bool epic = toLower(trim(cfg.playMode)) == "epic";
    NifmInternetConnectionStatus connStatus = static_cast<NifmInternetConnectionStatus>(0);
    const bool online = R_SUCCEEDED(nifmGetInternetConnectionStatus(nullptr, nullptr, &connStatus)) &&
                        connStatus == NifmInternetConnectionStatus_Connected;
    const McpEndpoint ep = configEndpoint(cfg);
    const std::string epText = endpointText(ep);

    // 1. SD card write.
    {
        const std::string path = joinPath(kAppDir, "selfcheck.tmp");
        const std::string payload = "alkuone-selfcheck";
        std::string readBack;
        bool ok = ensureDir(kAppDir) && writeFile(path, payload) && readFile(path, readBack) && readBack == payload;
        removeFile(path);
        out.push_back(make("E-SD-01", "SD card write", ok,
                           ok ? std::string("Write and read back OK in sdmc:/switch/Alkuone")
                              : std::string("Cannot write to sdmc:/switch/Alkuone"),
                           "Check that the SD card is inserted and not locked, then restart Alkuone and run the check again."));
    }

    // 2. Key art presence and integrity.
    {
        const ArtworkStats stats = artworkStats();
        int broken = 0;
        for (int i = 0; i < artworkCount(); ++i) {
            const std::string key = artworkAt(i).key;
            for (int bg = 0; bg < 2; ++bg) {
                const bool background = bg == 0;
                const std::string path = artworkCachePath(key, background);
                if (fileExists(path) && !artworkCached(key, background)) {
                    ++broken;
                }
            }
        }
        const bool ok = broken == 0 && stats.missing == 0 && stats.cached > 0;
        std::string detail = std::to_string(stats.cached) + "/" + std::to_string(stats.seasons) + " seasons cached and valid";
        if (stats.unavailable > 0) {
            detail += " · " + std::to_string(stats.unavailable) + " unavailable (HTTP 404)";
        }
        detail += " · " + humanBytes(stats.bytes);
        if (!ok) {
            detail += " · " + std::to_string(stats.missing) + " missing · " + std::to_string(broken) + " broken file(s)";
        }
        out.push_back(make("E-ART-01", "Key art presence and integrity", ok, detail,
                           broken > 0 ? "Open Repair and press Re-download missing key art (broken files are replaced), or clear the cache from Key art manager."
                                      : "Connect the Switch to Wi-Fi, open Profile > Key art manager and press Download missing."));
    }

    // 3-7. Backend contract routes: health, catalog, balance, locker, game servers.
    struct RouteRow {
        const char* title;
        const char* path;
    };
    const RouteRow routes[] = {
        { "Backend health", mcpPaths::kHealth },
        { "Shop catalog", mcpPaths::kShopCatalog },
        { "Shop balance", mcpPaths::kShopBalance },
        { "Locker", mcpPaths::kLocker },
        { "Game servers", mcpPaths::kGameServers },
    };
    auto routeTitle = [&](const RouteRow& row) { return std::string(row.title) + " (GET " + row.path + ")"; };

    if (epic) {
        for (const auto& row : routes) {
            out.push_back(makeSkipped("E-NET-01", routeTitle(row), "Skipped · Epic Games account mode"));
        }
    } else if (!online) {
        for (const auto& row : routes) {
            out.push_back(makeSkipped("E-NET-01", routeTitle(row), "Skipped · offline · endpoint " + epText));
        }
    } else {
        {
            const McpClient client(ep, 4);
            bool backendReachable = false;

            // Health first: with no answer the other routes are skipped, not
            // failed (the self check works without a backend running).
            {
                const McpClient::Result r = client.get(mcpPaths::kHealth);
                const std::string url = client.baseUrl() + mcpPaths::kHealth;
                if (r.ok) {
                    backendReachable = true;
                    out.push_back(make("E-NET-08", routeTitle(routes[0]), true,
                                       "GET " + url + " → HTTP " + std::to_string(r.httpStatus) + " · " +
                                           std::to_string(r.latencyMs) + " ms",
                                       ""));
                } else {
                    std::string detail = "GET " + url + " → " +
                                         (r.httpStatus > 0 ? ("HTTP " + std::to_string(r.httpStatus))
                                                           : std::string("no answer"));
                    if (!r.error.empty()) {
                        detail += " · " + r.error;
                    }
                    if (r.httpStatus == 0) {
                        out.push_back(makeSkipped(netErrorCode(r.error, 0), routeTitle(routes[0]),
                                                  "Skipped · no backend at " + epText + " · " + detail));
                    } else {
                        backendReachable = true;
                        out.push_back(make(netErrorCode(r.error, r.httpStatus), routeTitle(routes[0]), false, detail,
                                           backendFailAction(r.httpStatus)));
                    }
                }
            }

            if (!backendReachable) {
                for (int i = 1; i < 5; ++i) {
                    out.push_back(makeSkipped("E-NET-01", routeTitle(routes[i]),
                                              "Skipped · no backend at " + epText));
                }
            } else {
            // Shop catalog.
            {
                const ShopCatalog cat = mcpShopCatalog(cfg);
                if (cat.ok) {
                    out.push_back(make("E-NET-08", std::string(routes[1].title) + " (GET " + routes[1].path + ")", true,
                                       "GET " + client.baseUrl() + mcpPaths::kShopCatalog + " → HTTP 200 · " +
                                           std::to_string(cat.items.size()) + " item(s)",
                                       ""));
                } else {
                    out.push_back(make(cat.unsupported ? "E-NET-10" : netErrorCode(cat.error, 0),
                                       std::string(routes[1].title) + " (GET " + routes[1].path + ")", false,
                                       "GET " + client.baseUrl() + mcpPaths::kShopCatalog + " → " + cat.error,
                                       cat.unsupported
                                           ? "This backend does not expose the shop catalog: update the backend, or ignore this check if you do not use the Shop."
                                           : std::string(kBackendAction)));
                }
            }

            // Shop balance.
            {
                const ShopBalance bal = mcpShopBalance(cfg);
                if (bal.ok) {
                    out.push_back(make("E-NET-08", std::string(routes[2].title) + " (GET " + routes[2].path + ")", true,
                                       "GET " + client.baseUrl() + mcpPaths::kShopBalance + " → HTTP 200 · " +
                                           std::to_string(bal.vbucks) + " V-Bucks",
                                       ""));
                } else {
                    out.push_back(make(netErrorCode(bal.error, 0),
                                       std::string(routes[2].title) + " (GET " + routes[2].path + ")", false,
                                       "GET " + client.baseUrl() + mcpPaths::kShopBalance + " → " + bal.error,
                                       kBackendAction));
                }
            }

            // Locker.
            {
                const LockerResult locker = mcpLocker(cfg);
                if (locker.ok) {
                    out.push_back(make("E-NET-08", std::string(routes[3].title) + " (GET " + routes[3].path + ")", true,
                                       "GET " + client.baseUrl() + mcpPaths::kLocker + " → HTTP 200 · " +
                                           std::to_string(locker.items.size()) + " item(s)",
                                       ""));
                } else {
                    out.push_back(make(netErrorCode(locker.error, 0),
                                       std::string(routes[3].title) + " (GET " + routes[3].path + ")", false,
                                       "GET " + client.baseUrl() + mcpPaths::kLocker + " → " + locker.error,
                                       kBackendAction));
                }
            }

            // Game servers.
            {
                std::vector<GameServerInfo> servers;
                std::string err;
                if (mcpGameServers(cfg, servers, err)) {
                    out.push_back(make("E-NET-08", std::string(routes[4].title) + " (GET " + routes[4].path + ")", true,
                                       "GET " + client.baseUrl() + mcpPaths::kGameServers + " → HTTP 200 · " +
                                           std::to_string(servers.size()) + " server(s)",
                                       ""));
                } else {
                    out.push_back(make(netErrorCode(err, 0),
                                       std::string(routes[4].title) + " (GET " + routes[4].path + ")", false,
                                       "GET " + client.baseUrl() + mcpPaths::kGameServers + " → " +
                                           (err.empty() ? std::string("no answer") : err),
                                       kBackendAction));
                }
            }
            }
        }
    }

    // 8. Console clock.
    {
        const long long now = static_cast<long long>(std::time(nullptr));
        const bool ok = now >= kMinValidEpoch && now <= 4102444800LL;
        out.push_back(make("E-TIME-01", "Console clock", ok,
                           ok ? (dateText(now) + " · clock set")
                              : ("Clock reads " + dateText(now) + " · not set"),
                           "Connect the Switch to Wi-Fi and open System Settings > System so the clock updates (needed for HTTPS and cache dates), then run the check again."));
    }

    // 9. Configuration file.
    {
        Config test;
        const bool exists = fileExists(kConfigPath);
        const bool loaded = exists && test.load();
        std::string detail;
        std::string action;
        std::string code = "E-CFG-01";
        bool ok = false;
        if (!exists) {
            detail = "config.ini is missing";
            action = "Open Settings and save any value to recreate config.ini (or Repair > Reset configuration), then run the check again.";
        } else if (!loaded) {
            detail = "config.ini could not be read";
            action = "Open Repair > Reset configuration to rebuild config.ini, then run the check again.";
        } else if (!isValidIPv4(test.serverIp)) {
            code = "E-CFG-03";
            detail = "server_ip is not a valid IPv4 address: " + test.serverIp;
            action = "Open Settings > Backend address and enter a valid IPv4 address (for example 192.168.1.50).";
        } else if (!isValidOtaRepo(test.otaRepo)) {
            code = "E-CFG-03";
            detail = "ota_repo is not a valid owner/repo value: " + test.otaRepo;
            action = "Open Settings > OTA update and enter owner/repo (for example paindepic/Alkuyone-Launcher).";
        } else {
            ok = true;
            detail = "config.ini read · account " + test.playMode + " · " + std::to_string(test.backendSlots.size()) +
                     " slot(s) · backend " + test.serverIp + ":" + std::to_string(test.backendPort);
        }
        out.push_back(make(code, "Configuration file", ok, detail, action));
    }

    // 10. GitHub update source.
    {
        const std::string repo = trim(cfg.otaRepo);
        std::string detail;
        std::string action = "Check the repository name in Settings > OTA update and the Wi-Fi connection, then run the check again.";
        bool ok = false;
        if (repo.empty()) {
            out.push_back(makeSkipped("E-OTA-01", "GitHub update source", "Skipped · no update repository configured"));
            detail.clear();
            action.clear();
        } else if (!isValidOtaRepo(repo)) {
            detail = "Invalid repository: " + repo;
            action = "Set owner/repo in Settings > OTA update (default: paindepic/Alkuyone-Launcher).";
        } else if (!online) {
            out.push_back(makeSkipped("E-OTA-01", "GitHub update source", "Skipped · offline · cannot reach api.github.com"));
            detail.clear();
            action.clear();
        } else {
            const std::string url = "https://api.github.com/repos/" + repo + "/releases?per_page=1";
            const HttpResponse res = httpRequest("GET", url, { "Accept: application/vnd.github+json" }, {}, 64 * 1024, 10);
            if (res.ok) {
                ok = true;
                detail = "GET " + url + " → HTTP 200 · " + std::to_string(res.latencyMs) + " ms · " + repo;
            } else if (res.status == 403 || res.status == 429) {
                detail = "GitHub rate limit reached (HTTP " + std::to_string(res.status) + ")";
                action = "Wait a few minutes, then run the check again.";
            } else if (res.status == 404) {
                detail = "Repository or releases not found (HTTP 404) · " + repo;
                action = "Check the repository name in Settings > OTA update (owner/repo), then run the check again.";
            } else {
                detail = res.status > 0 ? ("HTTP " + std::to_string(res.status) + " · " + res.error)
                                        : (res.error.empty() ? std::string("No answer from GitHub") : res.error);
            }
        }
        if (!detail.empty()) {
            out.push_back(make("E-OTA-01", "GitHub update source", ok, detail, action));
        }
    }

    // 11. Minimum free space.
    {
        FsFileSystem* sd = fsdevGetDeviceFileSystem("sdmc");
        s64 freeBytes = 0;
        s64 totalBytes = 0;
        if (sd != nullptr && R_SUCCEEDED(fsFsGetFreeSpace(sd, "/", &freeBytes)) &&
            R_SUCCEEDED(fsFsGetTotalSpace(sd, "/", &totalBytes)) && totalBytes > 0) {
            const bool ok = freeBytes >= kMinFreeBytes;
            out.push_back(make("E-SD-02", "Free space on the SD card", ok,
                               humanBytes(freeBytes) + " free of " + humanBytes(totalBytes) + " · minimum " +
                                   humanBytes(kMinFreeBytes),
                               "Free space on the SD card (delete unused files), then run the check again."));
        } else {
            out.push_back(make("E-SD-02", "Free space on the SD card", false, "Free space could not be read",
                               "Check that the SD card is inserted, then restart Alkuone and run the check again."));
        }
    }

    return out;
}

} // namespace alkuone::selfcheck
