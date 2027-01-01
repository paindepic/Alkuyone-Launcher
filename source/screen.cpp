#include "screen.hpp"

#include "cache.hpp"
#include "fsutil.hpp"
#include "gallery.hpp"
#include "http.hpp"
#include "launch.hpp"
#include "localapi.hpp"
#include "paths.hpp"
#include "perf.hpp"
#include "sound.hpp"
#include "version.hpp"
#include "whatsnew.hpp"

#include <switch.h>

#include <aurore/cadran/view/qr_view.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace alkuone {
namespace {

namespace a  = aurore;
namespace ck = cadran::kit;
namespace cu = ::ui;

bool netConnected() {
    NifmInternetConnectionStatus status = static_cast<NifmInternetConnectionStatus>(0);
    if (R_FAILED(nifmGetInternetConnectionStatus(nullptr, nullptr, &status))) {
        return false;
    }
    return status == NifmInternetConnectionStatus_Connected;
}

bool themeIsLight(const Config& cfg) {
    return toLower(trim(cfg.theme)) == "light";
}

float textScaleFor(const std::string& size) {
    const std::string s = toLower(trim(size));
    if (s == "large") {
        return 1.25f;
    }
    if (s == "xlarge") {
        return 1.5f;
    }
    return 1.0f;
}

std::string textSizeLabel(const std::string& size) {
    const std::string s = toLower(trim(size));
    if (s == "large") {
        return "Large";
    }
    if (s == "xlarge") {
        return "Very large";
    }
    return "Normal";
}

std::string joinLines(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& l : lines) {
        out += l;
        out += '\n';
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    return out;
}

CadranIcon* chevron() {
    auto* icon = new CadranIcon();
    icon->setIcon("chevron-right");
    icon->setColor(vk::kInkMuted);
    icon->setWidth(18.0f);
    icon->setHeight(18.0f);
    return icon;
}

a::Box* growSpacer() {
    auto* box = new a::Box();
    box->setGrow(1.0f);
    return box;
}

NVGcolor statusColorForBackend(const BackendInfo& info) {
    if (info.hasHttp && info.hasTlsProxy && info.hasXmpp && info.hasMcp) {
        return vk::kTeal;
    }
    if (info.hasHttp || info.hasMcp) {
        return vk::kAmber;
    }
    return vk::kInkMuted;
}

a::Box* makeStripCell(const char* kicker, NVGcolor kickerColor, a::Label*& valueOut, a::Label*& subOut) {
    auto* cell = new a::Box(a::Axis::COLUMN);
    cell->setGrow(1.0f);
    cell->setGap(3.0f);
    cell->addView(vk::makeKicker(kicker, kickerColor));
    valueOut = vk::makeTitle("-", 18.0f, vk::kInk);
    subOut   = vk::makeLabel("", 12.0f, vk::kInkSoft, true);
    cell->addView(valueOut);
    cell->addView(subOut);
    return cell;
}

a::Box* makeRule(float opacity = 1.0f) {
    auto* rule = new a::Box();
    rule->setHeight(1.0f);
    rule->setWidthPercentage(100.0f);
    rule->setBackgroundColor(nvgRGBAf(vk::kLine.r, vk::kLine.g, vk::kLine.b, opacity));
    rule->setFocusable(false);
    return rule;
}

NVGcolor tintOf(unsigned int rgb) {
    return nvgRGB(static_cast<unsigned char>((rgb >> 16) & 0xFF),
                  static_cast<unsigned char>((rgb >> 8) & 0xFF),
                  static_cast<unsigned char>(rgb & 0xFF));
}

// "850 KB" / "1.2 MB" for the approximate build size on the version list.
std::string formatBytes(long long bytes) {
    char buf[32];
    if (bytes >= 1000000LL) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / 1000000.0);
    } else if (bytes >= 1000LL) {
        std::snprintf(buf, sizeof(buf), "%lld KB", (bytes + 500LL) / 1000LL);
    } else {
        std::snprintf(buf, sizeof(buf), "%lld B", bytes);
    }
    return buf;
}

// IPv4 address of this Switch on the local network (empty when offline).
std::string localSwitchIp() {
    u32 addr = 0;
    if (R_FAILED(nifmGetCurrentIpAddress(&addr)) || addr == 0) {
        return "";
    }
    const unsigned char* b = reinterpret_cast<const unsigned char*>(&addr);
    char buf[20];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return buf;
}

std::string formatStorage(long long bytes) {
    char buf[40];
    if (bytes >= 1000000000LL) {
        std::snprintf(buf, sizeof(buf), "%.1f GB", static_cast<double>(bytes) / 1000000000.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%.0f MB", static_cast<double>(bytes) / 1000000.0);
    }
    return buf;
}

// "aimSkill" / "aim_skill" -> "Aim skill" for the bot preset values.
std::string prettyKeyLabel(const std::string& key) {
    std::string out;
    bool upperNext = true;
    for (size_t i = 0; i < key.size(); ++i) {
        const char c = key[i];
        if (c == '_' || c == '-' || c == '.') {
            if (!out.empty() && out.back() != ' ') {
                out += ' ';
            }
            upperNext = true;
            continue;
        }
        if (i > 0 && std::isupper(static_cast<unsigned char>(c)) && !upperNext && !out.empty() && out.back() != ' ') {
            out += ' ';
            upperNext = true;
        }
        if (upperNext) {
            out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            upperNext = false;
        } else {
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return out;
}

std::string dateOnlyText(long long epoch) {
    if (epoch <= 0) {
        return "-";
    }
    std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm t{};
    localtime_r(&tt, &t);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return buf;
}

std::string dateTimeText(long long epoch) {
    if (epoch <= 0) {
        return "-";
    }
    std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm t{};
    localtime_r(&tt, &t);
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour,
                  t.tm_min);
    return buf;
}

std::string clockText(long long epoch) {
    std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm t{};
    localtime_r(&tt, &t);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
    return buf;
}

bool parsePortStrict(const std::string& value, int& portOut) {
    const std::string s = trim(value);
    if (s.empty() || s.size() > 5) {
        return false;
    }
    int v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
        v = v * 10 + (c - '0');
    }
    if (v < 1024 || v > 65535) {
        return false;
    }
    portOut = v;
    return true;
}

std::string serverStateLabel(const std::string& state) {
    if (state == "online") return "Online";
    if (state == "starting") return "Starting...";
    if (state == "restarting") return "Restarting...";
    if (state == "stopping") return "Stopping...";
    if (state == "stopped") return "Stopped";
    if (state == "error") return "Error";
    if (state == "offline") return "Offline";
    if (state == "unavailable") return "Not provided";
    if (state == "checking") return "Checking...";
    return "Unknown";
}

NVGcolor serverStateColor(const std::string& state) {
    if (state == "online") return vk::kTeal;
    if (state == "starting" || state == "restarting" || state == "stopping" || state == "checking") return vk::kIce;
    if (state == "error") return vk::kCoral;
    if (state == "offline") return vk::kAmber;
    return vk::kInkMuted;
}

struct DiagnosticsSnapshot {
    std::string launcher;
    std::string firmware;
    std::string storage;
    std::string network;
    std::string cache;
    std::string startup;
    std::string pages;
    std::string memory;
    std::string frame;
    std::string lastError;
};

// Version, firmware, SD space, IP + signal, mean frame time and last network
// error shown on the Diagnostics page and written at the top of the export.
DiagnosticsSnapshot collectDiagnostics() {
    DiagnosticsSnapshot d;
    d.launcher = std::string("Alkuone ") + kAppVersion;

    SetSysFirmwareVersion fw{};
    if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) {
        std::string disp;
        for (size_t i = 0; i < sizeof(fw.display_version) && fw.display_version[i] != '\0'; ++i) {
            disp += fw.display_version[i];
        }
        if (!disp.empty()) {
            d.firmware = disp;
        } else {
            char b[24];
            std::snprintf(b, sizeof(b), "%u.%u.%u", fw.major, fw.minor, fw.micro);
            d.firmware = b;
        }
        if (hosversionIsAtmosphere()) {
            d.firmware += " · Atmosphere";
        }
    } else {
        d.firmware = "Unknown";
    }

    FsFileSystem* sd = fsdevGetDeviceFileSystem("sdmc");
    s64 freeBytes = 0;
    s64 totalBytes = 0;
    if (sd != nullptr && R_SUCCEEDED(fsFsGetFreeSpace(sd, "/", &freeBytes)) &&
        R_SUCCEEDED(fsFsGetTotalSpace(sd, "/", &totalBytes)) && totalBytes > 0) {
        d.storage = formatStorage(totalBytes - freeBytes) + " used · " + formatStorage(freeBytes) + " free of " +
                    formatStorage(totalBytes);
    } else {
        d.storage = "Unavailable";
    }

    // Key art bytes without re-reading every JPEG (the Key art page checks
    // the files themselves); keeps the Diagnostics page open fast.
    long long keyartBytes = 0;
    for (const auto& name : listDir(kImageCacheDir)) {
        if (endsWith(toLower(name), ".jpg")) {
            const long long sz = fileSize(joinPath(kImageCacheDir, name));
            if (sz > 0) {
                keyartBytes += sz;
            }
        }
    }

    const std::string ip = localSwitchIp();
    NifmInternetConnectionType type{};
    u32 strength = 0;
    NifmInternetConnectionStatus connStatus{};
    if (ip.empty()) {
        d.network = "Offline · no IP address";
    } else if (R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &connStatus)) &&
               connStatus == NifmInternetConnectionStatus_Connected) {
        d.network = ip + " · " + (type == NifmInternetConnectionType_WiFi
                                       ? ("Wi-Fi · signal " + std::to_string(strength) + "/3 bars")
                                       : std::string("Ethernet"));
    } else {
        d.network = ip + " · no Internet";
    }

    d.cache = formatBytes(cache::totalBytes()) + " app cache / " + formatBytes(cache::kMaxBytes) + " max · " +
              formatBytes(keyartBytes) + " key art";

    const double usableMs = perf::startupInteractiveMs();
    const double firstFrameMs = perf::startupFirstFrameMs();
    if (firstFrameMs <= 0.0 && usableMs <= 0.0) {
        d.startup = "Measuring...";
    } else {
        char b[96];
        std::snprintf(b, sizeof(b), "%.0f ms first frame · %.0f ms usable UI", firstFrameMs, usableMs);
        d.startup = b;
    }

    const perf::MemoryInfo mem = perf::memoryInfo();
    d.memory = formatBytes(mem.heapUsed) + " heap · " + formatBytes(mem.keyartSmall + mem.keyartLarge) + " key art · " +
               formatBytes(mem.heapUsed + mem.keyartSmall + mem.keyartLarge) + " total";

    const double frameMs = perf::avgFrameMs();
    if (frameMs > 0.0) {
        char b[48];
        std::snprintf(b, sizeof(b), "%.1f ms · %.0f fps", frameMs, 1000.0 / frameMs);
        d.frame = b;
    } else {
        d.frame = "Measuring...";
    }

    const std::string lastError = lastNetError();
    d.lastError = lastError.empty() ? "None" : lastError;
    return d;
}

// Player-facing release notes: drop markdown heading marks, keep the text
// short (the dialog and the OTA page stay readable on a TV).
std::string plainNotes(const std::string& markdown, size_t maxLines, size_t maxChars) {
    std::string out;
    size_t lines = 0;
    size_t pos = 0;
    while (pos <= markdown.size() && lines < maxLines) {
        const size_t nl = markdown.find('\n', pos);
        std::string line = trim(markdown.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos));
        pos = nl == std::string::npos ? markdown.size() + 1 : nl + 1;
        while (!line.empty() && line[0] == '#') {
            line.erase(0, 1);
        }
        line = trim(line);
        if (line.rfind("- ", 0) == 0 || line.rfind("* ", 0) == 0) {
            line = "- " + trim(line.substr(2));
        }
        std::string clean;
        for (char c : line) {
            if (c != '*' && c != '`') {
                clean += c;
            }
        }
        clean = trim(clean);
        if (clean.empty()) {
            continue;
        }
        if (!out.empty()) {
            out += '\n';
        }
        out += clean;
        ++lines;
    }
    if (maxChars > 0 && out.size() > maxChars) {
        out.resize(maxChars);
        const size_t sp = out.rfind(' ');
        if (sp != std::string::npos && sp > maxChars / 2) {
            out.resize(sp);
        }
        out += "...";
    }
    return out;
}

} // namespace

NVGcolor AlkuoneActivity::sectionAccent(int page) const {
    switch (page) {
        case PAGE_PLAY:
        case PAGE_PLAY_OPTIONS:
        case PAGE_EPIC:
        case PAGE_VERSIONS:
        case PAGE_SEARCH:
        case PAGE_KEYARTS:
            return vk::kGold;
        case PAGE_SERVERS:
        case PAGE_GAMESERVER:
        case PAGE_PLAYERS:
            return vk::kTeal;
        case PAGE_BOTPRESETS:
            return vk::kIris;
        case PAGE_GALLERY:
            return vk::kIce;
        case PAGE_BACKEND:
        case PAGE_BACKEND_SETUP:
            return vk::kAccent;
        case PAGE_SHOP:
            return vk::kShop;
        case PAGE_LOGS:
            return vk::kIris;
        case PAGE_OTA:
            return vk::kIce;
        case PAGE_PATCHES:
            return vk::kTeal;
        case PAGE_PROFILE:
        case PAGE_PROFILES:
        case PAGE_SETTINGS:
        case PAGE_BACKUP:
            return vk::kAmber;
        case PAGE_SELFCHECK:
            return vk::kTeal;
        case PAGE_REPAIR:
            return vk::kCoral;
        case PAGE_INFO:
        case PAGE_WHATS_NEW:
        case PAGE_DIAGNOSTICS:
        default:
            return vk::kViolet;
    }
}

AlkuoneActivity::AlkuoneActivity(std::string selfPath) : selfPath_(std::move(selfPath)) {
    addLog(LogSource::LAUNCHER, "AlkuoneActivity: constructor start");
    vk::initDisplayFont();
    addLog(LogSource::LAUNCHER, std::string("Alkuone ") + kAppVersion + " (data " + kDataVersion + ")");
    if (!config_.load()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-01] config.ini not found or unreadable; defaults used");
        // Fresh install: show the short welcome page before the onboarding.
        config_.welcomeSeen = false;
        if (!config_.save()) {
            addLog(LogSource::LAUNCHER, "[E-CFG-02] Cannot save config.ini on the SD card");
        }
        addLog(LogSource::LAUNCHER, "First run: config.ini created");
    } else {
        addLog(LogSource::LAUNCHER, "config.ini loaded");
    }
    // Theme and text size are applied before the first view exists: the first
    // frame already uses the saved choice (no flash of another theme).
    // Each startup step is logged so a launcher that stops here can be
    // located from alkuone.log alone.
    addLog(LogSource::LAUNCHER, "Startup: display prefs");
    applyDisplayPrefs(true);
    addLog(LogSource::LAUNCHER, "Startup: reduce motion");
    a::Application::setReduceMotion(config_.reduceMotion);
    addLog(LogSource::LAUNCHER, "Startup: sound");
    traceStartup("ctor.beforeSound");
    sound::init(config_.soundEnabled);
    traceStartup("ctor.afterSound");
    addLog(LogSource::LAUNCHER, "Startup: config summary");
    traceStartup("ctor.afterSummary");
    addLog(LogSource::LAUNCHER, "Config: account_type=" + config_.playMode + " server_ip=" + config_.serverIp +
                                     " backend_port=" + std::to_string(config_.backendPort) +
                                     " ws_port=" + std::to_string(config_.wsPort) +
                                     " ota_repo=" + (trim(config_.otaRepo).empty() ? "(none)" : trim(config_.otaRepo)) +
                                     " profile_created=" + (config_.profileCreated ? "true" : "false"));
    addLog(LogSource::LAUNCHER, std::string("SD files: config=") + (fileExists(kConfigPath) ? "ok" : "missing") +
                                     " self=" + (fileExists(selfPath_) ? "ok" : "missing") +
                                     " log=" + (fileExists(joinPath(kAppDir, "alkuone.log")) ? "ok" : "missing"));
    addLog(LogSource::LAUNCHER, std::string("romfs: fortnite_ips=") + (dirExists(kRomfsFortniteDir) ? "ok" : "missing") +
                                     " ca=" + (dirExists(kRomfsCaDir) ? "ok" : "missing") +
                                     " nifm=" + (dirExists(kRomfsNifmDir) ? "ok" : "missing"));
    epicAuth_ = loadEpicAuth();
    addLog(LogSource::LAUNCHER, std::string("Epic account: ") + (epicAuth_.valid() ? "signed in" : "not signed in"));
    loadProfilesAtStartup();
    localapi::start(config_.localApiPort);
    localapi::setEnabled(config_.localApiEnabled);
    addLog(LogSource::LAUNCHER, std::string("Alkuone ") + kAppVersion + " initialized");
    addLog(LogSource::BACKEND, "Backend configured: " + config_.serverIp + ":" + std::to_string(config_.backendPort));
    perf::noteStage("activity_init", perf::msSinceStart());

    pageTitles_[PAGE_PLAY]         = "PLAY";
    pageTitles_[PAGE_SERVERS]      = "SERVERS";
    pageTitles_[PAGE_BACKEND]      = "BACKEND";
    pageTitles_[PAGE_SHOP]         = "SHOP";
    pageTitles_[PAGE_LOGS]         = "LOGS";
    pageTitles_[PAGE_INFO]         = "INFO";
    pageTitles_[PAGE_SETTINGS]     = "SETTINGS";
    pageTitles_[PAGE_PLAY_OPTIONS] = "GAME OPTIONS";
    pageTitles_[PAGE_PATCHES]      = "PATCHES & PROXY";
    pageTitles_[PAGE_OTA]          = "OTA UPDATE";
    pageTitles_[PAGE_PROFILE]      = "PROFILE";
    pageTitles_[PAGE_EPIC]         = "EPIC GAMES ACCOUNT";
    pageTitles_[PAGE_VERSIONS]     = "FORTNITE VERSION";
    pageTitles_[PAGE_SEARCH]       = "SEARCH";
    pageTitles_[PAGE_BACKEND_SETUP] = "BACKEND SETUP";
    pageTitles_[PAGE_WHATS_NEW]    = "WHAT'S NEW";
    pageTitles_[PAGE_DIAGNOSTICS]  = "DIAGNOSTICS";
    pageTitles_[PAGE_KEYARTS]      = "KEY ART";
    pageTitles_[PAGE_SELFCHECK]    = "SELF CHECK";
    pageTitles_[PAGE_REPAIR]       = "REPAIR";
    pageTitles_[PAGE_PROFILES]     = "PLAYER PROFILES";
    pageTitles_[PAGE_GAMESERVER]   = "GAME SERVER";
    pageTitles_[PAGE_BOTPRESETS]   = "BOT PRESETS";
    pageTitles_[PAGE_PLAYERS]      = "PLAYERS ONLINE";
    pageTitles_[PAGE_GALLERY]      = "SCREENSHOTS";
    pageTitles_[PAGE_BACKUP]       = "BACKUP & RESTORE";

    buildUi();
    addLog(LogSource::LAUNCHER, "AlkuoneActivity: showing first page");
    showPage(PAGE_PLAY);
    tickSub_ = a::Application::getRunLoopEvent()->subscribe([this]() { tickFrame(); });
    tickSubscribed_ = true;
    addLog(LogSource::LAUNCHER, "AlkuoneActivity: constructor done");
}

void AlkuoneActivity::buildUi() {
    addLog(LogSource::LAUNCHER, "Building root shell");
    root_          = new vk::Shell();
    addLog(LogSource::LAUNCHER, "Building main layout");
    mainLayout_    = buildMainLayout();
    addLog(LogSource::LAUNCHER, "Building onboarding");
    onboardingBox_ = buildOnboarding();
    welcomeBox_    = buildWelcome();
    wizardBox_     = buildWizard();
    root_->addView(mainLayout_);
    root_->addView(onboardingBox_);
    root_->addView(welcomeBox_);
    root_->addView(wizardBox_);

    // Local API: POST /api/launch posts the Play sequence on the UI thread.
    auto apiAlive = root_->aliveToken();
    localapi::setLaunchHandler([this, apiAlive]() -> std::string {
        if (apiAlive.expired()) {
            return "{\"ok\":false,\"error\":\"Alkuone is closing.\"}";
        }
        if (launchRunningFlag_.load()) {
            return "{\"ok\":false,\"error\":\"A launch sequence is already running on the console.\"}";
        }
        if (profileLockedFlag_.load()) {
            return "{\"ok\":false,\"error\":\"The active profile needs its password. Enter it on the console, then launch again.\"}";
        }
        addLog(LogSource::LAUNCHER, "Local API: launch requested from the network");
        a::sync([this, apiAlive]() {
            if (apiAlive.expired()) {
                return;
            }
            startLaunch();
        });
        return "{\"ok\":true,\"message\":\"Launch sequence started on the console.\"}";
    });

    registerRootActions();

    const bool needWelcome = !config_.welcomeSeen;
    const bool needOnboarding = !config_.profileCreated;
    welcomeVisible_ = needWelcome;
    wizardVisible_ = false;
    addLog(LogSource::LAUNCHER, needWelcome ? "Showing welcome page"
                                            : (needOnboarding ? "Showing onboarding (no profile yet)"
                                                              : "Showing main layout"));
    mainLayout_->setVisibility(!needWelcome && !needOnboarding ? a::Visibility::VISIBLE : a::Visibility::GONE);
    onboardingBox_->setVisibility(!needWelcome && needOnboarding ? a::Visibility::VISIBLE : a::Visibility::GONE);
    welcomeBox_->setVisibility(needWelcome ? a::Visibility::VISIBLE : a::Visibility::GONE);
    wizardBox_->setVisibility(a::Visibility::GONE);

    // Aurore calls setContentView(createContentView()) when the activity is pushed.
    // Do not call setContentView here: the second call would delete the tree.
    addLog(LogSource::LAUNCHER, "Root view set");
}

void AlkuoneActivity::registerRootActions() {
    root_->registerAction("Back", a::BUTTON_B, [this](a::View*) {
        if (welcomeVisible_) {
            return true; // the welcome page closes only with Continue or Skip
        }
        if (!config_.profileCreated) {
            return false;
        }
        if (wizardVisible_) {
            return true; // the wizard closes only with its own buttons
        }
        if (page_ == PAGE_SEARCH) {
            showPage(searchReturnPage_);
            return true;
        }
        if (page_ == PAGE_BACKEND_SETUP) {
            showPage(PAGE_BACKEND);
            focusLanding(PAGE_BACKEND);
            return true;
        }
        if (page_ == PAGE_WHATS_NEW) {
            const int back = whatsNewReturnPage_ == PAGE_WHATS_NEW ? PAGE_INFO : whatsNewReturnPage_;
            showPage(back);
            focusLanding(back);
            return true;
        }
        if (page_ == PAGE_REPAIR) {
            showPage(PAGE_SELFCHECK);
            focusLanding(PAGE_SELFCHECK);
            return true;
        }
        if (page_ == PAGE_SELFCHECK) {
            showPage(PAGE_DIAGNOSTICS);
            focusLanding(PAGE_DIAGNOSTICS);
            return true;
        }
        if (page_ == PAGE_DIAGNOSTICS) {
            showPage(PAGE_INFO);
            focusLanding(PAGE_INFO);
            return true;
        }
        if (page_ == PAGE_KEYARTS) {
            showPage(PAGE_PROFILE);
            focusLanding(PAGE_PROFILE);
            return true;
        }
        if (page_ == PAGE_PROFILES) {
            showPage(PAGE_PLAY);
            focusLanding(PAGE_PLAY);
            return true;
        }
        if (page_ == PAGE_BACKUP) {
            showPage(PAGE_SETTINGS);
            focusLanding(PAGE_SETTINGS);
            return true;
        }
        if (page_ == PAGE_GAMESERVER) {
            showPage(PAGE_SERVERS);
            focusLanding(PAGE_SERVERS);
            return true;
        }
        if (page_ == PAGE_BOTPRESETS) {
            showPage(PAGE_GAMESERVER);
            focusLanding(PAGE_GAMESERVER);
            return true;
        }
        if (page_ == PAGE_VERSIONS) {
            showPage(PAGE_PLAY_OPTIONS);
            return true;
        }
        if (page_ == PAGE_PLAY_OPTIONS || page_ == PAGE_EPIC) {
            showPage(PAGE_PLAY);
            return true;
        }
        if (page_ == PAGE_PATCHES || page_ == PAGE_OTA) {
            showPage(PAGE_SETTINGS);
            return true;
        }
        if (page_ != PAGE_PLAY) {
            showPage(PAGE_PLAY);
            return true;
        }
        return false;
    });

    // Controller shortcuts: + opens the quick menu, Y opens the quick search,
    // X runs the page's main action, L/R move between the sidebar sections.
    root_->registerAction("Quick menu", a::BUTTON_START, [this](a::View*) {
        if (welcomeVisible_ || wizardVisible_) {
            return false;
        }
        openQuickMenu();
        return true;
    }, true);
    root_->registerAction("Quick search", a::BUTTON_Y, [this](a::View*) {
        if (welcomeVisible_ || !config_.profileCreated || wizardVisible_) {
            return false;
        }
        openQuickSearch();
        return true;
    }, true);
    root_->registerAction("Quick action", a::BUTTON_X, [this](a::View*) {
        if (welcomeVisible_ || !config_.profileCreated || wizardVisible_) {
            return false;
        }
        contextAction();
        return true;
    }, true);
    root_->registerAction("Previous section", a::BUTTON_LB, [this](a::View*) {
        if (welcomeVisible_ || !config_.profileCreated || wizardVisible_) {
            return false;
        }
        cycleSection(-1);
        return true;
    }, true);
    root_->registerAction("Next section", a::BUTTON_RB, [this](a::View*) {
        if (welcomeVisible_ || !config_.profileCreated || wizardVisible_) {
            return false;
        }
        cycleSection(1);
        return true;
    }, true);
}

AlkuoneActivity::~AlkuoneActivity() {
    if (tickSubscribed_) {
        a::Application::getRunLoopEvent()->unsubscribe(tickSub_);
        tickSubscribed_ = false;
    }
    vk::setBusy(false);
}

void AlkuoneActivity::willAppear(bool resetState) {
    a::Activity::willAppear(resetState);
    if (bootChecked_) {
        return;
    }
    bootChecked_ = true;
    addLog(LogSource::LAUNCHER, "Showing home screen");
    const long long tFirstScreen = perf::msSinceStart();
    // Cached shop and game servers are loaded first: offline the pages show the
    // last known data with its date instead of an empty state.
    loadCaches();
    // Start the background slot batch before the first refresh so the single
    // slot fallback check does not probe a slot a second time.
    if (!isEpicMode(config_) && !config_.backendSlots.empty()) {
        startSlotBatchCheck(true);
    }
    refreshAll();
    addLog(LogSource::LAUNCHER, "Data refreshed");
    perf::noteStage("first_refresh", perf::msSinceStart() - tFirstScreen);
    perf::logMemory("startup");
    startArtworkDownload();
    if (config_.autoUpdateCheck && !trim(config_.otaRepo).empty() && isValidOtaRepo(config_.otaRepo)) {
        startOtaCheck(false);
    }
    if (welcomeVisible_ && welcomeContinueBtn_ != nullptr) {
        a::Application::giveFocus(welcomeContinueBtn_);
    } else if (!config_.profileCreated && onbSubmitBtn_ != nullptr) {
        a::Application::giveFocus(onbSubmitBtn_);
    }
}

a::Box* AlkuoneActivity::buildMainLayout() {
    auto* wrap = new a::Box(a::Axis::ROW);
    wrap->setGrow(1.0f);
    wrap->setWidthPercentage(100.0f);
    wrap->setHeightPercentage(100.0f);
    addLog(LogSource::LAUNCHER, "buildMainLayout: sidebar");
    wrap->addView(buildSidebar());
    addLog(LogSource::LAUNCHER, "buildMainLayout: content");
    wrap->addView(buildContent());
    return wrap;
}

// ---------------------------------------------------------------------------
// First-run welcome page (v1.2.0): three lines, Continue or Skip, once only
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildWelcome() {
    auto* outer = new a::Box(a::Axis::COLUMN);
    outer->setGrow(1.0f);
    outer->setWidthPercentage(100.0f);
    outer->setHeightPercentage(100.0f);
    outer->setAlignItems(a::AlignItems::CENTER);
    outer->setJustifyContent(a::JustifyContent::CENTER);
    outer->setPadding(40.0f, 40.0f, 40.0f, 40.0f);

    auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    card->setWidth(720.0f);
    card->setPadding(26.0f, 32.0f, 26.0f, 32.0f);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setGap(14.0f);

    auto* head = new a::Box(a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setGap(14.0f);
    auto* mark = new vk::RoundedImage();
    mark->setWidth(58.0f);
    mark->setHeight(58.0f);
    mark->setCornerRadius(14.0f);
    mark->setScalingType(a::ImageScalingType::FILL);
    mark->setImageFromRes("img/alkuone_mark.png");
    head->addView(mark);
    auto* titleCol = new a::Box(a::Axis::COLUMN);
    titleCol->setGap(3.0f);
    auto* wm = new a::Image();
    wm->setImageFromRes(vk::wordmarkRes());
    wm->setWidth(148.0f);
    wm->setHeight(40.0f);
    wm->setScalingType(a::ImageScalingType::FIT);
    titleCol->addView(wm);
    titleCol->addView(vk::makeKicker("FIRST RUN · WELCOME", vk::kGold));
    head->addView(titleCol);
    card->addView(head);
    card->addView(makeRule(0.8f));

    card->addView(vk::makeTitle("Welcome to Alkuone", 24.0f, vk::kInk));

    auto addLine = [card](const char* icon, NVGcolor accent, const char* text) {
        auto* row = new a::Box(a::Axis::ROW);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setGap(12.0f);
        row->addView(vk::makeIconTile(icon, accent, 36.0f));
        auto* label = vk::makeLabel(text, 14.0f, vk::kInk);
        label->setLineHeight(1.3f);
        label->setGrow(1.0f);
        row->addView(label);
        card->addView(row);
    };
    addLine("gamepad", vk::kGold, "Alkuone prepares and launches Fortnite on your Switch.");
    addLine("globe", vk::kAccent, "Play on your private Reboot server, or sign in with an Epic account.");
    addLine("save", vk::kTeal, "Settings, profiles, backups and captures stay on your SD card.");


    auto* buttons = new a::Box(a::Axis::ROW);
    buttons->setGap(10.0f);
    buttons->setMarginTop(4.0f);
    auto* skipBtn = new vk::AuroraButton("Skip", false, nullptr, 48.0f);
    skipBtn->setGrow(1.0f);
    skipBtn->registerClickAction([this](a::View*) {
        finishWelcome();
        return true;
    });
    buttons->addView(skipBtn);
    welcomeContinueBtn_ = new vk::AuroraButton("Continue", true, "check", 48.0f);
    welcomeContinueBtn_->setGrow(1.0f);
    welcomeContinueBtn_->registerClickAction([this](a::View*) {
        finishWelcome();
        return true;
    });
    buttons->addView(welcomeContinueBtn_);
    buttons->setDefaultFocusedIndex(1);
    card->addView(buttons);
    card->addView(vk::makeLabel("Shown once on first start. Continue and Skip both go to the account choice.", 11.5f,
                                   vk::kInkMuted, true));

    outer->addView(card);
    return outer;
}

void AlkuoneActivity::finishWelcome() {
    if (!welcomeVisible_) {
        return;
    }
    welcomeVisible_ = false;
    config_.welcomeSeen = true;
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Welcome: cannot save config.ini");
        cu::error("Configuration", "Cannot save config.ini on the SD card.");
    }
    addLog(LogSource::LAUNCHER, "Welcome page passed");
    if (welcomeBox_ != nullptr) {
        welcomeBox_->setVisibility(a::Visibility::GONE);
    }
    if (!config_.profileCreated) {
        if (mainLayout_ != nullptr) {
            mainLayout_->setVisibility(a::Visibility::GONE);
        }
        if (onboardingBox_ != nullptr) {
            onboardingBox_->setVisibility(a::Visibility::VISIBLE);
        }
        refreshOnboarding();
        if (onbSubmitBtn_ != nullptr) {
            a::Application::giveFocus(onbSubmitBtn_);
        }
        a::Application::requestRedraw();
        return;
    }
    if (onboardingBox_ != nullptr) {
        onboardingBox_->setVisibility(a::Visibility::GONE);
    }
    if (mainLayout_ != nullptr) {
        mainLayout_->setVisibility(a::Visibility::VISIBLE);
    }
    refreshAll();
    showPage(PAGE_PLAY);
    focusLanding(PAGE_PLAY);
    if (!isEpicMode(config_) && config_.loadedSlotCount == 0) {
        openWizard();
        return;
    }
    a::Application::requestRedraw();
}

void AlkuoneActivity::applyDisplayPrefs(bool trace) {
    const bool light = themeIsLight(config_);
    if (trace) { addLog(LogSource::LAUNCHER, "Display prefs: palette"); traceStartup("prefs.beforePalette"); }
    vk::setLightTheme(light);
    if (trace) { traceStartup("prefs.beforeVariant"); addLog(LogSource::LAUNCHER, "Display prefs: theme variant"); }
    if (a::Platform* platform = a::Application::getPlatform()) {
        platform->setThemeVariant(light ? a::ThemeVariant::LIGHT : a::ThemeVariant::DARK);
    }
    if (trace) { traceStartup("prefs.beforeText"); addLog(LogSource::LAUNCHER, "Display prefs: text scale"); }
    a::Application::setTextScale(textScaleFor(config_.textSize));
    if (trace) { traceStartup("prefs.beforeDone"); addLog(LogSource::LAUNCHER, "Display prefs: done"); traceStartup("prefs.done"); }
}

void AlkuoneActivity::cycleTheme() {
    config_.theme = themeIsLight(config_) ? "dark" : "light";
    if (!config_.save()) {
        cu::error("Configuration", "Cannot save to sdmc:/switch/Alkuone/config.ini.");
        return;
    }
    addLog(LogSource::LAUNCHER, std::string("Theme: ") + config_.theme);
    applyDisplayPrefs();
    cu::notify(config_.theme == "light" ? "Light theme on" : "Dark theme on", cu::Toast::Done);
    auto alive = root_->aliveToken();
    a::sync([this, alive]() {
        if (!alive.expired()) {
            rebuildUi();
        }
    });
}

void AlkuoneActivity::cycleTextSize() {
    const std::string cur = toLower(trim(config_.textSize));
    config_.textSize = cur == "normal" ? "large" : (cur == "large" ? "xlarge" : "normal");
    if (!config_.save()) {
        cu::error("Configuration", "Cannot save to sdmc:/switch/Alkuone/config.ini.");
        return;
    }
    addLog(LogSource::LAUNCHER, "Text size: " + config_.textSize);
    applyDisplayPrefs();
    cu::notify("Text size: " + textSizeLabel(config_.textSize), cu::Toast::Done);
    auto alive = root_->aliveToken();
    a::sync([this, alive]() {
        if (!alive.expired()) {
            rebuildUi();
        }
    });
}

void AlkuoneActivity::rebuildUi() {
    if (root_ == nullptr) {
        return;
    }
    const int keepPage = page_;
    addLog(LogSource::LAUNCHER, "UI rebuilt (theme " + config_.theme + ", text size " + config_.textSize + ")");
    buildUi();
    recentLogsSig_ = "\x01";
    logsSig_ = "\x01";
    selfCheckSig_ = "\x01";
    wizardFoundSig_ = "\x01";
    profilesSig_ = "\x01";
    gameServerSig_ = "\x01";
    botsSig_ = "\x01";
    playersSig_ = "\x01";
    gallerySig_ = "\x01";
    backupSig_ = "\x01";
    shopSig_.clear();
    slotsSig_.clear();
    gameServersSig_.clear();
    setupTestedFor_.clear();
    localApiSig_.clear();
    shownSidebarAvatar_.clear();
    shownPlayAvatar_.clear();
    shownProfileAvatar_.clear();
    profilesShownAvatar_.clear();
    recentShownAvatar_.clear();
    galleryShownPreview_.clear();
    versionsBuilt_ = false;
    loggedPlayHero_ = false;
    lastSmallKeyartCount_ = -1;
    setContentView(root_);
    refreshAll();
    if (welcomeVisible_) {
        if (welcomeContinueBtn_ != nullptr) {
            a::Application::giveFocus(welcomeContinueBtn_);
        }
    } else if (!config_.profileCreated) {
        if (onbSubmitBtn_ != nullptr) {
            a::Application::giveFocus(onbSubmitBtn_);
        }
    } else {
        showPage(keepPage);
        focusLanding(keepPage);
    }
    a::Application::requestRedraw();
}

// ---------------------------------------------------------------------------
// First-run Profile Onboarding
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildOnboarding() {
    auto* outer = new a::Box(a::Axis::COLUMN);
    outer->setGrow(1.0f);
    outer->setWidthPercentage(100.0f);
    outer->setHeightPercentage(100.0f);
    outer->setAlignItems(a::AlignItems::CENTER);
    outer->setJustifyContent(a::JustifyContent::CENTER);
    outer->setPadding(40.0f, 40.0f, 40.0f, 40.0f);

    auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    card->setWidth(660.0f);
    card->setPadding(26.0f, 32.0f, 26.0f, 32.0f);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setGap(14.0f);

    auto* head = new a::Box(a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setGap(14.0f);
    auto* mark = new vk::RoundedImage();
    mark->setWidth(58.0f);
    mark->setHeight(58.0f);
    mark->setCornerRadius(14.0f);
    mark->setScalingType(a::ImageScalingType::FILL);
    mark->setImageFromRes("img/alkuone_mark.png");
    head->addView(mark);

    auto* titleCol = new a::Box(a::Axis::COLUMN);
    titleCol->setGap(3.0f);
    auto* wm = new a::Image();
    wm->setImageFromRes(vk::wordmarkRes());
    wm->setWidth(148.0f);
    wm->setHeight(40.0f);
    wm->setScalingType(a::ImageScalingType::FIT);
    titleCol->addView(wm);
    titleCol->addView(vk::makeKicker("FIRST RUN · CHOOSE YOUR ACCOUNT", vk::kGold));
    head->addView(titleCol);
    card->addView(head);

    auto* rule = makeRule(0.8f);
    card->addView(rule);

    card->addView(vk::makeTitle("Choose your account", 22.0f, vk::kInk));
    onbChoiceDesc_ = vk::makeLabel("Epic Games account: sign in with a QR code and play on the official servers.\nLocal account: play on your private Reboot server with any Fortnite version.",
                                   12.5f, vk::kInkSoft);
    card->addView(onbChoiceDesc_);

    auto* choiceRow = new a::Box(a::Axis::ROW);
    choiceRow->setGap(8.0f);
    onbEpicBtn_ = new vk::AuroraButton("Epic Games account", false, "globe", 46.0f);
    onbEpicBtn_->setGrow(1.0f);
    onbEpicBtn_->registerClickAction([this](a::View*) {
        onbEpicChoice_ = true;
        refreshOnboardingChoice();
        return true;
    });
    choiceRow->addView(onbEpicBtn_);
    onbLocalBtn_ = new vk::AuroraButton("Local account", false, "user", 46.0f);
    onbLocalBtn_->setGrow(1.0f);
    onbLocalBtn_->registerClickAction([this](a::View*) {
        onbEpicChoice_ = false;
        refreshOnboardingChoice();
        return true;
    });
    choiceRow->addView(onbLocalBtn_);
    card->addView(choiceRow);

    card->addView(vk::makeKicker("LOCAL ACCOUNT DETAILS"));

    auto* userRow = new vk::Panel(8.0f, true);
    userRow->setMinHeight(64.0f);
    userRow->setPadding(9.0f, 16.0f, 9.0f, 14.0f);
    userRow->setGap(13.0f);
    userRow->addView(vk::makeIconTile("user", vk::kAccent, 36.0f));
    auto* ut = new a::Box(a::Axis::COLUMN);
    ut->setGrow(1.0f);
    ut->setGap(1.0f);
    ut->addView(vk::makeTitle("Account name", 15.0f, vk::kInk));
    ut->addView(vk::makeLabel("Shown in the launcher and sent to the local backend", 11.5f, vk::kInkMuted, true));
    userRow->addView(ut);
    onbUserVal_ = vk::makeTitle("Player", 14.5f, vk::kInk);
    userRow->addView(onbUserVal_);
    userRow->addView(chevron());
    userRow->registerClickAction([this](a::View*) {
        editUsername(true);
        return true;
    });
    card->addView(userRow);

    auto* passRow = new vk::Panel(8.0f, true);
    passRow->setMinHeight(64.0f);
    passRow->setPadding(9.0f, 16.0f, 9.0f, 14.0f);
    passRow->setGap(13.0f);
    passRow->addView(vk::makeIconTile("lock", vk::kAccent, 36.0f));
    auto* pt = new a::Box(a::Axis::COLUMN);
    pt->setGrow(1.0f);
    pt->setGap(1.0f);
    pt->addView(vk::makeTitle("Password (optional)", 15.0f, vk::kInk));
    pt->addView(vk::makeLabel("Empty = local account @projectreboot.dev", 11.5f, vk::kInkMuted, true));
    passRow->addView(pt);
    onbPassVal_ = vk::makeTitle("(default)", 14.5f, vk::kInk);
    passRow->addView(onbPassVal_);
    passRow->addView(chevron());
    passRow->registerClickAction([this](a::View*) {
        editPassword(true);
        return true;
    });
    card->addView(passRow);

    onbSubmitBtn_ = new vk::AuroraButton("Create local profile and continue", true, "check", 54.0f);
    onbSubmitBtn_->setMarginTop(4.0f);
    onbSubmitBtn_->registerClickAction([this](a::View*) {
        finishOnboarding();
        return true;
    });
    card->addView(onbSubmitBtn_);

    card->addView(vk::makeLabel("You can change this later in Profile or Settings.", 11.5f, vk::kInkMuted, true));
    outer->addView(card);
    refreshOnboardingChoice();
    return outer;
}

void AlkuoneActivity::refreshOnboardingChoice() {
    if (onbEpicBtn_ != nullptr) {
        onbEpicBtn_->setPrimary(onbEpicChoice_);
    }
    if (onbLocalBtn_ != nullptr) {
        onbLocalBtn_->setPrimary(!onbEpicChoice_);
    }
    if (onbSubmitBtn_ != nullptr) {
        onbSubmitBtn_->setText(onbEpicChoice_ ? "Continue with Epic account" : "Create local profile and continue");
    }
}

void AlkuoneActivity::finishOnboarding() {
    if (trim(config_.username).empty()) {
        config_.username = "Player";
    }
    config_.profileCreated = true;
    config_.playMode = onbEpicChoice_ ? "epic" : "local";
    // A password typed during onboarding is stored as a hash in the active profile, RAM only.
    if (!config_.password.empty() && config_.password != "Rebooted") {
        if (PlayerProfile* act = activeProfile(profiles_); act != nullptr) {
            setProfilePassword(*act, config_.password);
            profileSessionId_ = act->id;
            profileSessionPassword_ = config_.password;
            saveProfiles(profiles_);
        }
    }
    if (!config_.save()) {
        cu::error("Profile", "Cannot save config.ini on the SD card.");
        return;
    }
    syncActiveProfileFromConfig();
    addLog(LogSource::LAUNCHER, "Profile created: " + effectiveUsername(config_));
    onboardingBox_->setVisibility(a::Visibility::GONE);
    if (!isEpicMode(config_) && config_.loadedSlotCount == 0) {
        // Fresh install: no backend slot in config.ini yet, run the 3-step wizard.
        addLog(LogSource::LAUNCHER, "First-run wizard required: no backend slot saved");
        openWizard();
        return;
    }
    mainLayout_->setVisibility(a::Visibility::VISIBLE);
    refreshAll();
    cu::notify("Profile created: " + effectiveUsername(config_), cu::Toast::Done);
    showPage(isEpicMode(config_) ? PAGE_EPIC : PAGE_PLAY);
    focusLanding(isEpicMode(config_) ? PAGE_EPIC : PAGE_PLAY);
}

// ---------------------------------------------------------------------------
// Sidebar
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildSidebar() {
    auto* bar = new vk::Sidebar();
    bar->setWidth(272.0f);
    bar->setPadding(20.0f, 18.0f, 16.0f, 18.0f);
    bar->setDefaultFocusedIndex(5); // navBox

    auto* head = new a::Box(a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setGap(12.0f);
    head->setMarginBottom(14.0f);

    auto* mark = new vk::RoundedImage();
    mark->setImageFromRes("img/alkuone_mark.png");
    mark->setWidth(42.0f);
    mark->setHeight(42.0f);
    mark->setCornerRadius(10.0f);
    mark->setScalingType(a::ImageScalingType::FILL);
    head->addView(mark);

    auto* names = new a::Box(a::Axis::COLUMN);
    names->setGap(3.0f);
    auto* wordmark = new a::Image();
    wordmark->setImageFromRes(vk::wordmarkRes());
    wordmark->setWidth(118.0f);
    wordmark->setHeight(32.0f);
    wordmark->setScalingType(a::ImageScalingType::FIT);
    names->addView(wordmark);
    names->addView(vk::makeKicker("SWITCH LAUNCHER", vk::kGold));
    head->addView(names);
    bar->addView(head);

    auto* topRule = makeRule(0.75f);
    topRule->setMarginBottom(12.0f);
    bar->addView(topRule);

    auto* profile = new vk::Panel(8.0f, true);
    profile->setHeight(58.0f);
    profile->setGap(10.0f);
    profile->setPadding(0.0f, 10.0f, 0.0f, 9.0f);
    profile->setMarginBottom(10.0f);
    profile->setAccessibilityRole(a::AccessibilityRole::BUTTON);

    avatarImg_ = new vk::RoundedImage();
    avatarImg_->setWidth(36.0f);
    avatarImg_->setHeight(36.0f);
    avatarImg_->setCornerRadius(18.0f);
    avatarImg_->setRing(vk::kAccent, vk::kAccent, 1.6f);
    avatarImg_->setScalingType(a::ImageScalingType::FILL);
    avatarImg_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    profile->addView(avatarImg_);

    auto* ptext = new a::Box(a::Axis::COLUMN);
    ptext->setGrow(1.0f);
    ptext->setGap(1.0f);
    userName_ = vk::makeTitle("Player", 14.5f, vk::kInk);
    userMail_ = vk::makeLabel("player@projectreboot.dev", 11.0f, vk::kInkMuted, true);
    ptext->addView(userName_);
    ptext->addView(userMail_);
    profile->addView(ptext);
    profile->addView(chevron());
    profile->registerClickAction([this](a::View*) {
        showPage(PAGE_PROFILE);
        return true;
    });
    bar->addView(profile);

    auto* searchCard = new vk::Panel(8.0f, true);
    searchCard->setHeight(40.0f);
    searchCard->setPadding(0.0f, 12.0f, 0.0f, 12.0f);
    searchCard->setGap(9.0f);
    searchCard->setMarginBottom(16.0f);
    searchCard->setAccessibilityRole(a::AccessibilityRole::BUTTON);
    auto* sicon = new CadranIcon();
    sicon->setIcon("search");
    sicon->setColor(vk::kInkMuted);
    sicon->setWidth(15.0f);
    sicon->setHeight(15.0f);
    searchCard->addView(sicon);
    searchCard->addView(vk::makeLabel("Find a setting", 13.0f, vk::kInkMuted, true));
    searchCard->registerClickAction([this](a::View*) {
        search();
        return true;
    });
    bar->addView(searchCard);

    auto* navLabel = vk::makeKicker("NAVIGATION");
    navLabel->setMarginLeft(6.0f);
    navLabel->setMarginBottom(8.0f);
    bar->addView(navLabel);

    auto* navBox = new a::Box(a::Axis::COLUMN);
    navBox->setGap(4.0f);
    static const char* kIcons[kNavCount] = { "gamepad", "search", "server", "tag", "code", "info", "settings" };
    static const char* kLabels[kNavCount] = { "Play", "Servers", "Backend", "Shop", "Logs", "Info", "Settings" };
    static const NVGcolor kAccents[kNavCount] = { vk::kGold, vk::kTeal, vk::kAccent, vk::kShop, vk::kIris, vk::kViolet, vk::kAmber };
    for (int i = 0; i < kNavCount; ++i) {
        nav_[i] = new vk::NavItem(kIcons[i], kLabels[i], [this, i]() { showPage(navPageForIndex(i)); }, kAccents[i]);
        navBox->addView(nav_[i]);
    }
    bar->addView(navBox);

    bar->addView(growSpacer());

    auto* bottomRule = makeRule(0.75f);
    bottomRule->setMarginBottom(10.0f);
    bar->addView(bottomRule);

    auto* netRow = new a::Box(a::Axis::ROW);
    netRow->setAlignItems(a::AlignItems::CENTER);
    netRow->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    netRow->setMarginBottom(8.0f);
    netPill_ = new vk::StatusPill("Offline", vk::kAmber);
    netRow->addView(netPill_);
    netRow->addView(growSpacer());
    netRow->addView(vk::makeLabel(std::string("v") + kAppVersion, 11.5f, vk::kInkMuted, true));
    bar->addView(netRow);

    // Controller legend: readable on TV and handheld, same wording as the actions.
    hintActionLabel_ = vk::makeLabel("A: select · B: back", 12.5f, vk::kInkSoft, true);
    bar->addView(hintActionLabel_);
    auto* hintKeys = vk::makeLabel("L/R: sections · Y: search · +: menu", 12.0f, vk::kInkMuted, true);
    hintKeys->setMarginTop(2.0f);
    hintKeys->setLineHeight(1.3f);
    bar->addView(hintKeys);
    return bar;
}

// ---------------------------------------------------------------------------
// Content Stage
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildContent() {
    auto* content = new a::Box(a::Axis::COLUMN);
    content->setGrow(1.0f);
    content->setPadding(20.0f, 36.0f, 18.0f, 36.0f);

    auto* top = new a::Box(a::Axis::ROW);
    top->setAlignItems(a::AlignItems::CENTER);
    titleAccent_ = new a::Box();
    titleAccent_->setWidth(6.0f);
    titleAccent_->setHeight(34.0f);
    titleAccent_->setCornerRadius(3.0f);
    titleAccent_->setBackgroundColor(vk::kGold);
    titleAccent_->setFocusable(false);
    titleAccent_->setMarginRight(12.0f);
    top->addView(titleAccent_);
    titleLabel_ = vk::makeDisplay(pageTitles_[PAGE_PLAY], 42.0f, vk::kInk);
    top->addView(titleLabel_);
    top->addView(growSpacer());
    spinner_ = new vk::BusySpinner(22.0f);
    spinner_->setMarginRight(10.0f);
    top->addView(spinner_);
    topPill_ = new vk::StatusPill(std::string("v") + kAppVersion, vk::kAccent);
    top->addView(topPill_);
    content->addView(top);

    auto* topRule = makeRule(0.75f);
    topRule->setMarginTop(10.0f);
    topRule->setMarginBottom(14.0f);
    content->addView(topRule);

    auto* stage = new a::Box(a::Axis::COLUMN);
    stage->setGrow(1.0f);
    addLog(LogSource::LAUNCHER, "buildContent: Play page");
    pageBox_[PAGE_PLAY]         = buildPlayPage();
    addLog(LogSource::LAUNCHER, "buildContent: Servers page");
    pageBox_[PAGE_SERVERS]      = buildServersPage();
    addLog(LogSource::LAUNCHER, "buildContent: Backend page");
    pageBox_[PAGE_BACKEND]      = buildBackendPage();
    addLog(LogSource::LAUNCHER, "buildContent: Shop page");
    pageBox_[PAGE_SHOP]         = buildShopPage();
    addLog(LogSource::LAUNCHER, "buildContent: Logs page");
    pageBox_[PAGE_LOGS]         = buildLogsPage();
    addLog(LogSource::LAUNCHER, "buildContent: Info page");
    pageBox_[PAGE_INFO]         = buildInfoPage();
    addLog(LogSource::LAUNCHER, "buildContent: Settings page");
    pageBox_[PAGE_SETTINGS]     = buildSettingsPage();
    addLog(LogSource::LAUNCHER, "buildContent: Play options page");
    pageBox_[PAGE_PLAY_OPTIONS] = buildPlayOptionsPage();
    addLog(LogSource::LAUNCHER, "buildContent: Patches page");
    pageBox_[PAGE_PATCHES]      = buildPatchesPage();
    addLog(LogSource::LAUNCHER, "buildContent: OTA page");
    pageBox_[PAGE_OTA]          = buildOtaPage();
    addLog(LogSource::LAUNCHER, "buildContent: Profile page");
    pageBox_[PAGE_PROFILE]      = buildProfilePage();
    addLog(LogSource::LAUNCHER, "buildContent: Epic page");
    pageBox_[PAGE_EPIC]         = buildEpicPage();
    addLog(LogSource::LAUNCHER, "buildContent: Versions page");
    pageBox_[PAGE_VERSIONS]     = buildVersionsPage();
    addLog(LogSource::LAUNCHER, "buildContent: Search page");
    pageBox_[PAGE_SEARCH]       = buildSearchPage();
    pageBox_[PAGE_BACKEND_SETUP] = buildBackendSetupPage();
    pageBox_[PAGE_WHATS_NEW]    = buildWhatsNewPage();
    addLog(LogSource::LAUNCHER, "buildContent: Diagnostics page");
    pageBox_[PAGE_DIAGNOSTICS]  = buildDiagnosticsPage();
    addLog(LogSource::LAUNCHER, "buildContent: Key art page");
    pageBox_[PAGE_KEYARTS]      = buildKeyartPage();
    addLog(LogSource::LAUNCHER, "buildContent: Self check page");
    pageBox_[PAGE_SELFCHECK]    = buildSelfCheckPage();
    addLog(LogSource::LAUNCHER, "buildContent: Repair page");
    pageBox_[PAGE_REPAIR]       = buildRepairPage();
    addLog(LogSource::LAUNCHER, "buildContent: Player profiles page");
    pageBox_[PAGE_PROFILES]     = buildProfilesPage();
    addLog(LogSource::LAUNCHER, "buildContent: Game server page");
    pageBox_[PAGE_GAMESERVER]   = buildGameServerPage();
    addLog(LogSource::LAUNCHER, "buildContent: Bot presets page");
    pageBox_[PAGE_BOTPRESETS]   = buildBotPresetsPage();
    addLog(LogSource::LAUNCHER, "buildContent: Players online page");
    pageBox_[PAGE_PLAYERS]      = buildPlayersPage();
    addLog(LogSource::LAUNCHER, "buildContent: Screenshots page");
    pageBox_[PAGE_GALLERY]      = buildGalleryPage();
    addLog(LogSource::LAUNCHER, "buildContent: Backup page");
    pageBox_[PAGE_BACKUP]       = buildBackupPage();
    addLog(LogSource::LAUNCHER, "buildContent: all pages built");
    for (int i = 0; i < kPageCount; ++i) {
        pageBox_[i]->setGrow(1.0f);
        pageBox_[i]->setVisibility(i == PAGE_PLAY ? a::Visibility::VISIBLE : a::Visibility::GONE);
        stage->addView(pageBox_[i]);
    }
    content->addView(stage);
    return content;
}

// ---------------------------------------------------------------------------
// Page 1: Home (Core-style hero + status strip + Recent Activity)
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildPlayPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(12.0f);

    // Hero panel: title, mode switch, backend picker and the PLAY column
    heroPanel_ = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    auto* hero = heroPanel_;
    hero->setAlignItems(a::AlignItems::STRETCH);
    hero->setPadding(18.0f, 22.0f, 16.0f, 22.0f);
    hero->setGap(12.0f);
    hero->setKeyart(artworkAt(artworkDefaultIndex()).key, tintOf(artworkAt(artworkDefaultIndex()).tint));

    auto* upper = new a::Box(a::Axis::ROW);
    upper->setGap(24.0f);
    upper->setAlignItems(a::AlignItems::STRETCH);

    // Left column: kicker, Fortnite wordmark, mode selector, backend selector
    auto* leftCol = new a::Box(a::Axis::COLUMN);
    leftCol->setGrow(1.0f);
    leftCol->setGap(6.0f);
    heroKicker_ = vk::makeKicker("LOCAL ACCOUNT · PRIVATE SERVER", vk::kGold);
    leftCol->addView(heroKicker_);
    leftCol->addView(vk::makeDisplay("FORTNITE", 54.0f, vk::kInk));
    heroSub_ = vk::makeLabel("FortPatcher-NX · All versions", 12.5f, vk::kInkSoft, true);
    leftCol->addView(heroSub_);

    auto* modeLabel = vk::makeKicker("ACCOUNT TYPE", vk::kGold);
    modeLabel->setMarginTop(8.0f);
    leftCol->addView(modeLabel);
    auto* modeRow = new a::Box(a::Axis::ROW);
    modeRow->setGap(8.0f);
    modeEpicBtn_ = new vk::AuroraButton("Epic Games account", false, "globe", 44.0f);
    modeEpicBtn_->setGrow(1.0f);
    modeEpicBtn_->registerClickAction([this](a::View*) {
        setPlayMode("epic");
        return true;
    });
    modeRow->addView(modeEpicBtn_);
    modeLocalBtn_ = new vk::AuroraButton("Local account", false, "server", 44.0f);
    modeLocalBtn_->setGrow(1.0f);
    modeLocalBtn_->registerClickAction([this](a::View*) {
        setPlayMode("local");
        return true;
    });
    modeRow->addView(modeLocalBtn_);
    leftCol->addView(modeRow);

    auto* pickLabel = vk::makeKicker("PRIVATE SERVER / EPIC ACCOUNT", vk::kGold);
    pickLabel->setMarginTop(8.0f);
    leftCol->addView(pickLabel);
    auto* pickRow = new a::Box(a::Axis::ROW);
    pickRow->setGap(8.0f);
    playBackendBtn_ = new vk::AuroraButton("Active backend", false, "server", 44.0f);
    playBackendBtn_->setGrow(1.0f);
    playBackendBtn_->registerClickAction([this](a::View*) {
        if (isEpicMode(config_)) {
            showPage(PAGE_EPIC);
            return true;
        }
        cycleBackend();
        return true;
    });
    pickRow->addView(playBackendBtn_);

    playScanMini_ = new vk::AuroraButton("", false, "search", 44.0f);
    playScanMini_->setWidth(44.0f);
    playScanMini_->registerClickAction([this](a::View*) {
        showPage(PAGE_BACKEND);
        startScanBackends();
        return true;
    });
    pickRow->addView(playScanMini_);
    leftCol->addView(pickRow);
    upper->addView(leftCol);

    // Right column: status + big gold PLAY + prepare button
    auto* rightCol = new a::Box(a::Axis::COLUMN);
    rightCol->setWidth(318.0f);
    rightCol->setJustifyContent(a::JustifyContent::CENTER);
    rightCol->setGap(10.0f);

    heroSeasonKicker_ = vk::makeKicker("CHAPTER 1", vk::kGold);
    rightCol->addView(heroSeasonKicker_);
    heroSeasonTitle_ = vk::makeDisplay("SEASON X", 34.0f, vk::kInk);
    heroSeasonTitle_->setMarginBottom(2.0f);
    rightCol->addView(heroSeasonTitle_);

    auto* statusRow = new a::Box(a::Axis::ROW);
    statusRow->setAlignItems(a::AlignItems::CENTER);
    playStatusPill_ = new vk::StatusPill("Not installed", vk::kAmber);
    statusRow->addView(playStatusPill_);
    rightCol->addView(statusRow);
    playStatusSub_ = vk::makeLabel("Install patches before playing", 12.0f, vk::kInkSoft, true);
    rightCol->addView(playStatusSub_);

    launchBtn_ = new vk::AuroraButton("PLAY", true, "gamepad", 66.0f);
    launchBtn_->registerClickAction([this](a::View*) {
        startLaunch();
        return true;
    });
    rightCol->addView(launchBtn_);

    playInstallBtn_ = new vk::AuroraButton("Install patches & proxy", false, "shield", 40.0f);
    playInstallBtn_->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    rightCol->addView(playInstallBtn_);
    upper->addView(rightCol);
    hero->addView(upper);

    hero->addView(makeRule(0.55f));

    // Bottom account row inside the hero panel
    auto* acct = new a::Box(a::Axis::ROW);
    acct->setAlignItems(a::AlignItems::CENTER);
    acct->setGap(10.0f);
    // Account chip: one press on Home opens the quick profile switcher.
    playProfileChip_ = new vk::Panel(8.0f, true);
    playProfileChip_->setHeight(38.0f);
    playProfileChip_->setPadding(0.0f, 12.0f, 0.0f, 6.0f);
    playProfileChip_->setGap(8.0f);
    playProfileChip_->setAlignItems(a::AlignItems::CENTER);
    playProfileChip_->setAccessibilityRole(a::AccessibilityRole::BUTTON);
    playAvatarImg_ = new vk::RoundedImage();
    playAvatarImg_->setWidth(28.0f);
    playAvatarImg_->setHeight(28.0f);
    playAvatarImg_->setCornerRadius(14.0f);
    playAvatarImg_->setRing(vk::kAccent, vk::kAccent, 1.5f);
    playAvatarImg_->setScalingType(a::ImageScalingType::FILL);
    playAvatarImg_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    playProfileChip_->addView(playAvatarImg_);

    playUserVal_ = vk::makeTitle(effectiveUsername(config_), 14.0f, vk::kInk);
    playProfileChip_->addView(playUserVal_);
    playProfileChip_->addView(vk::makeLabel("·", 13.0f, vk::kInkMuted, true));
    playPassVal_ = vk::makeLabel("(default)", 12.5f, vk::kInkMuted, true);
    playProfileChip_->addView(playPassVal_);
    playProfileChip_->addView(chevron());
    playProfileChip_->registerClickAction([this](a::View*) {
        openProfileSwitcher();
        return true;
    });
    acct->addView(playProfileChip_);
    acct->addView(growSpacer());

    auto* optsBtn = new vk::AuroraButton("Options", false, "settings", 36.0f);
    optsBtn->setWidth(126.0f);
    optsBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY_OPTIONS);
        return true;
    });
    acct->addView(optsBtn);

    auto* profBtn = new vk::AuroraButton("Profile", false, "user", 36.0f);
    profBtn->setWidth(112.0f);
    profBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PROFILE);
        return true;
    });
    acct->addView(profBtn);

    hero->addView(acct);
    page->addView(hero);

    // Quick resume: last used local profile card (v1.0.0)
    recentProfileCard_ = new vk::Panel(10.0f, false, a::Axis::ROW);
    recentProfileCard_->setPadding(10.0f, 16.0f, 10.0f, 16.0f);
    recentProfileCard_->setGap(12.0f);
    recentProfileCard_->setAlignItems(a::AlignItems::CENTER);
    recentProfileCard_->setAccentStrip(vk::kAmber, true);
    recentProfileCard_->setVisibility(a::Visibility::GONE);
    recentProfileAvatar_ = new vk::RoundedImage();
    recentProfileAvatar_->setWidth(42.0f);
    recentProfileAvatar_->setHeight(42.0f);
    recentProfileAvatar_->setCornerRadius(21.0f);
    recentProfileAvatar_->setRing(vk::kAmber, vk::kAmber, 1.6f);
    recentProfileAvatar_->setScalingType(a::ImageScalingType::FILL);
    recentProfileAvatar_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    recentProfileCard_->addView(recentProfileAvatar_);
    auto* recentCol = new a::Box(a::Axis::COLUMN);
    recentCol->setGrow(1.0f);
    recentCol->setGap(1.0f);
    recentCol->addView(vk::makeKicker("LAST PROFILE", vk::kAmber));
    recentProfileName_ = vk::makeTitle("-", 16.0f, vk::kInk);
    recentCol->addView(recentProfileName_);
    recentProfileMeta_ = vk::makeLabel("", 11.5f, vk::kInkSoft, true);
    recentCol->addView(recentProfileMeta_);
    recentProfileCard_->addView(recentCol);
    recentProfileBtn_ = new vk::AuroraButton("Play again", true, "bolt", 38.0f);
    recentProfileBtn_->setWidth(270.0f);
    recentProfileBtn_->registerClickAction([this](a::View*) {
        if (launchRunning_ || installBusy_) {
            return true;
        }
        const std::string id = recentProfileId_;
        if (id.empty()) {
            return true;
        }
        if (profiles_.activeId != id) {
            switchProfile(id);
        }
        startLaunch();
        return true;
    });
    recentProfileCard_->addView(recentProfileBtn_);
    page->addView(recentProfileCard_);

    // One-button Play progress card (hidden when idle)
    launchProgCard_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    launchProgCard_->setPadding(12.0f, 18.0f, 12.0f, 18.0f);
    launchProgCard_->setGap(8.0f);
    launchProgCard_->setAccentStrip(vk::kGold, true);
    launchProgCard_->setVisibility(a::Visibility::GONE);
    auto* progRow = new a::Box(a::Axis::ROW);
    progRow->setAlignItems(a::AlignItems::CENTER);
    progRow->setGap(12.0f);
    launchStepLabel_ = vk::makeLabel("Checking profile...", 13.5f, vk::kInk, true);
    launchStepLabel_->setGrow(1.0f);
    progRow->addView(launchStepLabel_);
    launchCancelBtn_ = new vk::AuroraButton("Cancel", false, "stop", 34.0f);
    launchCancelBtn_->setWidth(132.0f);
    launchCancelBtn_->registerClickAction([this](a::View*) {
        cancelLaunch();
        return true;
    });
    progRow->addView(launchCancelBtn_);
    launchProgCard_->addView(progRow);
    launchBar_ = new ck::Bar();
    launchBar_->setHeight(8.0f);
    launchProgCard_->addView(launchBar_);
    page->addView(launchProgCard_);

    // Launch failure card: which step failed and what to do
    launchErrorCard_ = new vk::Panel(10.0f, false, a::Axis::ROW);
    launchErrorCard_->setPadding(10.0f, 16.0f, 10.0f, 16.0f);
    launchErrorCard_->setGap(12.0f);
    launchErrorCard_->setAlignItems(a::AlignItems::CENTER);
    launchErrorCard_->setAccentStrip(vk::kCoral, true);
    launchErrorCard_->setVisibility(a::Visibility::GONE);
    launchErrorCard_->addView(vk::makeIconTile("alert", vk::kCoral, 30.0f));
    launchErrorLabel_ = vk::makeLabel("", 12.5f, vk::kInk);
    launchErrorLabel_->setGrow(1.0f);
    launchErrorLabel_->setLineHeight(1.3f);
    launchErrorCard_->addView(launchErrorLabel_);
    page->addView(launchErrorCard_);

    // 4-column status strip
    playStrip_ = new vk::Panel(10.0f, false, a::Axis::ROW);
    playStrip_->setPadding(12.0f, 20.0f, 12.0f, 20.0f);
    playStrip_->setGap(16.0f);
    playStrip_->addView(makeStripCell("SERVERS", vk::kTeal, stripServersVal_, stripServersSub_));
    playStrip_->addView(makeStripCell("BACKEND", vk::kAccent, stripBackendVal_, stripBackendSub_));
    playStrip_->addView(makeStripCell("PATCHES", vk::kGold, stripPatchesVal_, stripPatchesSub_));
    playStrip_->addView(makeStripCell("XMPP / MCP", vk::kIris, stripXmppVal_, stripXmppSub_));
    page->addView(playStrip_);

    // Recent activity
    auto* recentHead = new a::Box(a::Axis::ROW);
    recentHead->setAlignItems(a::AlignItems::CENTER);
    recentHead->setMarginTop(2.0f);
    recentHead->addView(vk::makeKicker("RECENT ACTIVITY", vk::kIris));
    recentHead->addView(growSpacer());
    auto* allLogsBtn = new vk::AuroraButton("All logs", false, "code", 32.0f);
    allLogsBtn->setWidth(166.0f);
    allLogsBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_LOGS);
        return true;
    });
    recentHead->addView(allLogsBtn);
    page->addView(recentHead);

    recentLogsBox_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    recentLogsBox_->setAlignItems(a::AlignItems::STRETCH);
    recentLogsBox_->setPadding(10.0f, 14.0f, 10.0f, 14.0f);
    recentLogsBox_->setGap(3.0f);
    recentLogsBox_->setMinHeight(88.0f);
    page->addView(recentLogsBox_);

    return page;
}

void AlkuoneActivity::cycleBackend() {
    if (backends_.empty()) {
        showPage(PAGE_BACKEND);
        cu::notify("Scan the network to find local backends", cu::Toast::Info);
        return;
    }
    int curIdx = -1;
    for (size_t i = 0; i < backends_.size(); ++i) {
        if (backends_[i].ip == config_.serverIp) {
            curIdx = static_cast<int>(i);
            break;
        }
    }
    int nextIdx = (curIdx + 1) % static_cast<int>(backends_.size());
    selectBackend(backends_[static_cast<size_t>(nextIdx)]);
}

// ---------------------------------------------------------------------------
// Play > Options sub-view
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildPlayOptionsPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* verRow = new vk::Panel(10.0f, true);
    verRow->setMinHeight(74.0f);
    verRow->setPadding(10.0f, 20.0f, 10.0f, 18.0f);
    verRow->setGap(14.0f);
    verRow->addView(vk::makeIconTile("download", vk::kGold, 38.0f));
    auto* vt = new a::Box(a::Axis::COLUMN);
    vt->setGrow(1.0f);
    vt->setGap(2.0f);
    vt->addView(vk::makeTitle("Fortnite version / patches", 16.0f, vk::kInk));
    vt->addView(vk::makeLabel("Switchable FortPatcher-NX patches (private server mode)", 12.0f, vk::kInkSoft, true));
    verRow->addView(vt);
    optionsVersionVal_ = vk::makeTitle(selectedPatchLabel(config_), 14.0f, vk::kGold);
    verRow->addView(optionsVersionVal_);
    verRow->addView(chevron());
    verRow->registerClickAction([this](a::View*) {
        showPage(PAGE_VERSIONS);
        return true;
    });
    page->addView(verRow);

    auto* row = new vk::Panel(10.0f, true);
    row->setMinHeight(80.0f);
    row->setPadding(14.0f, 20.0f, 14.0f, 18.0f);
    row->setGap(14.0f);
    row->addView(vk::makeIconTile("settings", vk::kAccent, 38.0f));
    auto* texts = new a::Box(a::Axis::COLUMN);
    texts->setGrow(1.0f);
    texts->setGap(2.0f);
    texts->addView(vk::makeTitle("Custom launch arguments", 16.0f, vk::kInk));
    texts->addView(vk::makeLabel("Extra arguments passed in UECommandLine.txt", 12.0f, vk::kInkSoft, true));
    row->addView(texts);
    optionsArgsVal_ = vk::makeLabel("None", 13.0f, vk::kInkMuted, true);
    row->addView(optionsArgsVal_);
    row->addView(chevron());
    row->registerClickAction([this](a::View*) {
        editCustomArgs();
        return true;
    });
    page->addView(row);

    auto* resetCard = new vk::Panel(10.0f, false);
    resetCard->setMinHeight(78.0f);
    resetCard->setPadding(12.0f, 20.0f, 12.0f, 18.0f);
    resetCard->setGap(14.0f);
    resetCard->addView(vk::makeIconTile("restore", vk::kAmber, 38.0f));
    auto* rt = new a::Box(a::Axis::COLUMN);
    rt->setGrow(1.0f);
    rt->setGap(2.0f);
    rt->addView(vk::makeTitle("Reset patches", 16.0f, vk::kInk));
    rt->addView(vk::makeLabel("Restores the console's original files", 12.0f, vk::kInkSoft, true));
    resetCard->addView(rt);
    auto* resetBtn = new vk::AuroraButton("Reset", false, "restore", 40.0f);
    resetBtn->setWidth(158.0f);
    resetBtn->registerClickAction([this](a::View*) {
        startRestore();
        return true;
    });
    resetCard->addView(resetBtn);
    page->addView(resetCard);

    page->addView(growSpacer());
    auto* backBtn = new vk::AuroraButton("Back to Play", false, "chevron-left", 44.0f);
    backBtn->setWidth(184.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY);
        return true;
    });
    page->addView(backBtn);
    return page;
}

// ---------------------------------------------------------------------------
// CoreV2-style Server / Backend Card
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::makeServerCard(const BackendInfo& info, bool forBackendPage) {
    auto* card = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setPadding(12.0f, 18.0f, 12.0f, 20.0f);
    card->setGap(6.0f);
    const NVGcolor accent = statusColorForBackend(info);
    card->setAccentStrip(accent, true);

    auto* top = new a::Box(a::Axis::ROW);
    top->setAlignItems(a::AlignItems::CENTER);
    top->setGap(8.0f);
    std::string heading = info.name + (forBackendPage ? " online" : "");
    top->addView(vk::makeTitle(heading, 18.0f, vk::kInk));

    std::string launcherTag = "Reboot";
    if (info.kind == "corev2") {
        launcherTag = "CoreV2";
    } else if (info.kind == "retilted") {
        launcherTag = "Retilted";
    } else if (info.kind == "neonite") {
        launcherTag = "Neonite";
    } else if (info.kind == "game") {
        launcherTag = "Game";
    } else if (info.kind == "unknown") {
        launcherTag = "LAN";
    }
    top->addView(new vk::StatusPill(launcherTag, vk::kAccent));
    if (!info.fortniteBuild.empty()) {
        top->addView(new vk::StatusPill("Fortnite " + info.fortniteBuild, vk::kGold));
    }
    if (info.hasGameServer && info.gamePort > 0) {
        top->addView(new vk::StatusPill("Game:" + std::to_string(info.gamePort), vk::kTeal));
    }
    top->addView(growSpacer());
    top->addView(new vk::StatusPill(info.statusText, accent));
    card->addView(top);

    card->addView(vk::makeLabel(info.detail, 12.5f, vk::kInkSoft, true));

    auto* actions = new a::Box(a::Axis::ROW);
    actions->setGap(8.0f);
    actions->setMarginTop(4.0f);
    const bool isCurrent = info.ip == config_.serverIp &&
                           (info.httpPort == 0 || info.httpPort == config_.backendPort);
    const std::string useLabel = isCurrent ? std::string("Selected")
                                           : (forBackendPage ? std::string("SELECT") : std::string("USE"));
    auto* useBtn = new vk::AuroraButton(useLabel, !isCurrent, "check", 40.0f);
    useBtn->setWidth(194.0f);
    useBtn->registerClickAction([this, info](a::View*) {
        selectBackend(info);
        return true;
    });
    actions->addView(useBtn);

    auto* testBtn = new vk::AuroraButton("Test XMPP/MCP", false, "bolt", 40.0f);
    testBtn->setWidth(190.0f);
    testBtn->registerClickAction([this, info](a::View*) {
        testBackendConnection(info.ip, info.httpPort > 0 ? info.httpPort : (info.gamePort > 0 ? info.gamePort : 3551),
                              info.wsPort > 0 ? info.wsPort : 80);
        return true;
    });
    actions->addView(testBtn);
    card->addView(actions);
    return card;
}

// ---------------------------------------------------------------------------
// Page 2: Serveurs
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildServersPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* topRow = new a::Box(a::Axis::ROW);
    topRow->setAlignItems(a::AlignItems::CENTER);
    topRow->setMarginBottom(12.0f);
    serversMeta_ = vk::makeLabel("Battle Royale · local servers & matchmaking", 13.0f, vk::kInkSoft, true);
    topRow->addView(serversMeta_);
    topRow->addView(growSpacer());
    auto* gsCtrlBtn = new vk::AuroraButton("Game server", false, "server", 42.0f);
    gsCtrlBtn->setWidth(192.0f);
    gsCtrlBtn->setMarginRight(8.0f);
    gsCtrlBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_GAMESERVER);
        focusLanding(PAGE_GAMESERVER);
        return true;
    });
    topRow->addView(gsCtrlBtn);
    serversScanBtn_ = new vk::AuroraButton("Scan", false, "refresh", 42.0f);
    serversScanBtn_->setWidth(164.0f);
    serversScanBtn_->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    topRow->addView(serversScanBtn_);
    page->addView(topRow);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* listWrap = new a::Box(a::Axis::COLUMN);
    listWrap->setGap(8.0f);
    listWrap->setPadding(0.0f, 2.0f, 0.0f, 2.0f);

    serversEmpty_ = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    serversEmpty_->setAlignItems(a::AlignItems::CENTER);
    serversEmpty_->setJustifyContent(a::JustifyContent::CENTER);
    serversEmpty_->setPadding(14.0f, 24.0f, 14.0f, 24.0f);
    serversEmpty_->setGap(6.0f);
    serversEmpty_->addView(vk::makeDisplay("NO BACKEND FOUND", 28.0f, vk::kInk));
    serversEmpty_->addView(vk::makeLabel("Host a server (CoreV2, Reboot, Retilted, Neonite) and scan your local network.",
                                         12.5f, vk::kInkSoft, true));
    auto* emptyBtn = new vk::AuroraButton("SCAN LOCAL NETWORK", true, "search", 42.0f);
    emptyBtn->setMarginTop(4.0f);
    emptyBtn->setWidth(320.0f);
    emptyBtn->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    serversEmpty_->addView(emptyBtn);
    listWrap->addView(serversEmpty_);

    serversList_ = new a::Box(a::Axis::COLUMN);
    serversList_->setGap(8.0f);
    serversList_->setVisibility(a::Visibility::GONE);
    listWrap->addView(serversList_);

    auto* gsHead = new a::Box(a::Axis::ROW);
    gsHead->setAlignItems(a::AlignItems::CENTER);
    gsHead->setMarginTop(6.0f);
    gsHead->addView(vk::makeKicker("LOCAL GAME SERVERS", vk::kTeal));
    gsHead->addView(growSpacer());
    gameServersMeta_ = vk::makeLabel("Not checked", 11.5f, vk::kInkMuted, true);
    gameServersMeta_->setMarginRight(8.0f);
    gsHead->addView(gameServersMeta_);
    gameServersRefreshBtn_ = new vk::AuroraButton("Fetch", false, "refresh", 34.0f);
    gameServersRefreshBtn_->setWidth(112.0f);
    gameServersRefreshBtn_->registerClickAction([this](a::View*) {
        startGameServersFetch(true);
        return true;
    });
    gsHead->addView(gameServersRefreshBtn_);
    listWrap->addView(gsHead);

    gameServersList_ = new a::Box(a::Axis::COLUMN);
    gameServersList_->setGap(8.0f);
    gameServersList_->setMarginBottom(4.0f);
    listWrap->addView(gameServersList_);
    scroll->setContentView(listWrap);
    page->addView(scroll);
    return page;
}

// ---------------------------------------------------------------------------
// Page 3: Backend
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildBackendPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* body = new a::Box(a::Axis::COLUMN);
    body->setGap(10.0f);

    auto* cur = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    cur->setAlignItems(a::AlignItems::STRETCH);
    cur->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    cur->setGap(8.0f);

    auto* curTop = new a::Box(a::Axis::ROW);
    curTop->setAlignItems(a::AlignItems::CENTER);
    auto* curText = new a::Box(a::Axis::COLUMN);
    curText->setGrow(1.0f);
    curText->setGap(2.0f);
    curText->addView(vk::makeKicker("ACTIVE BACKEND", vk::kAccent));
    backendCurrentTitle_ = vk::makeTitle("Active backend", 20.0f, vk::kInk);
    backendCurrentSub_   = vk::makeLabel("127.0.0.1:3551", 13.0f, vk::kInkSoft, true);
    curText->addView(backendCurrentTitle_);
    curText->addView(backendCurrentSub_);
    curTop->addView(curText);

    backendTestBtn_ = new vk::AuroraButton("Test MCP", false, "bolt", 40.0f);
    backendTestBtn_->setWidth(150.0f);
    backendTestBtn_->registerClickAction([this](a::View*) {
        startMcpProbe(true);
        return true;
    });
    curTop->addView(backendTestBtn_);
    cur->addView(curTop);

    auto* pills = new a::Box(a::Axis::ROW);
    pills->setGap(8.0f);
    backendPillHttp_ = new vk::StatusPill("HTTP ?", vk::kInkMuted);
    backendPillTls_  = new vk::StatusPill("TLS 443 ?", vk::kInkMuted);
    backendPillMcp_  = new vk::StatusPill("MCP ?", vk::kInkMuted);
    backendPillXmpp_ = new vk::StatusPill("XMPP ?", vk::kInkMuted);
    pills->addView(backendPillHttp_);
    pills->addView(backendPillTls_);
    pills->addView(backendPillMcp_);
    pills->addView(backendPillXmpp_);
    cur->addView(pills);
    backendMcpLabel_ = vk::makeLabel("MCP API: not tested", 12.0f, vk::kInkSoft, true);
    cur->addView(backendMcpLabel_);
    body->addView(cur);

    auto* bar = new a::Box(a::Axis::ROW);
    bar->setGap(10.0f);
    backendScanBtn_ = new vk::AuroraButton("SCAN NETWORK", true, "search", 46.0f);
    backendScanBtn_->setGrow(1.0f);
    backendScanBtn_->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    bar->addView(backendScanBtn_);

    auto* setupGuideBtn = new vk::AuroraButton("Setup guide", false, "list", 46.0f);
    setupGuideBtn->setWidth(178.0f);
    setupGuideBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_BACKEND_SETUP);
        focusLanding(PAGE_BACKEND_SETUP);
        return true;
    });
    bar->addView(setupGuideBtn);

    auto* proxyPatchBtn = new vk::AuroraButton("Install patches & proxy", false, "shield", 46.0f);
    proxyPatchBtn->setGrow(1.0f);
    proxyPatchBtn->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    bar->addView(proxyPatchBtn);
    body->addView(bar);

    backendProgressCard_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    backendProgressCard_->setAlignItems(a::AlignItems::STRETCH);
    backendProgressCard_->setPadding(12.0f, 18.0f, 12.0f, 18.0f);
    backendProgressCard_->setGap(8.0f);
    backendProgressLabel_ = vk::makeLabel("Scanning local network...", 13.0f, vk::kInkSoft, true);
    backendProgressCard_->addView(backendProgressLabel_);
    backendBar_ = new ck::Bar();
    backendBar_->setHeight(8.0f);
    backendProgressCard_->addView(backendBar_);
    backendProgressCard_->setVisibility(a::Visibility::GONE);
    body->addView(backendProgressCard_);

    auto* slotsHead = new a::Box(a::Axis::ROW);
    slotsHead->setAlignItems(a::AlignItems::CENTER);
    slotsHead->setMarginTop(4.0f);
    slotsHead->addView(vk::makeKicker("BACKEND SLOTS", vk::kAccent));
    slotsHead->addView(growSpacer());
    addSlotBtn_ = new vk::AuroraButton("Add slot", false, "server", 36.0f);
    addSlotBtn_->setWidth(148.0f);
    addSlotBtn_->registerClickAction([this](a::View*) {
        addSlotFlow();
        return true;
    });
    slotsHead->addView(addSlotBtn_);
    body->addView(slotsHead);

    slotsList_ = new a::Box(a::Axis::COLUMN);
    slotsList_->setGap(8.0f);
    body->addView(slotsList_);

    auto* detectedHead = new a::Box(a::Axis::ROW);
    detectedHead->setMarginTop(6.0f);
    detectedHead->addView(vk::makeKicker("DETECTED ON LAN", vk::kTeal));
    body->addView(detectedHead);

    backendResultsList_ = new a::Box(a::Axis::COLUMN);
    backendResultsList_->setGap(8.0f);
    body->addView(backendResultsList_);

    scroll->setContentView(body);
    page->addView(scroll);
    return page;
}

// ---------------------------------------------------------------------------
// Page 3b: Shop (local account only)
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildShopPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* top = new vk::Panel(12.0f, false, a::Axis::ROW);
    top->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    top->setGap(14.0f);
    top->addView(vk::makeIconTile("tag", vk::kShop, 44.0f));
    auto* texts = new a::Box(a::Axis::COLUMN);
    texts->setGrow(1.0f);
    texts->setGap(2.0f);
    texts->addView(vk::makeKicker("LOCAL SHOP · V-BUCKS", vk::kShop));
    shopBalanceLabel_ = vk::makeTitle("V-Bucks: -", 22.0f, vk::kInk);
    texts->addView(shopBalanceLabel_);
    shopStatusLabel_ = vk::makeLabel("Shop not loaded. Press Refresh.", 12.0f, vk::kInkSoft);
    texts->addView(shopStatusLabel_);
    top->addView(texts);
    shopRefreshBtn_ = new vk::AuroraButton("Refresh", false, "refresh", 42.0f);
    shopRefreshBtn_->setWidth(148.0f);
    shopRefreshBtn_->registerClickAction([this](a::View*) {
        startShopRefresh(true);
        return true;
    });
    top->addView(shopRefreshBtn_);
    page->addView(top);

    shopBanner_ = new vk::Panel(8.0f, false, a::Axis::ROW);
    shopBanner_->setAlignItems(a::AlignItems::CENTER);
    shopBanner_->setPadding(8.0f, 12.0f, 8.0f, 14.0f);
    shopBanner_->setGap(10.0f);
    shopBanner_->setAccentStrip(vk::kAmber, true);
    shopBanner_->addView(vk::makeIconTile("alert", vk::kAmber, 28.0f));
    shopBannerLabel_ = vk::makeLabel("Offline, showing cached data", 13.0f, vk::kInk);
    shopBannerLabel_->setGrow(1.0f);
    shopBanner_->addView(shopBannerLabel_);
    shopBanner_->setVisibility(a::Visibility::GONE);
    page->addView(shopBanner_);

    shopLockerLabel_ = vk::makeLabel("Locker: not loaded", 12.0f, vk::kInkMuted, true);
    shopLockerLabel_->setMarginLeft(4.0f);
    page->addView(shopLockerLabel_);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    shopItemsBox_ = new a::Box(a::Axis::COLUMN);
    shopItemsBox_->setGap(8.0f);
    shopItemsBox_->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    scroll->setContentView(shopItemsBox_);
    page->addView(scroll);
    return page;
}

// ---------------------------------------------------------------------------
// Page 4: Logs
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildLogsPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    // Filter tabs row (Tout / Lanceur / Backend / Patchs)
    auto* tabs = new a::Box(a::Axis::ROW);
    tabs->setGap(8.0f);
    static const char* kLabels[4] = { "All", "Launcher", "Backend", "Patches" };
    for (int i = 0; i < 4; ++i) {
        int f = i == 0 ? -1 : (i - 1);
        logTabBtn_[i] = new vk::AuroraButton(kLabels[i], false, nullptr, 38.0f);
        logTabBtn_[i]->setWidth(118.0f);
        logTabBtn_[i]->registerClickAction([this, f](a::View*) {
            logSourceFilter_ = f;
            refreshLogsPage();
            return true;
        });
        tabs->addView(logTabBtn_[i]);
    }
    tabs->addView(growSpacer());
    auto* clearBtn = new vk::AuroraButton("Clear", false, "restore", 38.0f);
    clearBtn->setWidth(128.0f);
    clearBtn->registerClickAction([this](a::View*) {
        clearLogs();
        addLog(LogSource::LAUNCHER, "Logs cleared");
        refreshAll();
        return true;
    });
    tabs->addView(clearBtn);
    page->addView(tabs);

    // Filter input
    auto* filterCard = new vk::Panel(8.0f, true);
    filterCard->setHeight(42.0f);
    filterCard->setPadding(0.0f, 14.0f, 0.0f, 14.0f);
    filterCard->setGap(10.0f);
    auto* ficon = new CadranIcon();
    ficon->setIcon("search");
    ficon->setColor(vk::kInkMuted);
    ficon->setWidth(15.0f);
    ficon->setHeight(15.0f);
    filterCard->addView(ficon);
    logFilterVal_ = vk::makeLabel("Filter lines...", 13.0f, vk::kInkMuted, true);
    filterCard->addView(logFilterVal_);
    filterCard->registerClickAction([this](a::View*) {
        editLogFilter();
        return true;
    });
    page->addView(filterCard);

    // Scrollable log console
    auto* termCard = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    termCard->setGrow(1.0f);
    termCard->setAlignItems(a::AlignItems::STRETCH);
    termCard->setPadding(12.0f, 14.0f, 12.0f, 14.0f);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    logLinesBox_ = new a::Box(a::Axis::COLUMN);
    logLinesBox_->setGap(3.0f);
    scroll->setContentView(logLinesBox_);
    termCard->addView(scroll);
    page->addView(termCard);

    return page;
}

// ---------------------------------------------------------------------------
// Page 5: Info
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildInfoPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* top = new vk::Panel(12.0f, false, a::Axis::ROW);
    top->setPadding(20.0f, 22.0f, 20.0f, 20.0f);
    top->setGap(16.0f);
    auto* mark = new vk::RoundedImage();
    mark->setImageFromRes("img/alkuone_mark.png");
    mark->setWidth(72.0f);
    mark->setHeight(72.0f);
    mark->setCornerRadius(16.0f);
    mark->setScalingType(a::ImageScalingType::FILL);
    top->addView(mark);

    auto* texts = new a::Box(a::Axis::COLUMN);
    texts->setGrow(1.0f);
    texts->setGap(4.0f);
    auto* infoWordmark = new a::Image();
    infoWordmark->setImageFromRes(vk::wordmarkRes());
    infoWordmark->setWidth(164.0f);
    infoWordmark->setHeight(44.0f);
    infoWordmark->setScalingType(a::ImageScalingType::FIT);
    texts->addView(infoWordmark);
    texts->addView(vk::makeTitle("by static270", 14.0f, vk::kAccent));
    texts->addView(vk::makeLabel(std::string("Fortnite launcher for Nintendo Switch · version ") + kAppVersion, 12.5f,
                                 vk::kInkSoft, true));
    top->addView(texts);
    top->addView(new vk::StatusPill("GPLv3", vk::kAccent));
    page->addView(top);

    auto* body = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    body->setAlignItems(a::AlignItems::STRETCH);
    body->setPadding(18.0f, 22.0f, 18.0f, 22.0f);
    body->setGap(10.0f);
    body->setMarginTop(12.0f);
    body->addView(vk::makeKicker("ABOUT", vk::kViolet));
    auto para = [&](const std::string& text) {
        auto* l = vk::makeLabel(text, 13.0f, vk::kInkSoft);
        l->setLineHeight(1.4f);
        body->addView(l);
    };
    para("Alkuone launches Fortnite on Nintendo Switch with either an Epic Games account on the official servers, or a local account on a private Reboot server.");
    para("Epic Games account: sign in once with a QR code or link from a phone or PC. At launch, Alkuone exchanges the stored device token for a sign-in code and writes UECommandLine.txt. Only the Fortnite patches stay installed.");
    para("Local account: FortPatcher-NX patches per version, SSL CA bypass, NIFM patch, Atmosphere hosts redirect and UECommandLine.txt. The network scan finds local backends (CoreV2, Reboot, Retilted, Neonite) and checks HTTP, TLS, MCP and XMPP.");
    para("Interface: Aurore and Cadran (GPLv3). Patches: FortPatcher-NX (MIT). Thanks to FortniteSwitchLatestLauncher and FortPatcher-NX.");
    page->addView(body);

    page->addView(growSpacer());
    auto* infoRow = new a::Box(a::Axis::ROW);
    infoRow->setGap(10.0f);
    auto* whatsNewBtn = new vk::AuroraButton("What's new", false, "sparkle", 44.0f);
    whatsNewBtn->setWidth(184.0f);
    whatsNewBtn->registerClickAction([this](a::View*) {
        openWhatsNew();
        return true;
    });
    infoRow->addView(whatsNewBtn);
    auto* diagBtn = new vk::AuroraButton("Diagnostics", false, "activity", 44.0f);
    diagBtn->setWidth(184.0f);
    diagBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_DIAGNOSTICS);
        focusLanding(PAGE_DIAGNOSTICS);
        return true;
    });
    infoRow->addView(diagBtn);
    infoRow->addView(growSpacer());
    auto* backBtn = new vk::AuroraButton("Back to Play", false, "chevron-left", 44.0f);
    backBtn->setWidth(184.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY);
        return true;
    });
    infoRow->addView(backBtn);
    page->addView(infoRow);
    return page;
}

// ---------------------------------------------------------------------------
// Page 6: Paramètres
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildSettingsPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    // Scrolling column: 17 rows with the Large and Very large text sizes.
    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* list = new a::Box(a::Axis::COLUMN);
    list->setPadding(2.0f, 2.0f, 8.0f, 4.0f);
    scroll->setContentView(list);
    page->addView(scroll);

    auto makeRow = [list](const char* icon, NVGcolor accent, const std::string& title,
                          const std::string& subtitle, a::Label*& valueOut, const char* trailingText,
                          bool withChevron, std::function<void()> onClick) {
        auto* card = new vk::Panel(8.0f, true);
        // Minimum height only: rows grow with the Large and Very large text sizes.
        card->setMinHeight(46.0f);
        card->setPadding(7.0f, 16.0f, 7.0f, 14.0f);
        card->setGap(12.0f);
        card->setMarginTop(3.0f);
        card->addView(vk::makeIconTile(icon, accent, 30.0f));
        auto* texts = new a::Box(a::Axis::COLUMN);
        texts->setGrow(1.0f);
        texts->setGap(0.0f);
        texts->addView(vk::makeTitle(title, 14.5f, vk::kInk));
        texts->addView(vk::makeLabel(subtitle, 11.0f, vk::kInkSoft, true));
        card->addView(texts);
        if (trailingText != nullptr) {
            auto* lbl = vk::makeLabel(trailingText, 12.5f, vk::kInk, true);
            card->addView(lbl);
            valueOut = lbl;
        }
        if (withChevron) {
            card->addView(chevron());
        }
        card->registerClickAction([onClick](a::View*) {
            onClick();
            return true;
        });
        list->addView(card);
    };

    a::Label* noVal = nullptr;
    makeRow("gamepad", vk::kGold, "Account type", "Epic Games account or local account", cfgMode_, "", true,
            [this]() { setPlayMode(isEpicMode(config_) ? "local" : "epic"); });
    makeRow("globe", vk::kAccent, "Epic Games account", "Sign in for the official servers", cfgEpic_, "", true,
            [this]() { showPage(PAGE_EPIC); });
    makeRow("download", vk::kAccent, "Fortnite version", "Switchable FortPatcher-NX patches", cfgVersion_, "", true,
            [this]() { showPage(PAGE_VERSIONS); });
    makeRow("shield", vk::kTeal, "Internal files", "Fortnite patches, SSL, NIFM, hosts and proxy", noVal,
            nullptr, true, [this]() { showPage(PAGE_PATCHES); });
    makeRow("folder", vk::kAmber, "Install folder", "sdmc:/switch/Alkuone/config.ini", noVal,
            "Patches & proxy", true, [this]() { showPage(PAGE_PATCHES); });
    makeRow("server", vk::kAccent, "Server address", "IPv4 address of the local Reboot backend", cfgIp_, "", true,
            [this]() { editServerIp(); });
    makeRow("user", vk::kAccent, "Local profile", "Avatar, account name and lobby background", cfgUser_, "", true,
            [this]() { showPage(PAGE_PROFILE); });
    makeRow("lock", vk::kIris, "Password", "Hashed in the profile · plain value asked at launch", cfgPass_, "",
            true, [this]() { editPassword(false); });
    makeRow("wave", vk::kViolet, "Reduced motion", "Cuts page, keyart, lift, pulse and spinner animations",
            cfgMotion_, "Off", false, [this]() { toggleReduceMotion(); });
    makeRow("bell", vk::kIris, "Navigation sounds", "Discreet tones on focus, select and back", cfgSound_, "On",
            false, [this]() { toggleSound(); });
    makeRow("chip", vk::kTeal, "Local API", "Expose console state and launch to the local network", cfgApi_, "Off",
            false, [this]() { toggleLocalApi(); });
    makeRow("globe", vk::kTeal, "API address", "GET /api/status · POST /api/launch", cfgApiAddr_, "", true,
            [this]() { showLocalApiInfo(); });
    makeRow("palette", vk::kIris, "Theme", "Graphite dark or Daylight light, applied everywhere", cfgTheme_, "Dark",
            false, [this]() { cycleTheme(); });
    makeRow("list", vk::kAccent, "Text size", "Normal, Large or Very large for reading on a TV", cfgText_, "Normal",
            false, [this]() { cycleTextSize(); });
    makeRow("save", vk::kAmber, "Backup and restore", "Save or restore config, profiles and caches on the SD card",
            noVal, "Open", true, [this]() {
                showPage(PAGE_BACKUP);
                focusLanding(PAGE_BACKUP);
            });
    makeRow("bolt", vk::kTeal, "Fastest backend", "Check every slot at startup and select the fastest", cfgFastest_,
            "On", false, [this]() { toggleAutoSelectFastest(); });
    makeRow("download", vk::kTeal, "OTA update", "GitHub repository and automatic check", cfgRepo_, "", true,
            [this]() { showPage(PAGE_OTA); });
    return page;
}

// ---------------------------------------------------------------------------
// Sub-views: Patchs / OTA / Profil
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildPatchesPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    auto* intro = vk::makeLabel("Atmosphere patches and proxy to connect Fortnite to the local Reboot backend.", 13.0f,
                                vk::kInkSoft, true);
    intro->setMarginBottom(4.0f);
    page->addView(intro);

    struct RowDef {
        const char* icon;
        NVGcolor accent;
        const char* title;
        const char* detail;
    };
    const RowDef rows[5] = {
        { "download", vk::kAccent, "Fortnite patches (NSO)", "Official FortPatcher-NX IPS files per version" },
        { "shield", vk::kAccent, "SSL CA bypass", "ssl sysmodule · accepts the port 443 proxy certificate" },
        { "bolt", vk::kAmber, "NIFM patch", "Disables the console connection test" },
        { "globe", vk::kIris, "Hosts redirect", "Redirects *.epicgames.com to the server" },
        { "code", vk::kTeal, "Command line", "UECommandLine.txt · local Reboot account" },
    };
    for (int i = 0; i < 5; ++i) {
        auto* row = new vk::Panel(8.0f, false);
        row->setMinHeight(58.0f);
        row->setPadding(8.0f, 18.0f, 8.0f, 16.0f);
        row->setGap(14.0f);
        row->setMarginTop(6.0f);
        row->addView(vk::makeIconTile(rows[i].icon, rows[i].accent, 34.0f));
        auto* texts = new a::Box(a::Axis::COLUMN);
        texts->setGrow(1.0f);
        texts->setGap(1.0f);
        texts->addView(vk::makeTitle(rows[i].title, 15.0f, vk::kInk));
        a::Label* detail = vk::makeLabel(rows[i].detail, 12.0f, vk::kInkSoft, true);
        texts->addView(detail);
        if (i == 0) {
            patchFortniteDetail_ = detail;
        } else if (i == 3) {
            hostsDetail_ = detail;
        } else if (i == 4) {
            cmdDetail_ = detail;
        }
        row->addView(texts);
        patchPill_[i] = new vk::StatusPill("Missing", vk::kAmber);
        row->addView(patchPill_[i]);
        page->addView(row);
    }

    page->addView(growSpacer());
    installInfo_ = vk::makeLabel("", 12.5f, vk::kInkMuted, true);
    installInfo_->setMarginBottom(6.0f);
    page->addView(installInfo_);

    installBtn_ = new vk::AuroraButton("INSTALL PATCHES & PROXY", true, "shield", 54.0f);
    installBtn_->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    page->addView(installBtn_);

    auto* note = vk::makeLabel("Restart the console after installing. Run pc/reboot-lan-proxy.py on the PC.",
                               11.5f, vk::kInkMuted, true);
    note->setMarginTop(8.0f);
    page->addView(note);
    return page;
}

a::Box* AlkuoneActivity::buildOtaPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* card = new vk::Panel(12.0f, false);
    card->setPadding(18.0f, 22.0f, 18.0f, 20.0f);
    card->setGap(16.0f);
    card->addView(vk::makeIconTile("upload", vk::kAccent, 46.0f));
    auto* texts = new a::Box(a::Axis::COLUMN);
    texts->setGrow(1.0f);
    texts->setGap(3.0f);
    otaCurrent_ = vk::makeTitle(std::string("Alkuone ") + kAppVersion, 24.0f, vk::kInk);
    otaLatest_  = vk::makeLabel("Latest version: not checked", 13.0f, vk::kInkSoft, true);
    texts->addView(otaCurrent_);
    texts->addView(otaLatest_);
    card->addView(texts);
    otaStatusPill_ = new vk::StatusPill("Not checked", vk::kInkMuted);
    card->addView(otaStatusPill_);
    page->addView(card);

    otaRepoLine_ = vk::makeLabel("", 12.0f, vk::kInkMuted, true);
    otaRepoLine_->setMarginTop(8.0f);
    otaRepoLine_->setMarginLeft(4.0f);
    page->addView(otaRepoLine_);

    auto* repoRow = new vk::Panel(8.0f, true);
    repoRow->setMinHeight(60.0f);
    repoRow->setPadding(9.0f, 16.0f, 9.0f, 14.0f);
    repoRow->setGap(12.0f);
    repoRow->setMarginTop(8.0f);
    repoRow->addView(vk::makeIconTile("upload", vk::kIris, 34.0f));
    auto* rt = new a::Box(a::Axis::COLUMN);
    rt->setGrow(1.0f);
    rt->addView(vk::makeTitle("GitHub OTA repository", 15.0f, vk::kInk));
    rt->addView(vk::makeLabel("Format owner/repo", 11.5f, vk::kInkMuted, true));
    repoRow->addView(rt);
    repoRow->addView(chevron());
    repoRow->registerClickAction([this](a::View*) {
        editOtaRepo();
        return true;
    });
    page->addView(repoRow);

    // Release notes of the latest release read from GitHub (shown in clear text).
    otaNotesCard_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    otaNotesCard_->setAlignItems(a::AlignItems::STRETCH);
    otaNotesCard_->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    otaNotesCard_->setGap(8.0f);
    otaNotesCard_->setMarginTop(12.0f);
    otaNotesTitle_ = vk::makeKicker("RELEASE NOTES", vk::kIris);
    otaNotesCard_->addView(otaNotesTitle_);
    auto* notesScroll = new a::ScrollingFrame();
    notesScroll->setHeight(150.0f);
    otaNotesLabel_ = vk::makeLabel("", 13.0f, vk::kInkSoft);
    otaNotesLabel_->setLineHeight(1.35f);
    notesScroll->setContentView(otaNotesLabel_);
    otaNotesCard_->addView(notesScroll);
    otaNotesCard_->setVisibility(a::Visibility::GONE);
    page->addView(otaNotesCard_);

    otaProgressCard_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    otaProgressCard_->setAlignItems(a::AlignItems::STRETCH);
    otaProgressCard_->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    otaProgressCard_->setGap(10.0f);
    otaProgressCard_->setMarginTop(12.0f);
    otaProgressLabel_ = vk::makeLabel("Downloading...", 13.0f, vk::kInkSoft, true);
    otaProgressCard_->addView(otaProgressLabel_);
    otaBar_ = new ck::Bar();
    otaBar_->setHeight(8.0f);
    otaProgressCard_->addView(otaBar_);
    otaProgressCard_->setVisibility(a::Visibility::GONE);
    page->addView(otaProgressCard_);

    page->addView(growSpacer());

    otaInstallBtn_ = new vk::AuroraButton("UPDATE", true, "download", 54.0f);
    otaInstallBtn_->registerClickAction([this](a::View*) {
        startOtaInstall();
        return true;
    });
    otaInstallBtn_->setVisibility(a::Visibility::GONE);
    page->addView(otaInstallBtn_);

    otaRestartBtn_ = new vk::AuroraButton("RESTART ALKUONE", true, "refresh", 54.0f);
    otaRestartBtn_->registerClickAction([this](a::View*) {
        restartApp();
        return true;
    });
    otaRestartBtn_->setVisibility(a::Visibility::GONE);
    otaRestartBtn_->setMarginTop(10.0f);
    page->addView(otaRestartBtn_);

    otaCheckBtn_ = new vk::AuroraButton("Check for updates", false, "refresh", 46.0f);
    otaCheckBtn_->registerClickAction([this](a::View*) {
        startOtaCheck(true);
        return true;
    });
    otaCheckBtn_->setMarginTop(10.0f);
    page->addView(otaCheckBtn_);
    return page;
}

// ---------------------------------------------------------------------------
// Backend setup (local account): 3 steps, exact address, live test, 1-press fill
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildBackendSetupPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* body = new a::Box(a::Axis::COLUMN);
    body->setGap(10.0f);
    body->addView(vk::makeLabel("Three steps to start the backend and connect the Switch.", 13.0f, vk::kInkSoft));

    auto makeStep = [](const char* num, const char* icon, NVGcolor accent, const char* title) {
        auto* card = new vk::Panel(10.0f, false, a::Axis::COLUMN);
        card->setAlignItems(a::AlignItems::STRETCH);
        card->setPadding(12.0f, 18.0f, 12.0f, 18.0f);
        card->setGap(6.0f);
        auto* row = new a::Box(a::Axis::ROW);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setGap(12.0f);
        row->addView(vk::makeIconTile(icon, accent, 34.0f));
        row->addView(vk::makeTitle(std::string(num) + " · " + title, 17.0f, vk::kInk));
        card->addView(row);
        return card;
    };

    // Step 1: start the backend on the PC.
    auto* step1 = makeStep("1", "server", vk::kAccent, "Start the backend on your PC");
    step1->addView(vk::makeLabel("Run your backend server and its reboot proxy, then accept the firewall prompt.",
                                 13.0f, vk::kInkSoft));
    body->addView(step1);

    // Step 2: same Wi-Fi and the exact address to type on the Switch.
    auto* step2 = makeStep("2", "globe", vk::kTeal, "Connect the Switch to the same Wi-Fi");
    step2->addView(vk::makeLabel("Use this address on the Switch:", 12.5f, vk::kInkMuted, true));
    setupAddressLabel_ = vk::makeTitle("...", 24.0f, vk::kGold);
    step2->addView(setupAddressLabel_);
    setupSwitchIpLabel_ = vk::makeLabel("", 12.5f, vk::kInkMuted, true);
    step2->addView(setupSwitchIpLabel_);
    body->addView(step2);

    // Step 3: live test, then fill the slot in one press.
    auto* step3 = makeStep("3", "check", vk::kGold, "Test, then use this backend");
    auto* statusRow = new a::Box(a::Axis::ROW);
    statusRow->setAlignItems(a::AlignItems::CENTER);
    statusRow->setGap(10.0f);
    setupStatusPill_ = new vk::StatusPill("Not tested", vk::kInkMuted);
    statusRow->addView(setupStatusPill_);
    setupStatusLabel_ = vk::makeLabel("", 12.5f, vk::kInkSoft);
    setupStatusLabel_->setGrow(1.0f);
    statusRow->addView(setupStatusLabel_);
    step3->addView(statusRow);
    auto* btnRow = new a::Box(a::Axis::ROW);
    btnRow->setGap(10.0f);
    btnRow->setMarginTop(4.0f);
    setupTestBtn_ = new vk::AuroraButton("Test connection", false, "bolt", 46.0f);
    setupTestBtn_->setGrow(1.0f);
    setupTestBtn_->registerClickAction([this](a::View*) {
        startBackendSetupTest();
        return true;
    });
    btnRow->addView(setupTestBtn_);
    setupUseBtn_ = new vk::AuroraButton("Use this backend", true, "check", 46.0f);
    setupUseBtn_->setGrow(1.0f);
    setupUseBtn_->registerClickAction([this](a::View*) {
        useDetectedBackend();
        return true;
    });
    btnRow->addView(setupUseBtn_);
    step3->addView(btnRow);
    body->addView(step3);

    scroll->setContentView(body);
    page->addView(scroll);
    return page;
}

// ---------------------------------------------------------------------------
// What's new: short notes of the installed version
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildWhatsNewPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* body = new a::Box(a::Axis::COLUMN);
    body->setGap(8.0f);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    head->setGap(14.0f);
    head->addView(vk::makeIconTile("sparkle", vk::kViolet, 40.0f));
    auto* titles = new a::Box(a::Axis::COLUMN);
    titles->setGrow(1.0f);
    titles->setGap(2.0f);
    titles->addView(vk::makeTitle(std::string("Alkuone ") + kAppVersion, 22.0f, vk::kInk));
    titles->addView(vk::makeLabel("What changed in the installed version", 12.5f, vk::kInkSoft, true));
    head->addView(titles);
    head->addView(new vk::StatusPill("Installed", vk::kTeal));
    body->addView(head);

    for (const auto& note : whatsnew::currentNotes()) {
        auto* row = new vk::Panel(8.0f, false, a::Axis::ROW);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setPadding(10.0f, 14.0f, 10.0f, 14.0f);
        row->setGap(12.0f);
        row->addView(vk::makeIconTile("check", vk::kTeal, 28.0f));
        auto* label = vk::makeLabel(note, 13.5f, vk::kInkSoft);
        label->setGrow(1.0f);
        label->setLineHeight(1.35f);
        row->addView(label);
        body->addView(row);
    }
    scroll->setContentView(body);
    page->addView(scroll);

    auto* foot = new a::Box(a::Axis::ROW);
    foot->setMarginTop(10.0f);
    auto* backBtn = new vk::AuroraButton("Back", false, "chevron-left", 44.0f);
    backBtn->setWidth(150.0f);
    backBtn->registerClickAction([this](a::View*) {
        const int back = whatsNewReturnPage_ == PAGE_WHATS_NEW ? PAGE_INFO : whatsNewReturnPage_;
        showPage(back);
        focusLanding(back);
        return true;
    });
    foot->addView(backBtn);
    page->addView(foot);
    return page;
}

// ---------------------------------------------------------------------------
// Diagnostics: system, frame time, last network error and log export
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildDiagnosticsPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* body = new a::Box(a::Axis::COLUMN);
    body->setGap(10.0f);

    auto makeCard = [](const char* kicker, NVGcolor accent) {
        auto* card = new vk::Panel(10.0f, false, a::Axis::COLUMN);
        card->setAlignItems(a::AlignItems::STRETCH);
        card->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
        card->setGap(10.0f);
        card->addView(vk::makeKicker(kicker, accent));
        return card;
    };
    auto addInfo = [](a::Box* card, const char* icon, NVGcolor accent, const char* title) {
        auto* row = new a::Box(a::Axis::ROW);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setGap(12.0f);
        row->addView(vk::makeIconTile(icon, accent, 32.0f));
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(1.0f);
        col->addView(vk::makeLabel(title, 11.5f, vk::kInkMuted, true));
        auto* value = vk::makeLabel("...", 15.0f, vk::kInk);
        value->setLineHeight(1.25f);
        col->addView(value);
        row->addView(col);
        card->addView(row);
        return value;
    };

    auto* system = makeCard("SYSTEM", vk::kViolet);
    diagVersion_ = addInfo(system, "info", vk::kViolet, "LAUNCHER VERSION");
    diagFirmware_ = addInfo(system, "chip", vk::kAccent, "FIRMWARE");
    diagStorage_ = addInfo(system, "folder", vk::kAmber, "SD CARD");
    diagNetwork_ = addInfo(system, "globe", vk::kTeal, "NETWORK · IP ADDRESS AND SIGNAL");
    diagCache_ = addInfo(system, "shelf", vk::kAmber, "CACHE ON SD CARD");
    body->addView(system);

    auto* speedCard = makeCard("SPEED AND MEMORY", vk::kTeal);
    diagStartup_ = addInfo(speedCard, "timer", vk::kTeal, "STARTUP · FIRST FRAME / USABLE UI");
    auto* pagesRow = new a::Box(a::Axis::ROW);
    pagesRow->setAlignItems(a::AlignItems::CENTER);
    pagesRow->setGap(12.0f);
    pagesRow->addView(vk::makeIconTile("activity", vk::kTeal, 32.0f));
    auto* pagesCol = new a::Box(a::Axis::COLUMN);
    pagesCol->setGrow(1.0f);
    pagesCol->setGap(1.0f);
    pagesCol->addView(vk::makeLabel("PAGE OPEN TIME · LAST / MAX (MS)", 11.5f, vk::kInkMuted, true));
    diagPages_ = vk::makeLabel("...", 13.0f, vk::kInkSoft);
    diagPages_->setLineHeight(1.35f);
    pagesCol->addView(diagPages_);
    pagesRow->addView(pagesCol);
    speedCard->addView(pagesRow);
    diagMemory_ = addInfo(speedCard, "chip", vk::kTeal, "MEMORY AT REST · HEAP + KEY ART");
    body->addView(speedCard);

    auto* perfCard = makeCard("PERFORMANCE AND ERRORS", vk::kGold);
    diagFrame_ = addInfo(perfCard, "timer", vk::kGold, "AVERAGE FRAME TIME (LAST 120 RENDERED FRAMES)");
    auto* errRow = new a::Box(a::Axis::ROW);
    errRow->setAlignItems(a::AlignItems::CENTER);
    errRow->setGap(12.0f);
    errRow->addView(vk::makeIconTile("alert", vk::kCoral, 32.0f));
    auto* errCol = new a::Box(a::Axis::COLUMN);
    errCol->setGrow(1.0f);
    errCol->setGap(1.0f);
    errCol->addView(vk::makeLabel("LAST NETWORK ERROR", 11.5f, vk::kInkMuted, true));
    diagNetError_ = vk::makeLabel("None", 14.0f, vk::kInkSoft);
    diagNetError_->setLineHeight(1.25f);
    errCol->addView(diagNetError_);
    errRow->addView(errCol);
    perfCard->addView(errRow);
    body->addView(perfCard);

    scroll->setContentView(body);
    page->addView(scroll);

    diagExportNote_ = vk::makeLabel("Export writes the system lines above and the launcher log to sdmc:/switch/Alkuone/alkuone-export.txt",
                                    11.5f, vk::kInkMuted);
    diagExportNote_->setMarginTop(8.0f);
    page->addView(diagExportNote_);
    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    footer->setMarginTop(8.0f);
    diagExportBtn_ = new vk::AuroraButton("Export log", true, "download", 46.0f);
    diagExportBtn_->setGrow(1.0f);
    diagExportBtn_->registerClickAction([this](a::View*) {
        exportDiagnostics();
        return true;
    });
    footer->addView(diagExportBtn_);
    auto* selfCheckBtn = new vk::AuroraButton("Self check", false, "shield", 46.0f);
    selfCheckBtn->setWidth(176.0f);
    selfCheckBtn->registerClickAction([this](a::View*) {
        openSelfCheck();
        return true;
    });
    footer->addView(selfCheckBtn);
    auto* backBtn = new vk::AuroraButton("Back", false, "chevron-left", 46.0f);
    backBtn->setWidth(160.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_INFO);
        focusLanding(PAGE_INFO);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

// ---------------------------------------------------------------------------
// Key art manager: cache size, background download, resume, clear
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildKeyartPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setPadding(16.0f, 18.0f, 16.0f, 18.0f);
    head->setGap(14.0f);
    head->addView(vk::makeIconTile("palette", vk::kGold, 40.0f));
    auto* titles = new a::Box(a::Axis::COLUMN);
    titles->setGrow(1.0f);
    titles->setGap(2.0f);
    titles->addView(vk::makeKicker("KEY ART CACHE", vk::kGold));
    keyartSummary_ = vk::makeTitle("...", 22.0f, vk::kInk);
    titles->addView(keyartSummary_);
    keyartDetail_ = vk::makeLabel("...", 12.0f, vk::kInkSoft, true);
    titles->addView(keyartDetail_);
    head->addView(titles);
    keyartStatePill_ = new vk::StatusPill("Ready", vk::kInkMuted);
    head->addView(keyartStatePill_);
    page->addView(head);

    keyartProgressCard_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    keyartProgressCard_->setAlignItems(a::AlignItems::STRETCH);
    keyartProgressCard_->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    keyartProgressCard_->setGap(8.0f);
    keyartProgressCard_->setMarginTop(12.0f);
    keyartProgressCard_->addView(vk::makeKicker("DOWNLOAD", vk::kIce));
    keyartProgressLabel_ = vk::makeLabel("", 13.0f, vk::kInkSoft, true);
    keyartProgressCard_->addView(keyartProgressLabel_);
    keyartBar_ = new ck::Bar();
    keyartBar_->setHeight(8.0f);
    keyartProgressCard_->addView(keyartBar_);
    keyartProgressCard_->setVisibility(a::Visibility::GONE);
    page->addView(keyartProgressCard_);

    auto* note = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    note->setAlignItems(a::AlignItems::STRETCH);
    note->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    note->setGap(6.0f);
    note->setMarginTop(12.0f);
    note->addView(vk::makeKicker("HOW IT WORKS", vk::kTeal));
    auto addNote = [&](const char* text) {
        auto* label = vk::makeLabel(text, 13.0f, vk::kInkSoft);
        label->setLineHeight(1.35f);
        note->addView(label);
    };
    addNote("Each season uses two files: a small backdrop for lists and a 1600x900 hero for the Play page. They are downloaded in the background into sdmc:/switch/Alkuone/data/images.");
    addNote("Files already in the cache and valid are skipped, so nothing is downloaded twice. A pass cut by a Wi-Fi drop pauses and resumes by itself when the connection is back, starting with the missing files.");
    addNote("Clear cache frees the SD card space. Images already decoded stay in memory until Alkuone restarts.");
    page->addView(note);

    page->addView(growSpacer());
    auto* actions = new a::Box(a::Axis::ROW);
    actions->setGap(10.0f);
    actions->setMarginTop(10.0f);
    keyartDownloadBtn_ = new vk::AuroraButton("Download missing", true, "download", 46.0f);
    keyartDownloadBtn_->setGrow(1.0f);
    keyartDownloadBtn_->registerClickAction([this](a::View*) {
        startArtworkDownload(true);
        return true;
    });
    actions->addView(keyartDownloadBtn_);
    keyartClearBtn_ = new vk::AuroraButton("Clear cache", false, "trash", 46.0f);
    keyartClearBtn_->setGrow(1.0f);
    keyartClearBtn_->registerClickAction([this](a::View*) {
        clearKeyartCache();
        return true;
    });
    actions->addView(keyartClearBtn_);
    auto* backBtn = new vk::AuroraButton("Back", false, "chevron-left", 46.0f);
    backBtn->setWidth(150.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PROFILE);
        focusLanding(PAGE_PROFILE);
        return true;
    });
    actions->addView(backBtn);
    page->addView(actions);
    return page;
}

// ---------------------------------------------------------------------------
// Self check: OK / FAIL for every subsystem, with the action to fix a FAIL
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildSelfCheckPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    head->setGap(14.0f);
    head->addView(vk::makeIconTile("shield", vk::kTeal, 40.0f));
    auto* titles = new a::Box(a::Axis::COLUMN);
    titles->setGrow(1.0f);
    titles->setGap(2.0f);
    titles->addView(vk::makeKicker("SELF CHECK", vk::kTeal));
    titles->addView(vk::makeTitle("Launcher self check", 20.0f, vk::kInk));
    titles->addView(vk::makeLabel("SD card write, key art, every backend route, console clock, config file, GitHub update source and free space. Each FAIL says what to do; press A on a FAIL to open Repair.", 12.0f, vk::kInkSoft));
    head->addView(titles);
    selfCheckSummary_ = vk::makeLabel("Not run yet", 12.5f, vk::kInkMuted, true);
    head->addView(selfCheckSummary_);
    page->addView(head);

    auto* scroll = new a::ScrollingFrame();
    scroll->setMarginTop(10.0f);
    scroll->setGrow(1.0f);
    selfCheckList_ = new a::Box(a::Axis::COLUMN);
    selfCheckList_->setGap(6.0f);
    selfCheckList_->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    selfCheckList_->addView(vk::makeLabel("Press Run self check to start.", 12.5f, vk::kInkMuted, true));
    scroll->setContentView(selfCheckList_);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    footer->setMarginTop(10.0f);
    selfCheckRunBtn_ = new vk::AuroraButton("Run self check", true, "play", 48.0f);
    selfCheckRunBtn_->setGrow(1.0f);
    selfCheckRunBtn_->registerClickAction([this](a::View*) {
        runSelfCheck();
        return true;
    });
    footer->addView(selfCheckRunBtn_);
    auto* repairBtn = new vk::AuroraButton("Repair", false, "tools", 48.0f);
    repairBtn->setWidth(176.0f);
    repairBtn->registerClickAction([this](a::View*) {
        openRepair();
        return true;
    });
    footer->addView(repairBtn);
    auto* backBtn = new vk::AuroraButton("Back", false, "chevron-left", 48.0f);
    backBtn->setWidth(150.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_DIAGNOSTICS);
        focusLanding(PAGE_DIAGNOSTICS);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

// ---------------------------------------------------------------------------
// Repair: one-button repair and individual actions, every deletion confirmed
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildRepairPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* body = new a::Box(a::Axis::COLUMN);
    body->setGap(10.0f);

    auto* hero = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    hero->setAlignItems(a::AlignItems::STRETCH);
    hero->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    hero->setGap(8.0f);
    hero->setAccentStrip(vk::kCoral, true);
    auto* heroRow = new a::Box(a::Axis::ROW);
    heroRow->setAlignItems(a::AlignItems::CENTER);
    heroRow->setGap(12.0f);
    heroRow->addView(vk::makeIconTile("tools", vk::kCoral, 38.0f));
    auto* heroCol = new a::Box(a::Axis::COLUMN);
    heroCol->setGrow(1.0f);
    heroCol->setGap(2.0f);
    heroCol->addView(vk::makeKicker("ONE-BUTTON REPAIR", vk::kCoral));
    heroCol->addView(vk::makeTitle("Repair everything", 20.0f, vk::kInk));
    heroRow->addView(heroCol);
    hero->addView(heroRow);
    auto* heroText = vk::makeLabel("Resets config.ini to defaults, clears the SD caches and downloads the missing key art again. Installed patches, the Epic sign-in and Fortnite files are not touched. You confirm before anything is deleted; the first-run setup runs again after a configuration reset.", 12.5f, vk::kInkSoft);
    heroText->setLineHeight(1.35f);
    hero->addView(heroText);
    repairAllBtn_ = new vk::AuroraButton("REPAIR EVERYTHING", true, "tools", 52.0f);
    repairAllBtn_->setMarginTop(2.0f);
    repairAllBtn_->registerClickAction([this](a::View*) {
        repairAll();
        return true;
    });
    hero->addView(repairAllBtn_);
    body->addView(hero);

    auto* listCard = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    listCard->setAlignItems(a::AlignItems::STRETCH);
    listCard->setPadding(12.0f, 18.0f, 12.0f, 18.0f);
    listCard->setGap(8.0f);
    listCard->addView(vk::makeKicker("INDIVIDUAL ACTIONS", vk::kAmber));
    auto addAction = [&](const char* icon, NVGcolor accent, const char* title, const char* sub, const char* btnLabel,
                         const std::function<void()>& onPress) {
        auto* row = new vk::Panel(8.0f, true);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setPadding(10.0f, 12.0f, 10.0f, 14.0f);
        row->setGap(12.0f);
        row->setMinHeight(64.0f);
        row->addView(vk::makeIconTile(icon, accent, 34.0f));
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(1.0f);
        col->addView(vk::makeTitle(title, 15.0f, vk::kInk));
        auto* subLabel = vk::makeLabel(sub, 11.5f, vk::kInkMuted);
        subLabel->setLineHeight(1.3f);
        col->addView(subLabel);
        row->addView(col);
        auto* btn = new vk::AuroraButton(btnLabel, false, icon, 40.0f);
        btn->setWidth(176.0f);
        btn->registerClickAction([onPress](a::View*) {
            onPress();
            return true;
        });
        row->addView(btn);
        listCard->addView(row);
    };
    addAction("restore", vk::kAmber, "Reset the configuration",
              "Restore config.ini defaults: backend slots, account, IP address, OTA repository and settings.", "Reset config",
              [this]() { resetConfiguration(); });
    addAction("download", vk::kTeal, "Re-download the missing key art",
              "Download the key art files that are missing or broken. Valid files already on the SD card are kept.", "Download",
              [this]() { startArtworkDownload(true); });
    addAction("trash", vk::kCoral, "Clear the caches",
              "Remove the offline shop and game server cache and every downloaded key art file.", "Clear caches",
              [this]() { clearAllCaches(); });
    body->addView(listCard);

    repairStatus_ = vk::makeLabel(repairNote_, 12.0f, vk::kInkMuted, true);
    body->addView(repairStatus_);

    scroll->setContentView(body);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    footer->setMarginTop(10.0f);
    auto* backBtn = new vk::AuroraButton("Back to Self check", false, "chevron-left", 46.0f);
    backBtn->setWidth(246.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_SELFCHECK);
        focusLanding(PAGE_SELFCHECK);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

// ---------------------------------------------------------------------------
// First-run backend wizard: choose or type the backend, test it, finish
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildWizard() {
    auto* outer = new a::Box(a::Axis::COLUMN);
    outer->setGrow(1.0f);
    outer->setWidthPercentage(100.0f);
    outer->setHeightPercentage(100.0f);
    outer->setAlignItems(a::AlignItems::CENTER);
    outer->setJustifyContent(a::JustifyContent::CENTER);
    outer->setPadding(30.0f, 30.0f, 30.0f, 30.0f);

    auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    card->setWidth(740.0f);
    card->setPadding(20.0f, 28.0f, 18.0f, 28.0f);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setGap(11.0f);

    auto* head = new a::Box(a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setGap(14.0f);
    head->addView(vk::makeIconTile("server", vk::kAccent, 42.0f));
    auto* titles = new a::Box(a::Axis::COLUMN);
    titles->setGrow(1.0f);
    titles->setGap(2.0f);
    titles->addView(vk::makeKicker("FIRST RUN · BACKEND SETUP", vk::kGold));
    titles->addView(vk::makeTitle("Connect your backend", 22.0f, vk::kInk));
    titles->addView(vk::makeLabel("Three short steps. You can change the backend later in the Backend page.", 12.0f, vk::kInkSoft, true));
    head->addView(titles);
    card->addView(head);
    card->addView(makeRule(0.8f));
    wizardStepLabel_ = vk::makeKicker("STEP 1 OF 3 · CHOOSE THE BACKEND", vk::kAccent);
    card->addView(wizardStepLabel_);

    // Step 1: choose a detected backend or type its address.
    auto* s1 = new a::Box(a::Axis::COLUMN);
    s1->setGap(8.0f);
    auto* s1Text = vk::makeLabel("Pick a backend found on your local network, or type its address (PC IP and port).", 13.0f, vk::kInkSoft);
    s1->addView(s1Text);
    wizardFoundHint_ = vk::makeLabel("Not searched yet.", 11.5f, vk::kInkMuted);
    s1->addView(wizardFoundHint_);
    wizardFoundBox_ = new a::Box(a::Axis::COLUMN);
    wizardFoundBox_->setGap(6.0f);
    s1->addView(wizardFoundBox_);
    auto* s1Btns = new a::Box(a::Axis::ROW);
    s1Btns->setGap(8.0f);
    auto* searchBtn = new vk::AuroraButton("Search the network", false, "search", 42.0f);
    searchBtn->setGrow(1.0f);
    searchBtn->registerClickAction([this](a::View*) {
        if (!netConnected()) {
            cu::error("No connection", "Connect the Switch to the same Wi-Fi as the PC, then press Search again.");
            refreshWizard();
            return true;
        }
        wizardFoundSig_ = "\x01";
        startScanBackends();
        refreshWizard();
        return true;
    });
    s1Btns->addView(searchBtn);
    auto* typeBtn = new vk::AuroraButton("Type the address", false, "pencil", 42.0f);
    typeBtn->setGrow(1.0f);
    typeBtn->registerClickAction([this](a::View*) {
        auto alive = root_->aliveToken();
        const std::string initial = wizardHost_.empty() ? std::string("192.168.1.50:3551")
                                                        : (wizardHost_ + ":" + std::to_string(wizardPort_));
        cu::prompt_text("Backend address (IP or IP:port)", initial, 40, [this, alive](std::string value) {
            if (alive.expired()) {
                return;
            }
            std::string host;
            int port = 0;
            if (!parseBackendAddress(value, host, port)) {
                cu::error("Invalid address", "Enter the PC address, for example 192.168.1.50 or 192.168.1.50:3551.");
                return;
            }
            wizardHost_ = host;
            wizardPort_ = port > 0 ? port : 3551;
            wizardTested_ = false;
            wizardTestOk_ = false;
            wizardTestMsg_.clear();
            wizardStatusText_.clear();
            refreshWizard();
        });
        return true;
    });
    s1Btns->addView(typeBtn);
    s1->addView(s1Btns);
    wizardNextBtn_ = new vk::AuroraButton("Next: test the connection", true, "chevron-right", 46.0f);
    wizardNextBtn_->registerClickAction([this](a::View*) {
        if (wizardHost_.empty()) {
            cu::notify("Choose or type a backend first", cu::Toast::Info);
            return true;
        }
        wizardStep_ = 1;
        refreshWizard();
        if (wizardTestBtn_ != nullptr) {
            a::Application::giveFocus(wizardTestBtn_);
        }
        return true;
    });
    s1->addView(wizardNextBtn_);
    wizardStepBox_[0] = s1;
    card->addView(s1);

    // Step 2: test the connection.
    auto* s2 = new a::Box(a::Axis::COLUMN);
    s2->setGap(8.0f);
    wizardAddressLabel_ = vk::makeTitle("No backend chosen yet.", 16.0f, vk::kInk);
    s2->addView(wizardAddressLabel_);
    auto* stRow = new a::Box(a::Axis::ROW);
    stRow->setAlignItems(a::AlignItems::CENTER);
    stRow->setGap(10.0f);
    wizardTestPill_ = new vk::StatusPill("Not tested", vk::kInkMuted);
    stRow->addView(wizardTestPill_);
    wizardTestLabel_ = vk::makeLabel("Press Test connection to check the backend.", 12.5f, vk::kInkSoft);
    wizardTestLabel_->setGrow(1.0f);
    stRow->addView(wizardTestLabel_);
    s2->addView(stRow);
    wizardTestBtn_ = new vk::AuroraButton("Test connection", true, "bolt", 46.0f);
    wizardTestBtn_->registerClickAction([this](a::View*) {
        startWizardTest();
        return true;
    });
    s2->addView(wizardTestBtn_);
    auto* s2Btns = new a::Box(a::Axis::ROW);
    s2Btns->setGap(8.0f);
    auto* back1 = new vk::AuroraButton("Back", false, "chevron-left", 44.0f);
    back1->setWidth(150.0f);
    back1->registerClickAction([this](a::View*) {
        wizardStep_ = 0;
        refreshWizard();
        return true;
    });
    s2Btns->addView(back1);
    auto* next2 = new vk::AuroraButton("Next: finish", false, "chevron-right", 44.0f);
    next2->setGrow(1.0f);
    next2->registerClickAction([this](a::View*) {
        wizardStep_ = 2;
        refreshWizard();
        return true;
    });
    s2Btns->addView(next2);
    s2->addView(s2Btns);
    wizardStepBox_[1] = s2;
    card->addView(s2);

    // Step 3: finish or skip.
    auto* s3 = new a::Box(a::Axis::COLUMN);
    s3->setGap(8.0f);
    wizardSummary_ = vk::makeLabel("...", 13.5f, vk::kInkSoft);
    wizardSummary_->setLineHeight(1.35f);
    s3->addView(wizardSummary_);
    auto* finishBtn = new vk::AuroraButton("Use this backend and finish", true, "check", 48.0f);
    finishBtn->registerClickAction([this](a::View*) {
        finishWizard(true);
        return true;
    });
    s3->addView(finishBtn);
    auto* skipRow = new a::Box(a::Axis::ROW);
    skipRow->setGap(8.0f);
    auto* back2 = new vk::AuroraButton("Back", false, "chevron-left", 42.0f);
    back2->setWidth(140.0f);
    back2->registerClickAction([this](a::View*) {
        wizardStep_ = 1;
        refreshWizard();
        return true;
    });
    skipRow->addView(back2);
    auto* skipBtn = new vk::AuroraButton("Skip for now", false, "chevron-right", 42.0f);
    skipBtn->setGrow(1.0f);
    skipBtn->registerClickAction([this](a::View*) {
        finishWizard(false);
        return true;
    });
    skipRow->addView(skipBtn);
    s3->addView(skipRow);
    wizardStepBox_[2] = s3;
    card->addView(s3);

    outer->addView(card);
    for (int i = 0; i < 3; ++i) {
        wizardStepBox_[i]->setVisibility(i == 0 ? a::Visibility::VISIBLE : a::Visibility::GONE);
    }
    outer->setVisibility(a::Visibility::GONE);
    return outer;
}

a::Box* AlkuoneActivity::buildProfilePage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setPadding(16.0f, 20.0f, 16.0f, 20.0f);
    head->setGap(16.0f);

    profileAvatarImg_ = new vk::RoundedImage();
    profileAvatarImg_->setWidth(72.0f);
    profileAvatarImg_->setHeight(72.0f);
    profileAvatarImg_->setCornerRadius(36.0f);
    profileAvatarImg_->setRing(vk::kAccent, vk::kAccent, 2.4f);
    profileAvatarImg_->setScalingType(a::ImageScalingType::FILL);
    profileAvatarImg_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    head->addView(profileAvatarImg_);

    auto* ht = new a::Box(a::Axis::COLUMN);
    ht->setGrow(1.0f);
    ht->setGap(3.0f);
    profileName_ = vk::makeTitle(effectiveUsername(config_), 22.0f, vk::kInk);
    profileMail_ = vk::makeLabel("player@projectreboot.dev", 13.0f, vk::kInkSoft, true);
    profilePassState_ = vk::makeLabel("Password: default (no password)", 11.5f, vk::kInkMuted, true);
    ht->addView(profileName_);
    ht->addView(profileMail_);
    ht->addView(profilePassState_);
    head->addView(ht);

    auto* editUserBtn = new vk::AuroraButton("Name", false, "user", 40.0f);
    editUserBtn->setWidth(112.0f);
    editUserBtn->registerClickAction([this](a::View*) {
        editUsername(false);
        return true;
    });
    head->addView(editUserBtn);

    auto* editPassBtn = new vk::AuroraButton("Password", false, "lock", 40.0f);
    editPassBtn->setWidth(174.0f);
    editPassBtn->registerClickAction([this](a::View*) {
        editPassword(false);
        return true;
    });
    head->addView(editPassBtn);
    page->addView(head);

    auto* avLabel = new a::Box(a::Axis::ROW);
    avLabel->setAlignItems(a::AlignItems::CENTER);
    avLabel->setMarginTop(14.0f);
    avLabel->setMarginBottom(6.0f);
    avLabel->addView(vk::makeKicker("AVATARS · 23", vk::kAmber));
    page->addView(avLabel);

    auto* avScroll = new a::ScrollingFrame();
    avScroll->setHeight(196.0f);
    auto* avGrid = new a::Box(a::Axis::COLUMN);
    avGrid->setGap(8.0f);

    static const int kAvatarCount = 23;
    const int perRow = 8;
    for (int base = 1; base <= kAvatarCount; base += perRow) {
        auto* row = new a::Box(a::Axis::ROW);
        row->setGap(8.0f);
        for (int i = base; i < base + perRow && i <= kAvatarCount; ++i) {
            char name[16];
            std::snprintf(name, sizeof(name), "og%02d.png", i);
            std::string file(name);
            auto* tile = new vk::Panel(8.0f, true);
            tile->setWidth(76.0f);
            tile->setHeight(76.0f);
            tile->setPadding(4.0f, 4.0f, 4.0f, 4.0f);
            tile->setJustifyContent(a::JustifyContent::CENTER);
            auto* img = new vk::RoundedImage();
            img->setWidth(66.0f);
            img->setHeight(66.0f);
            img->setCornerRadius(8.0f);
            img->setScalingType(a::ImageScalingType::FILL);
            img->setImageFromRes("img/avatars/" + file);
            tile->addView(img);
            tile->registerClickAction([this, file](a::View*) {
                selectAvatar(file);
                return true;
            });
            row->addView(tile);
        }
        avGrid->addView(row);
    }
    avScroll->setContentView(avGrid);
    page->addView(avScroll);

    auto* lobbyHead = new a::Box(a::Axis::ROW);
    lobbyHead->setAlignItems(a::AlignItems::CENTER);
    lobbyHead->setMarginTop(12.0f);
    lobbyHead->setMarginBottom(6.0f);
    lobbyHead->addView(vk::makeKicker("LOBBY BACKGROUND", vk::kAmber));
    lobbyHead->addView(growSpacer());
    profileLobbyVal_ = vk::makeLabel(config_.lobby, 12.5f, vk::kAccent, true);
    lobbyHead->addView(profileLobbyVal_);
    page->addView(lobbyHead);

    auto* lobbyRow = new a::Box(a::Axis::ROW);
    lobbyRow->setGap(8.0f);
    static const char* kLobbies[] = {
        "alkuone", "classic", "season2", "season4", "season5", "season6", "winterfest",
    };
    for (const char* id : kLobbies) {
        std::string full  = std::string(id) + ".jpg";
        std::string thumb = std::string("img/lobby/") + id + "-thumb.jpg";
        auto* card = new vk::Panel(8.0f, true);
        card->setWidth(98.0f);
        card->setHeight(64.0f);
        card->setPadding(3.0f, 3.0f, 3.0f, 3.0f);
        card->setJustifyContent(a::JustifyContent::CENTER);
        auto* img = new vk::RoundedImage();
        img->setWidth(92.0f);
        img->setHeight(58.0f);
        img->setCornerRadius(6.0f);
        img->setScalingType(a::ImageScalingType::FILL);
        img->setImageFromRes(thumb);
        card->addView(img);
        card->registerClickAction([this, full](a::View*) {
            selectLobby(full);
            return true;
        });
        lobbyRow->addView(card);
    }
    page->addView(lobbyRow);

    page->addView(growSpacer());
    auto* footerRow = new a::Box(a::Axis::ROW);
    footerRow->setGap(10.0f);
    footerRow->setMarginTop(8.0f);
    auto* profilesBtn = new vk::AuroraButton("Player profiles", false, "users", 44.0f);
    profilesBtn->setGrow(1.0f);
    profilesBtn->registerClickAction([this](a::View*) {
        openProfiles();
        return true;
    });
    footerRow->addView(profilesBtn);
    auto* keyartBtn = new vk::AuroraButton("Key art manager", false, "palette", 44.0f);
    keyartBtn->setGrow(1.0f);
    keyartBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_KEYARTS);
        focusLanding(PAGE_KEYARTS);
        return true;
    });
    footerRow->addView(keyartBtn);
    page->addView(footerRow);
    return page;
}

// ---------------------------------------------------------------------------
// Epic account (official Epic Games servers)
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildEpicPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setPadding(22.0f, 26.0f, 22.0f, 26.0f);
    card->setGap(12.0f);

    auto* top = new a::Box(a::Axis::ROW);
    top->setAlignItems(a::AlignItems::CENTER);
    top->setGap(14.0f);
    top->addView(vk::makeIconTile("globe", vk::kAccent, 46.0f));
    auto* titles = new a::Box(a::Axis::COLUMN);
    titles->setGrow(1.0f);
    titles->setGap(2.0f);
    titles->addView(vk::makeTitle("Epic Games account", 22.0f, vk::kInk));
    titles->addView(vk::makeLabel("Current Fortnite on the official Epic servers", 12.5f, vk::kInkSoft, true));
    top->addView(titles);
    epicStatusPill_ = new vk::StatusPill("Not signed in", vk::kAmber);
    top->addView(epicStatusPill_);
    card->addView(top);

    epicAccount_ = vk::makeTitle("No account signed in", 17.0f, vk::kInk);
    card->addView(epicAccount_);
    epicHint_ = vk::makeLabel("Sign in to Epic from your phone or PC: Alkuone shows a QR code, a link and a code to validate.", 13.0f, vk::kInkSoft);
    epicHint_->setLineHeight(1.35f);
    card->addView(epicHint_);

    auto* codeCard = new a::Box(a::Axis::ROW);
    codeCard->setAlignItems(a::AlignItems::CENTER);
    codeCard->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    codeCard->setGap(16.0f);
    codeCard->setCornerRadius(8.0f);
    codeCard->setBackgroundColor(vk::kNight);
    codeCard->setBorderThickness(1.0f);
    codeCard->setBorderColor(vk::kLineSoft);
    auto* codeCol = new a::Box(a::Axis::COLUMN);
    codeCol->setGrow(1.0f);
    codeCol->setGap(6.0f);
    codeCol->setAlignItems(a::AlignItems::STRETCH);
    codeCol->addView(vk::makeKicker("EPIC SIGN-IN LINK", vk::kAccent));
    epicUrl_ = vk::makeLabel("-", 14.0f, vk::kAccent);
    epicUrl_->setLineHeight(1.25f);
    codeCol->addView(epicUrl_);
    epicCode_ = vk::makeLabel("", 13.0f, vk::kInkSoft, true);
    codeCol->addView(epicCode_);
    epicQrLabel_ = vk::makeLabel("Scan the QR code or open the link, then enter the code.", 11.5f, vk::kInkMuted, true);
    epicQrLabel_->setLineHeight(1.3f);
    codeCol->addView(epicQrLabel_);
    codeCard->addView(codeCol);
    epicQrHolder_ = new a::Box(a::Axis::COLUMN);
    epicQrHolder_->setAlignItems(a::AlignItems::CENTER);
    epicQrHolder_->setJustifyContent(a::JustifyContent::CENTER);
    epicQrHolder_->setWidth(164.0f);
    epicQrHolder_->setHeight(164.0f);
    epicQrHolder_->setVisibility(a::Visibility::GONE);
    codeCard->addView(epicQrHolder_);
    card->addView(codeCard);

    auto* actions = new a::Box(a::Axis::ROW);
    actions->setGap(10.0f);
    actions->setMarginTop(2.0f);
    epicLoginBtn_ = new vk::AuroraButton("SIGN IN WITH EPIC", true, "globe", 48.0f);
    epicLoginBtn_->setWidth(280.0f);
    epicLoginBtn_->registerClickAction([this](a::View*) {
        startEpicLogin();
        return true;
    });
    actions->addView(epicLoginBtn_);
    epicLogoutBtn_ = new vk::AuroraButton("Sign out", false, "restore", 48.0f);
    epicLogoutBtn_->setWidth(174.0f);
    epicLogoutBtn_->registerClickAction([this](a::View*) {
        startEpicLogout();
        return true;
    });
    actions->addView(epicLogoutBtn_);
    actions->addView(growSpacer());
    auto* backBtn = new vk::AuroraButton("Back to Play", false, "chevron-left", 44.0f);
    backBtn->setWidth(184.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY);
        return true;
    });
    actions->addView(backBtn);
    card->addView(actions);
    page->addView(card);

    auto* note = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    note->setAlignItems(a::AlignItems::STRETCH);
    note->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    note->setGap(6.0f);
    note->setMarginTop(12.0f);
    note->addView(vk::makeKicker("HOW IT WORKS", vk::kAccent));
    auto addNote = [&](const char* t) {
        auto* l = vk::makeLabel(t, 12.5f, vk::kInkSoft);
        l->setLineHeight(1.35f);
        note->addView(l);
    };
    addNote("1. Alkuone opens the Epic sign-in page: scan the QR code or open the link and validate the code from your phone or PC.");
    addNote("2. Alkuone stores a device authentication token on the SD card.");
    addNote("3. At launch, it exchanges the token for a sign-in code and writes UECommandLine.txt with AUTH_TYPE=exchangecode (FortniteSwitchLatestLauncher method).");
    addNote("Epic mode removes the hosts redirect, the SSL bypass and the NIFM patch. Only the Fortnite patches stay installed.");
    page->addView(note);
    page->addView(growSpacer());
    return page;
}

// ---------------------------------------------------------------------------
// Version picker (switchable FortPatcher-NX patches)
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildVersionsPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* head = new a::Box(a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setGap(10.0f);
    head->setMarginBottom(10.0f);
    versionsCurrent_ = vk::makeLabel("", 13.0f, vk::kInkSoft, true);
    versionsCurrent_->setGrow(1.0f);
    head->addView(versionsCurrent_);
    auto* backBtn = new vk::AuroraButton("Back", false, "chevron-left", 44.0f);
    backBtn->setWidth(132.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY_OPTIONS);
        return true;
    });
    head->addView(backBtn);
    page->addView(head);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    versionsList_ = new a::Box(a::Axis::COLUMN);
    versionsList_->setGap(10.0f);
    scroll->setContentView(versionsList_);
    page->addView(scroll);
    return page;
}

void AlkuoneActivity::populateVersionsPage() {
    if (versionsBuilt_ || versionsList_ == nullptr) {
        return;
    }
    versionsBuilt_ = true;
    versionButtons_.clear();
    const std::string installedVer = installedPatchVersion();
    const std::string latestVer = latestPatchVersion();
    auto addVersionBtn = [this, installedVer, latestVer](a::Box* target, const std::string& label,
                                                         const std::string& value, float width) {
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setWidth(width);
        col->setGap(3.0f);
        auto* btn = new vk::AuroraButton(label, false, nullptr, 40.0f);
        btn->setWidth(width);
        btn->registerClickAction([this, value](a::View*) {
            config_.patchVersion = value;
            addLog(LogSource::PATCHES, "Fortnite version (patches): " +
                                            (value == "all" ? std::string("all versions") : value));
            saveConfig();
            return true;
        });
        col->addView(btn);
        // Installed / latest markers and approximate build size under the button.
        const bool installed = !installedVer.empty() && installedVer == value;
        const bool latest = value != "all" && latestVer == value;
        const long long size = patchVersionSizeBytes(value);
        std::string detail;
        if (installed && latest) {
            detail = "Installed · Latest";
        } else if (installed) {
            detail = "Installed";
        } else if (latest) {
            detail = "Latest";
        }
        detail += (detail.empty() ? "~" : "\n~") + (size > 0 ? formatBytes(size) : std::string("size n/a"));
        auto* info = vk::makeLabel(detail, 12.0f, installed ? vk::kTeal : (latest ? vk::kGold : vk::kInkMuted));
        info->setHorizontalAlign(a::HorizontalAlign::CENTER);
        info->setLineHeight(1.2f);
        col->addView(info);
        target->addView(col);
        versionButtons_.emplace_back(value, btn);
    };
    auto makeCard = [](int artIdx) {
        const ArtworkSeason& art = artworkAt(artIdx);
        auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
        card->setAlignItems(a::AlignItems::STRETCH);
        card->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
        card->setGap(9.0f);
        card->setKeyart(art.key, tintOf(art.tint));
        card->setLiftOnChildFocus(true);
        return card;
    };
    auto addCardHeader = [](vk::Panel* card, const std::string& kicker, const std::string& title,
                            const std::string& count) {
        auto* row = new a::Box(a::Axis::ROW);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setGap(12.0f);
        auto* titles = new a::Box(a::Axis::COLUMN);
        titles->setGrow(1.0f);
        titles->setGap(1.0f);
        titles->addView(vk::makeKicker(kicker, vk::kGold));
        titles->addView(vk::makeDisplay(title, 30.0f, vk::kInk));
        row->addView(titles);
        row->addView(new vk::StatusPill(count, vk::kAccent));
        card->addView(row);
    };

    // All versions (auto): default 10.40 / Season X key art.
    {
        auto* card = makeCard(artworkDefaultIndex());
        addCardHeader(card, "AUTO SELECTION", "ALL VERSIONS",
                      std::to_string(availablePatchVersions().size()) + " versions");
        card->addView(vk::makeLabel("Pick the matching FortPatcher-NX patch set automatically for the installed build.",
                                    12.0f, vk::kInkSoft, true));
        auto* row = new a::Box(a::Axis::ROW);
        row->setGap(8.0f);
        addVersionBtn(row, "All versions (auto)", "all", 300.0f);
        card->addView(row);
        versionsList_->addView(card);
    }

    // One key art card per season present in the version list.
    const auto& versions = availablePatchVersions();
    const int perRow = 6;
    const float btnW = 136.0f;
    int seasonCards = 0;
    for (int artIdx = 0; artIdx < artworkCount(); ++artIdx) {
        const ArtworkSeason& art = artworkAt(artIdx);
        std::vector<std::string> group;
        for (const auto& v : versions) {
            if (artworkIndexForVersion(v.version) == artIdx) {
                group.push_back(v.version);
            }
        }
        if (group.empty()) {
            continue;
        }
        auto* card = makeCard(artIdx);
        addCardHeader(card, art.kicker, art.title,
                      std::to_string(group.size()) + (group.size() == 1 ? " version" : " versions"));
        for (size_t base = 0; base < group.size(); base += static_cast<size_t>(perRow)) {
            auto* row = new a::Box(a::Axis::ROW);
            row->setGap(8.0f);
            for (size_t i = base; i < base + static_cast<size_t>(perRow) && i < group.size(); ++i) {
                addVersionBtn(row, group[i], group[i], btnW);
            }
            card->addView(row);
        }
        versionsList_->addView(card);
        ++seasonCards;
    }
    if (seasonCards == 0) {
        versionsList_->addView(vk::makeLabel("Version list unavailable (romfs:/patches_versions.txt).", 13.0f,
                                             vk::kInkMuted, true));
    }
}

// ---------------------------------------------------------------------------
// Quick search page (Y): every page and key action in one filterable list
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildSearchPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* field = new vk::Panel(8.0f, true);
    field->setHeight(46.0f);
    field->setPadding(0.0f, 14.0f, 0.0f, 14.0f);
    field->setGap(10.0f);
    field->setMarginBottom(10.0f);
    field->setAccessibilityRole(a::AccessibilityRole::BUTTON);
    auto* icon = new CadranIcon();
    icon->setIcon("search");
    icon->setColor(vk::kInkMuted);
    icon->setWidth(16.0f);
    icon->setHeight(16.0f);
    field->addView(icon);
    searchQueryLabel_ = vk::makeLabel("Search a setting, a page or an action...", 13.5f, vk::kInkMuted, true);
    field->addView(searchQueryLabel_);
    field->addView(growSpacer());
    searchCountLabel_ = vk::makeLabel("", 11.5f, vk::kInkMuted, true);
    field->addView(searchCountLabel_);
    field->registerClickAction([this](a::View*) {
        openQuickSearch();
        return true;
    });
    searchField_ = field;
    page->addView(field);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    searchResultsBox_ = new a::Box(a::Axis::COLUMN);
    searchResultsBox_->setGap(6.0f);
    scroll->setContentView(searchResultsBox_);
    page->addView(scroll);
    return page;
}

void AlkuoneActivity::refreshSearchPage() {
    struct SearchEntry {
        const char* title;
        const char* sub;
        const char* icon;
        const char* keywords;
        int page;   // -1 when the entry runs an action
        int action; // 0 = open page, 1 = switch account type, 2 = scan, 3 = OTA check, 4 = test backend, 5 = refresh shop, 6 = setup wizard
        bool localOnly; // hidden in Epic Games account mode
    };
    static const SearchEntry kEntries[] = {
        { "Play", "Launch Fortnite and choose the account type", "gamepad",
          "play home fortnite launch account mode epic local", PAGE_PLAY, 0, false },
        { "Servers", "Local servers found on the network", "server",
          "servers lan local matchmaking scan", PAGE_SERVERS, 0, true },
        { "Backend", "Saved slots, health and MCP tool discovery", "globe",
          "backend scan network xmpp mcp port test connection local slots api key", PAGE_BACKEND, 0, true },
        { "Backend setup", "3 steps to start the backend and connect the Switch", "server",
          "backend setup guide help start steps connect address ip port", PAGE_BACKEND_SETUP, 0, true },
        { "Shop", "Local catalog, V-Bucks balance and purchases", "tag",
          "shop store catalog items vbucks buy purchase locker rotation", PAGE_SHOP, 0, true },
        { "Logs", "Launcher, backend and patch log", "code",
          "logs console activity history filter launcher backend patches", PAGE_LOGS, 0, false },
        { "Settings", "Account, IP address, password and updates", "settings",
          "settings configuration account password ota install folder", PAGE_SETTINGS, 0, false },
        { "Game options", "Custom launch arguments and patch reset", "gamepad",
          "options game arguments launch custom uecommandline reset", PAGE_PLAY_OPTIONS, 0, false },
        { "Patches & proxy", "FortPatcher-NX, TLS proxy, hosts and internal files", "shield",
          "patches proxy ssl nifm hosts ips fortpatcher internal files install", PAGE_PATCHES, 0, false },
        { "OTA update", "Check for and install a new version", "download",
          "ota update github check install version", PAGE_OTA, 0, false },
        { "Profile", "Name, avatar and lobby background", "user",
          "profile avatar lobby name background", PAGE_PROFILE, 0, false },
        { "Epic Games account", "Sign in for the official Epic Games servers", "lock",
          "epic account device auth exchange code sign in official", PAGE_EPIC, 0, false },
        { "Fortnite version", "Fortnite version and FortPatcher-NX patches", "shield",
          "version fortnite patches fortpatcher select", PAGE_VERSIONS, 0, false },
        { "Info", "About Alkuone and credits", "info",
          "info about credits version license static270", PAGE_INFO, 0, false },
        { "What's new", "What changed in the installed version", "sparkle",
          "whats new changelog release notes version update", PAGE_WHATS_NEW, 0, false },
        { "Diagnostics", "Version, firmware, SD card, network, frame time, log export", "activity",
          "diagnostics diag log export firmware sd space free ip signal frame time error support", PAGE_DIAGNOSTICS, 0, false },
        { "Key art manager", "Cache size, download missing key art, clear cache", "palette",
          "key art keyart cache images download clear size seasons artwork", PAGE_KEYARTS, 0, false },
        { "Self check", "Test SD card, key art, backend routes, clock, config, GitHub, space", "shield",
          "self check selfcheck verify test diagnose sd keyart backend github clock config space ok fail", PAGE_SELFCHECK, 0, false },
        { "Repair", "Reset config, re-download key art, clear caches", "tools",
          "repair reset fix clear cache config key art reinstall", PAGE_REPAIR, 0, false },
        { "Player profiles", "Local accounts: switch, create, delete, avatars and stats", "users",
          "profiles player account local switch create delete avatar stats active", PAGE_PROFILES, 0, false },
        { "Game server", "Start, stop, restart the local game server, port and players", "server",
          "game server start stop restart port players control local online stopped error", PAGE_GAMESERVER, 0, true },
        { "Bot presets", "Browse difficulty presets, values and apply one", "users",
          "bots presets difficulty apply active files values", PAGE_BOTPRESETS, 0, true },
        { "Players online", "Players connected to the backend, with name and state", "users",
          "players online friends backend lobby match refresh state", PAGE_PLAYERS, 0, true },
        { "Screenshots", "Take a capture, view it, save on the SD card or delete it", "shelf",
          "screenshots captures gallery picture screen save delete sd", PAGE_GALLERY, 0, false },
        { "Backup and restore", "Save or restore config, profiles and caches on the SD card", "save",
          "backup restore export save config profiles cache sd card file archive", PAGE_BACKUP, 0, false },
        { "Local API", "Console state and launch from the local network (Settings)", "chip",
          "local api lan network http status launch remote server", PAGE_SETTINGS, 0, false },
        { "Setup wizard", "3 steps: choose the backend, test it, finish", "server",
          "wizard setup first run backend connect steps", -1, 6, false },
        { "Switch account type", "Epic Games account or local account", "restore",
          "switch account type change epic official local", -1, 1, false },
        { "Scan the network", "Find local backends and game servers", "search",
          "scan network find servers backend local", -1, 2, true },
        { "Test backend", "Check HTTP, TLS, MCP and XMPP of the active backend", "bolt",
          "test backend connection http tls mcp xmpp", -1, 4, true },
        { "Check for updates", "Look for a new Alkuone version", "refresh",
          "check update ota alkuone", -1, 3, false },
        { "Refresh shop", "Reload catalog, V-Bucks balance and locker", "tag",
          "shop refresh catalog balance locker", -1, 5, true },
    };

    const std::string q = toLower(trim(searchQuery_));
    const bool epicMode = isEpicMode(config_);
    if (searchQueryLabel_ != nullptr) {
        if (q.empty()) {
            searchQueryLabel_->setText("Search a setting, a page or an action...");
            searchQueryLabel_->setTextColor(vk::kInkMuted);
        } else {
            searchQueryLabel_->setText("\"" + trim(searchQuery_) + "\"");
            searchQueryLabel_->setTextColor(vk::kInk);
        }
    }
    if (searchResultsBox_ == nullptr) {
        return;
    }
    firstSearchRow_ = nullptr;
    searchResultsBox_->clearViews(true);
    int count = 0;
    for (const auto& e : kEntries) {
        if (epicMode && e.localOnly) {
            continue;
        }
        const std::string hay = toLower(std::string(e.title) + " " + e.sub + " " + e.keywords);
        if (!q.empty() && hay.find(q) == std::string::npos) {
            continue;
        }
        ++count;
        auto* row = new vk::Panel(8.0f, true);
        row->setMinHeight(52.0f);
        row->setPadding(7.0f, 12.0f, 7.0f, 14.0f);
        row->setGap(12.0f);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setAccessibilityRole(a::AccessibilityRole::BUTTON);
        const NVGcolor iconAccent = (e.page >= 0) ? sectionAccent(e.page) : vk::kGold;
        row->addView(vk::makeIconTile(e.icon, iconAccent, 34.0f));
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(2.0f);
        col->addView(vk::makeTitle(e.title, 14.5f, vk::kInk));
        col->addView(vk::makeLabel(e.sub, 11.5f, vk::kInkMuted, true));
        row->addView(col);
        row->addView(chevron());
        const int page = e.page;
        const int action = e.action;
        row->registerClickAction([this, page, action](a::View*) {
            if (action != 0) {
                runQuickAction(action);
                return true;
            }
            if (page < 0 || page == PAGE_SEARCH) {
                return true;
            }
            if (page == PAGE_WHATS_NEW) {
                openWhatsNew();
                return true;
            }
            showPage(page);
            focusLanding(page);
            return true;
        });
        searchResultsBox_->addView(row);
        if (firstSearchRow_ == nullptr) {
            firstSearchRow_ = row;
        }
    }
    if (count == 0) {
        auto* empty = new vk::Panel(10.0f, false, a::Axis::COLUMN);
        empty->setAlignItems(a::AlignItems::CENTER);
        empty->setPadding(22.0f, 22.0f, 22.0f, 22.0f);
        empty->setGap(6.0f);
        empty->addView(vk::makeDisplay("NO RESULTS", 28.0f, vk::kInk));
        empty->addView(vk::makeLabel("Try: play, settings, patches, ota, epic, profile, scan...", 12.5f,
                                     vk::kInkMuted, true));
        searchResultsBox_->addView(empty);
    }
    if (searchCountLabel_ != nullptr) {
        searchCountLabel_->setText(count == 1 ? "1 result" : std::to_string(count) + " results");
    }
}

void AlkuoneActivity::selectAvatar(const std::string& filename) {
    config_.avatar = filename;
    addLog(LogSource::LAUNCHER, "Avatar selected: " + filename);
    saveConfig();
}

void AlkuoneActivity::selectLobby(const std::string& filename) {
    config_.lobby = filename;
    addLog(LogSource::LAUNCHER, "Lobby background selected: " + filename);
    if (root_ != nullptr) {
        root_->setBackdrop(filename);
    }
    saveConfig();
}

// ---------------------------------------------------------------------------
// Navigation & Refresh
// ---------------------------------------------------------------------------

int AlkuoneActivity::navPageForIndex(int index) const {
    static const int kPages[kNavCount] = { PAGE_PLAY, PAGE_SERVERS, PAGE_BACKEND, PAGE_SHOP,
                                           PAGE_LOGS, PAGE_INFO, PAGE_SETTINGS };
    return (index >= 0 && index < kNavCount) ? kPages[index] : PAGE_PLAY;
}

int AlkuoneActivity::navIndexForPage(int page) const {
    switch (page) {
        case PAGE_PLAY:
        case PAGE_PLAY_OPTIONS:
        case PAGE_EPIC:
        case PAGE_VERSIONS:
        case PAGE_PROFILES:
            return 0;
        case PAGE_SERVERS:
        case PAGE_GAMESERVER:
        case PAGE_BOTPRESETS:
        case PAGE_PLAYERS:
            return 1;
        case PAGE_BACKEND:
        case PAGE_BACKEND_SETUP:
            return 2;
        case PAGE_SHOP:
            return 3;
        case PAGE_LOGS:
            return 4;
        case PAGE_INFO:
        case PAGE_WHATS_NEW:
        case PAGE_DIAGNOSTICS:
        case PAGE_SELFCHECK:
        case PAGE_REPAIR:
            return 5;
        case PAGE_SETTINGS:
        case PAGE_PATCHES:
        case PAGE_OTA:
        case PAGE_PROFILE:
        case PAGE_KEYARTS:
        case PAGE_GALLERY:
        case PAGE_BACKUP:
            return 6;
        default:
            return -1;
    }
}

bool AlkuoneActivity::isLocalOnlyPage(int page) const {
    return page == PAGE_SERVERS || page == PAGE_BACKEND || page == PAGE_SHOP || page == PAGE_BACKEND_SETUP ||
           page == PAGE_GAMESERVER || page == PAGE_BOTPRESETS || page == PAGE_PLAYERS;
}

void AlkuoneActivity::updateNavVisibility() {
    const bool epic = isEpicMode(config_);
    for (int i = 0; i < kNavCount; ++i) {
        if (nav_[i] == nullptr) {
            continue;
        }
        const bool hide = epic && isLocalOnlyPage(navPageForIndex(i));
        nav_[i]->setVisibility(hide ? a::Visibility::GONE : a::Visibility::VISIBLE);
    }
}

void AlkuoneActivity::showPage(int page) {
    if (page < 0 || page >= kPageCount) {
        return;
    }
    if (isEpicMode(config_) && isLocalOnlyPage(page)) {
        page = PAGE_PLAY;
    }
    updateNavVisibility();
    const int previousPage = page_;
    if (previousPage == PAGE_PLAY && page != PAGE_PLAY && vk::keyartLargeLoaded()) {
        // The crisp Play hero is only needed on Play: give its RAM back.
        vk::releaseKeyartLarge();
        perf::logMemory("play_large_released");
    }
    page_ = page;
    pageAnim_ = vk::motionEnabled() ? 0.0f : 1.0f;
    for (int i = 0; i < kPageCount; ++i) {
        if (pageBox_[i] != nullptr) {
            if (i == page) {
                pageBox_[i]->setVisibility(a::Visibility::VISIBLE);
            } else {
                pageBox_[i]->setVisibility(a::Visibility::GONE);
                pageBox_[i]->setAlpha(1.0f);
                pageBox_[i]->setTranslationX(0.0f);
                pageBox_[i]->setTranslationY(0.0f);
            }
        }
    }
    applyPageAnim();
    const int navIdx = navIndexForPage(page);
    for (int i = 0; i < kNavCount; ++i) {
        if (nav_[i] != nullptr) {
            nav_[i]->setSelected(i == navIdx);
        }
    }
    if (titleLabel_ != nullptr) {
        titleLabel_->setText(pageTitles_[page]);
    }
    if (titleAccent_ != nullptr) {
        titleAccent_->setBackgroundColor(sectionAccent(page));
    }
    updateHints();
    // Only refresh the page being shown: navigation stays instant. The time
    // spent here is the page open time shown on Diagnostics.
    const auto tOpen = std::chrono::steady_clock::now();
    refreshActivePage();
    const double openMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tOpen).count();
    const bool newMax = !pageOpenSeen_[page] || openMs > pageOpenMaxMs_[page];
    if (newMax) {
        pageOpenMaxMs_[page] = openMs;
    }
    pageOpenMs_[page] = openMs;
    pageOpenSeen_[page] = true;
    if (newMax) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "PERF page name=%s ms=%.1f", pageTitles_[page].c_str(), openMs);
        traceLog(buf);
    }
    updateKeyartScene();
    a::Application::requestRedraw();
}

void AlkuoneActivity::refreshActivePage() {
    switch (page_) {
        case PAGE_PLAY:
            refreshProfile();
            refreshNetwork();
            refreshPlayPage();
            break;
        case PAGE_SERVERS:
            refreshServersPage();
            if (!isEpicMode(config_) && !gameServersBusy_) {
                if (!gameServersFetched_) {
                    startGameServersFetch(false);
                } else if (gameServersFromCache_ && netConnected()) {
                    startGameServersFetch(false);
                }
            }
            break;
        case PAGE_BACKEND:
            refreshBackendPage();
            if (!isEpicMode(config_) && !mcpAutoTried_ && !mcpBusy_) {
                mcpAutoTried_ = true;
                startMcpProbe(false);
            }
            break;
        case PAGE_SHOP:
            refreshShopPage();
            if (!isEpicMode(config_) && !shopBusy_) {
                if (!shopLoaded_) {
                    startShopRefresh(false);
                } else if (shopFromCache_ && netConnected()) {
                    startShopRefresh(false); // refresh the cached data in the background
                }
            }
            break;
        case PAGE_LOGS:
            refreshLogsPage();
            break;
        case PAGE_SETTINGS:
            refreshSettingsPage();
            break;
        case PAGE_PLAY_OPTIONS:
            refreshPlayOptionsPage();
            break;
        case PAGE_PATCHES:
            refreshPatchesPage();
            break;
        case PAGE_OTA:
            refreshOtaPage();
            break;
        case PAGE_PROFILE:
            refreshProfilePage();
            break;
        case PAGE_EPIC:
            refreshEpicPage();
            break;
        case PAGE_VERSIONS:
            refreshVersionsPage();
            break;
        case PAGE_SEARCH:
            refreshSearchPage();
            break;
        case PAGE_BACKEND_SETUP:
            setupTestedFor_.clear(); // live test runs again each time the page opens
            setupOk_ = false;
            refreshBackendSetupPage();
            break;
        case PAGE_DIAGNOSTICS:
            refreshDiagnosticsPage();
            break;
        case PAGE_KEYARTS:
            refreshKeyartPage();
            if (!artworkBusy_ && artworkPending_ && netConnected()) {
                startArtworkDownload();
            }
            break;
        case PAGE_SELFCHECK:
            refreshSelfCheckPage();
            break;
        case PAGE_REPAIR:
            refreshRepairPage();
            break;
        case PAGE_PROFILES:
            refreshProfilesPage();
            break;
        case PAGE_GAMESERVER:
            refreshGameServerPage();
            if (!isEpicMode(config_) && netConnected() && !gameServerStatusBusy_ && !gameServerActionBusy_) {
                const auto now = std::chrono::steady_clock::now();
                if (!gameServerStatusFetched_ || now >= gameServerNextPoll_) {
                    gameServerNextPoll_ = now + std::chrono::seconds(2);
                    startGameServerStatus(false);
                }
            }
            break;
        case PAGE_BOTPRESETS:
            refreshBotPresetsPage();
            if (!isEpicMode(config_) && !botsBusy_ && !botsApplyingBusy_) {
                if (!botsFetched_) {
                    startBotsFetch(false);
                } else if (botsFromCache_ && netConnected()) {
                    startBotsFetch(false);
                }
            }
            break;
        case PAGE_PLAYERS:
            refreshPlayersPage();
            if (!isEpicMode(config_) && !playersBusy_ && !playersFetched_ && netConnected()) {
                startPlayersFetch(false);
            }
            break;
        case PAGE_GALLERY:
            refreshGalleryPage();
            break;
        case PAGE_BACKUP:
            refreshBackupPage();
            break;
        default:
            break;
    }
}

void AlkuoneActivity::refreshAll() {
    status_ = checkStatus(config_);
    if (isEpicMode(config_)) {
        // Official servers: Fortnite NSO patches installed, local redirections removed.
        allInstalled_ = status_.fortnite && !status_.ca && !status_.nifm && !status_.hosts;
    } else {
        allInstalled_ = status_.fortnite && status_.ca && status_.nifm && status_.hosts && status_.cmdline;
    }
    updateNavVisibility();
    refreshOnboarding();
    refreshProfile();
    refreshNetwork();
    refreshPlayPage();
    refreshPlayOptionsPage();
    refreshServersPage();
    refreshBackendPage();
    refreshShopPage();
    refreshLogsPage();
    refreshSettingsPage();
    refreshPatchesPage();
    refreshOtaPage();
    refreshProfilePage();
    refreshEpicPage();
    refreshVersionsPage();
    refreshBackendSetupPage();
    refreshDiagnosticsPage();
    refreshKeyartPage();
    refreshSelfCheckPage();
    refreshRepairPage();
    refreshProfilesPage();
    refreshGameServerPage();
    refreshBotPresetsPage();
    refreshPlayersPage();
    refreshGalleryPage();
    refreshBackupPage();
    refreshLaunchUi();
    refreshWizard();
    updateKeyartScene();
}

bool AlkuoneActivity::anyBusy() const {
    if (mcpBusy_ || gameServersBusy_ || shopBusy_ || shopPurchaseBusy_ || scanBusy_ || testBusy_ ||
        otaBusy_ || installBusy_ || epicBusy_ || artworkBusy_ || slotBatchBusy_ || selfCheckBusy_) {
        return true;
    }
    for (bool checking : slotChecking_) {
        if (checking) {
            return true;
        }
    }
    return false;
}

void AlkuoneActivity::applyPageAnim() {
    a::Box* box = pageBox_[page_];
    if (box == nullptr) {
        return;
    }
    if (!vk::motionEnabled() || pageAnim_ >= 1.0f) {
        box->setAlpha(1.0f);
        box->setTranslationX(0.0f);
        box->setTranslationY(0.0f);
        return;
    }
    const float t = std::clamp(pageAnim_, 0.0f, 1.0f);
    const float inv = 1.0f - t;
    box->setAlpha(t);
    box->setTranslationX(18.0f * inv * inv * inv);
    box->setTranslationY(8.0f * inv * inv);
}

int AlkuoneActivity::focusedSeasonIndex() {
    a::View* v = a::Application::getHoveredView();
    if (v == nullptr) {
        v = a::Application::getCurrentFocus();
    }
    while (v != nullptr) {
        if (auto* panel = dynamic_cast<vk::Panel*>(v)) {
            if (!panel->keyartKey().empty()) {
                const int idx = artworkIndexForKey(panel->keyartKey());
                if (idx >= 0) {
                    return idx;
                }
            }
        }
        v = v->getParent();
    }
    return -1;
}

void AlkuoneActivity::updateKeyartScene() {
    if (root_ == nullptr) {
        return;
    }
    if (page_ == PAGE_PLAY) {
        const int idx = isEpicMode(config_) ? (artworkCount() - 1) : artworkIndexForVersion(config_.patchVersion);
        const ArtworkSeason& art = artworkAt(idx);
        root_->setKeyartScene(art.key, tintOf(art.tint), true);
        return;
    }
    if (page_ == PAGE_VERSIONS && config_.profileCreated) {
        int idx = focusedSeasonIndex();
        if (idx < 0) {
            idx = artworkIndexForVersion(config_.patchVersion);
        }
        const ArtworkSeason& art = artworkAt(idx);
        root_->setKeyartScene(art.key, tintOf(art.tint), true);
        return;
    }
    root_->setKeyartScene(std::string(), vk::kPanel, false);
}

void AlkuoneActivity::tickFrame() {
    perf::noteInteractive();
    perf::onFrame();
    watchdogBusy();
    vk::beginFrame();
    vk::setBusy(anyBusy());

    // Key art download resumes by itself when Wi-Fi comes back (checked every 5 s).
    if (artworkPending_ && !artworkBusy_) {
        const auto now = std::chrono::steady_clock::now();
        if (now - artworkRetryAt_ >= std::chrono::seconds(5)) {
            artworkRetryAt_ = now;
            if (netConnected()) {
                startArtworkDownload();
            }
        }
    }

    // Game server page: poll the backend state every 2 seconds (worker thread only).
    if (page_ == PAGE_GAMESERVER && config_.profileCreated && !wizardVisible_) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= gameServerNextPoll_) {
            gameServerNextPoll_ = now + std::chrono::seconds(netConnected() ? 2 : 5);
            if (netConnected() && !isEpicMode(config_) && !gameServerStatusBusy_ && !gameServerActionBusy_) {
                startGameServerStatus(false);
            }
        }
    }

    // v0.5.0 memory telemetry: crisp Play hero and the small key art cache.
    if (page_ == PAGE_PLAY && vk::keyartLargeLoaded()) {
        if (!loggedPlayHero_) {
            loggedPlayHero_ = true;
            perf::logMemory("play_keyart_large");
        }
    } else if (page_ == PAGE_VERSIONS) {
        int smallCount = 0;
        long long smallBytes = 0;
        long long largeBytes = 0;
        vk::keyartCacheStats(smallCount, smallBytes, largeBytes);
        if (smallCount != lastSmallKeyartCount_) {
            lastSmallKeyartCount_ = smallCount;
            perf::logMemory("keyarts_small_cached");
        }
    }

    const bool motion = vk::motionEnabled();
    const bool pageWasAnimating = pageAnim_ < 1.0f;
    if (pageWasAnimating) {
        pageAnim_ = motion ? std::min(1.0f, pageAnim_ + vk::frameDelta() / 0.18f) : 1.0f;
        applyPageAnim();
    }

    const bool fadeBefore = root_ != nullptr && root_->keyartFading();
    if (root_ != nullptr) {
        root_->tick();
        if (page_ == PAGE_VERSIONS && config_.profileCreated) {
            updateKeyartScene();
        }
    }
    const bool fadeAfter = root_ != nullptr && root_->keyartFading();

    const bool busy = vk::isBusy();
    if (playStrip_ != nullptr) {
        playStrip_->setPulse(busy);
    }
    if (topPill_ != nullptr) {
        topPill_->setPulse(busy);
    }
    if (spinner_ != nullptr) {
        spinner_->setBusy(busy);
    }
    if ((busy && motion) || pageWasAnimating || pageAnim_ < 1.0f || fadeBefore || fadeAfter) {
        a::Application::requestRedraw();
    }
}

void AlkuoneActivity::watchdogBusy() {
    // Safety net for the network probes and page fetches: each one runs in a
    // worker with short curl timeouts, and if a result never arrives the
    // spinner is cleared here instead of turning forever.
    using Clock = std::chrono::steady_clock;
    bool netBusy = mcpBusy_ || gameServersBusy_ || shopBusy_ || shopPurchaseBusy_ || testBusy_ || slotBatchBusy_;
    for (bool checking : slotChecking_) {
        netBusy = netBusy || checking;
    }
    if (!netBusy) {
        netBusySince_ = Clock::time_point{};
        return;
    }
    const Clock::time_point now = Clock::now();
    if (netBusySince_.time_since_epoch().count() == 0) {
        netBusySince_ = now;
        return;
    }
    if (now - netBusySince_ < std::chrono::seconds(30)) {
        return;
    }
    mcpBusy_ = false;
    gameServersBusy_ = false;
    gameServersFetched_ = true; // do not auto-retry from refreshActivePage
    shopBusy_ = false;
    shopPurchaseBusy_ = false;
    testBusy_ = false;
    slotBatchBusy_ = false;
    for (size_t i = 0; i < slotChecking_.size(); ++i) {
        slotChecking_[i] = false;
    }
    netBusySince_ = Clock::time_point{};
    const std::string timeout = "Server not responding (timeout)";
    if (!mcpOnline_ && mcpError_.empty()) {
        mcpError_ = timeout;
    }
    if (gameServersError_.empty()) {
        gameServersError_ = timeout;
    }
    if (!shopLoaded_) {
        shopLoaded_ = true; // show the error state, not an endless auto-refresh
        if (shopError_.empty()) {
            shopError_ = timeout;
        }
    }
    addLog(LogSource::BACKEND, "Network request timed out; busy state cleared");
    refreshActivePage();
    cu::refuse("Request timed out. Check the connection, then try again.");
}

void AlkuoneActivity::startArtworkDownload(bool userRequested) {
    if (artworkBusy_) {
        return;
    }
    if (!netConnected()) {
        artworkPending_ = true;
        refreshKeyartPage();
        if (userRequested) {
            cu::error("No connection", "Connect the Switch to Wi-Fi, then download the missing key art again.");
        } else {
            addLog(LogSource::LAUNCHER, "Artwork cache: offline, will resume when Wi-Fi is back");
        }
        return;
    }
    artworkBusy_ = true;
    artworkPending_ = false;
    artworkDone_ = 0;
    artworkTotal_ = artworkCount();
    artworkPercent_ = 0;
    addLog(LogSource::LAUNCHER, "Artwork cache: checking data/images");
    refreshKeyartPage();
    auto alive = root_->aliveToken();
    // Own thread: the download can take minutes and must not delay the other
    // background tasks (slot health, OTA check, scans).
    std::thread([this, alive, userRequested]() {
        auto lastPct = std::make_shared<int>(-1);
        ArtworkRunResult run;
        try {
            artworkDownloadMissing([&alive]() { return alive.expired(); },
                               [this, alive, lastPct](int done, int total) {
                                   const int pct = total > 0 ? done * 100 / total : 0;
                                   if (pct == *lastPct) {
                                       return;
                                   }
                                   *lastPct = pct;
                                   a::sync([this, alive, done, total, pct]() {
                                       if (alive.expired()) {
                                           return;
                                       }
                                       artworkDone_ = done;
                                       artworkTotal_ = total;
                                       artworkPercent_ = pct;
                                       refreshKeyartPage();
                                       a::Application::requestRedraw();
                                   });
                               },
                               run);
        } catch (...) {
            run.interrupted = true;
        }
        a::sync([this, alive, run, userRequested]() {
            if (alive.expired()) {
                return;
            }
            artworkBusy_ = false;
            artworkDone_ = run.done;
            artworkTotal_ = run.total;
            artworkPercent_ = run.total > 0 ? run.done * 100 / run.total : 100;
            artworkPending_ = run.interrupted;
            keyartStatsValid_ = false;
            if (run.downloadedFiles > 0) {
                vk::clearMissingKeyart();
                addLog(LogSource::LAUNCHER, "Artwork cache: " + std::to_string(run.downloadedFiles) + " file(s) downloaded");
                refreshPlayPage();
                refreshVersionsPage();
                refreshProfilePage();
                updateKeyartScene();
            }
            if (run.interrupted) {
                addLog(LogSource::LAUNCHER, "[E-ART-01] Artwork cache: interrupted, resumes when Wi-Fi is back");
            } else if (run.downloadedFiles == 0) {
                addLog(LogSource::LAUNCHER, run.unavailable > 0
                                               ? ("Artwork cache: " + std::to_string(run.unavailable) + " season(s) unavailable")
                                               : std::string("Artwork cache: up to date"));
            }
            if (run.downloadedFiles > 0 && !run.interrupted) {
                cu::notify("Season artwork cached", cu::Toast::Done);
            } else if (userRequested && run.interrupted) {
                cu::notify("Download paused: Wi-Fi lost. It resumes by itself when the connection is back.", cu::Toast::Info);
            } else if (userRequested && run.downloadedFiles == 0 && run.unavailable == 0) {
                cu::notify("Key art cache is already complete", cu::Toast::Done);
            }
            refreshKeyartPage();
            a::Application::requestRedraw();
        });
    }).detach();
}

void AlkuoneActivity::toggleReduceMotion() {
    config_.reduceMotion = !config_.reduceMotion;
    a::Application::setReduceMotion(config_.reduceMotion);
    addLog(LogSource::LAUNCHER, config_.reduceMotion ? "Reduced motion: on" : "Reduced motion: off");
    if (!vk::motionEnabled()) {
        pageAnim_ = 1.0f;
        applyPageAnim();
        if (root_ != nullptr) {
            root_->finishKeyartFade();
        }
    }
    saveConfig();
}

void AlkuoneActivity::refreshOnboarding() {
    if (onbUserVal_ != nullptr) {
        onbUserVal_->setText(trim(config_.username).empty() ? "Player" : trim(config_.username));
    }
    if (onbPassVal_ != nullptr) {
        onbPassVal_->setText(config_.password.empty() ? "(default)" : "••••••••");
    }
}

void AlkuoneActivity::refreshProfile() {
    const PlayerProfile* actProf = findProfile(profiles_, profiles_.activeId);
    const bool customLogin = actProf != nullptr && actProf->hasPassword();
    const std::string login = trim(config_.username);
    const std::string user =
        customLogin ? (login.empty() ? std::string("Player") : login) : effectiveUsername(config_);
    if (userName_ != nullptr) {
        userName_->setText(user);
    }
    if (userMail_ != nullptr) {
        std::string mail = toLower(login);
        if (!customLogin && mail.find('@') == std::string::npos) {
            mail += "@projectreboot.dev";
        }
        userMail_->setText(mail);
    }
    if (avatarImg_ != nullptr && !config_.avatar.empty() && shownSidebarAvatar_ != config_.avatar) {
        shownSidebarAvatar_ = config_.avatar;
        avatarImg_->setImageFromRes("img/avatars/" + config_.avatar);
    }
    if (root_ != nullptr) {
        root_->setBackdrop(config_.lobby);
    }
}

void AlkuoneActivity::refreshProfilePage() {
    const PlayerProfile* actProf = findProfile(profiles_, profiles_.activeId);
    const bool customLogin = actProf != nullptr && actProf->hasPassword();
    const std::string login = trim(config_.username);
    const std::string user = customLogin ? (login.empty() ? std::string("Player") : login) : effectiveUsername(config_);
    if (profileName_ != nullptr) {
        profileName_->setText(user);
    }
    if (profileMail_ != nullptr) {
        std::string mail = toLower(login);
        if (!customLogin && mail.find('@') == std::string::npos) {
            mail += "@projectreboot.dev";
        }
        profileMail_->setText(mail);
    }
    if (profileAvatarImg_ != nullptr && !config_.avatar.empty() && shownProfileAvatar_ != config_.avatar) {
        shownProfileAvatar_ = config_.avatar;
        profileAvatarImg_->setImageFromRes("img/avatars/" + config_.avatar);
    }
    if (profileLobbyVal_ != nullptr) {
        profileLobbyVal_->setText(config_.lobby);
    }
    if (profilePassState_ != nullptr) {
        const PlayerProfile* act = findProfile(profiles_, profiles_.activeId);
        if (act != nullptr && act->hasPassword()) {
            const bool ready = profileSessionId_ == act->id && !profileSessionPassword_.empty();
            profilePassState_->setText(ready ? "Password: set · stored as a hash (ready for this session)"
                                             : "Password: set · stored as a hash (asked at launch)");
            profilePassState_->setTextColor(vk::kInkSoft);
        } else {
            profilePassState_->setText("Password: default (no password)");
            profilePassState_->setTextColor(vk::kInkMuted);
        }
    }
}

void AlkuoneActivity::refreshNetwork() {
    const bool online = netConnected();
    if (netPill_ != nullptr) {
        netPill_->set(online ? "Online" : "Offline mode", online ? vk::kTeal : vk::kAmber);
    }
}

void AlkuoneActivity::refreshPlayPage() {
    const bool epic = isEpicMode(config_);
    const bool online = netConnected();
    const bool epicLogged = epicAuth_.valid();
    const std::string epicName = epicAuth_.displayName.empty() ? std::string("Epic") : epicAuth_.displayName;

    const int artIdx = epic ? (artworkCount() - 1) : artworkIndexForVersion(config_.patchVersion);
    const ArtworkSeason& art = artworkAt(artIdx);
    if (heroPanel_ != nullptr && page_ == PAGE_PLAY) {
        heroPanel_->setKeyart(art.key, tintOf(art.tint), true);
    }
    if (heroSeasonKicker_ != nullptr) {
        heroSeasonKicker_->setText(epic ? (std::string("CURRENT · ") + art.kicker) : std::string(art.kicker));
    }
    if (heroSeasonTitle_ != nullptr) {
        heroSeasonTitle_->setText(art.title);
    }

    if (heroKicker_ != nullptr) {
        heroKicker_->setText(epic ? "EPIC GAMES ACCOUNT · OFFICIAL SERVERS" : "LOCAL ACCOUNT · PRIVATE SERVER");
        heroKicker_->setTextColor(epic ? vk::kAccent : vk::kGold);
    }
    if (heroSub_ != nullptr) {
        if (epic) {
            heroSub_->setText("Current Fortnite · official Epic Games servers");
        } else {
            heroSub_->setText("FortPatcher-NX · " + selectedPatchLabel(config_) + " · " +
                              std::to_string(availablePatchVersions().size()) + " versions");
        }
    }
    if (modeEpicBtn_ != nullptr) {
        modeEpicBtn_->setPrimary(epic);
    }
    if (modeLocalBtn_ != nullptr) {
        modeLocalBtn_->setPrimary(!epic);
    }
    if (playScanMini_ != nullptr) {
        playScanMini_->setVisibility(epic ? a::Visibility::GONE : a::Visibility::VISIBLE);
    }

    const std::string bLabel = config_.backendName.empty() ? config_.serverIp : (config_.backendName + " · " + config_.serverIp);
    if (playBackendBtn_ != nullptr) {
        if (epic) {
            playBackendBtn_->setText(epicLogged ? ("Epic account: " + epicName) : "Epic account: sign in");
        } else if (backends_.size() > 1) {
            playBackendBtn_->setText(bLabel + " (" + std::to_string(backends_.size()) + ")");
        } else {
            playBackendBtn_->setText(bLabel);
        }
    }
    if (playStatusPill_ != nullptr) {
        if (epic) {
            if (!allInstalled_) {
                playStatusPill_->set("Setup required", vk::kAmber);
            } else if (!epicLogged) {
                playStatusPill_->set("Epic account required", vk::kAmber);
            } else {
                playStatusPill_->set("Ready to play (Epic)", vk::kTeal);
            }
        } else if (!online) {
            // Clean offline state: local play stays available without Internet.
            playStatusPill_->set(allInstalled_ ? "Offline · ready to play" : "Offline · patches required",
                                 allInstalled_ ? vk::kTeal : vk::kAmber);
        } else {
            playStatusPill_->set(allInstalled_ ? "Ready to play" : "Patches required",
                                 allInstalled_ ? vk::kTeal : vk::kAmber);
        }
    }
    if (playStatusSub_ != nullptr) {
        if (epic) {
            if (!allInstalled_) {
                playStatusSub_->setText("Prepare Epic mode: Fortnite patches, no redirect");
            } else if (!epicLogged) {
                playStatusSub_->setText("Sign in to your Epic Games account to play online");
            } else if (status_.cmdline) {
                playStatusSub_->setText("Official Epic server · " + epicName);
            } else {
                playStatusSub_->setText("Official Epic server · token renewed at launch");
            }
        } else if (!online) {
            playStatusSub_->setText(allInstalled_ ? "No Internet · local play still works"
                                                  : "No Internet · install patches, then Play");
        } else {
            playStatusSub_->setText(allInstalled_ ? "Redirect active to " + config_.serverIp
                                                  : "Run Install patches & proxy");
        }
    }
    if (playInstallBtn_ != nullptr) {
        playInstallBtn_->setText(installBusy_ ? "Preparing..."
                                              : (epic ? "Prepare Epic mode" : "Install patches & proxy"));
    }
    if (playAvatarImg_ != nullptr && !config_.avatar.empty() && shownPlayAvatar_ != config_.avatar) {
        shownPlayAvatar_ = config_.avatar;
        playAvatarImg_->setImageFromRes("img/avatars/" + config_.avatar);
    }
    if (playUserVal_ != nullptr) {
        playUserVal_->setText(epic ? (epicLogged ? epicName : std::string("Not signed in")) : effectiveUsername(config_));
    }
    const PlayerProfile* actProfile = profilesLoaded_ ? findProfile(profiles_, profiles_.activeId) : nullptr;
    profileLockedFlag_.store(actProfile != nullptr && actProfile->hasPassword() &&
                             !(profileSessionId_ == actProfile->id && !profileSessionPassword_.empty()));
    if (playPassVal_ != nullptr) {
        if (epic) {
            playPassVal_->setText(epicLogged ? std::string("Epic account") : std::string("-"));
        } else if (actProfile != nullptr && actProfile->hasPassword()) {
            const bool ready = profileSessionId_ == actProfile->id && !profileSessionPassword_.empty();
            playPassVal_->setText(ready ? std::string("••••••••") : std::string("password asked at launch"));
        } else {
            playPassVal_->setText("(default)");
        }
    }

    // Quick resume card: last used profile (highest last played date, else active).
    const PlayerProfile* lastUsed = nullptr;
    for (const auto& p : profiles_.profiles) {
        if (p.lastPlayed > 0 && (lastUsed == nullptr || p.lastPlayed > lastUsed->lastPlayed)) {
            lastUsed = &p;
        }
    }
    if (lastUsed == nullptr) {
        lastUsed = actProfile;
    }
    if (recentProfileCard_ != nullptr) {
        const bool show = !epic && lastUsed != nullptr;
        recentProfileCard_->setVisibility(show ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (show) {
            recentProfileId_ = lastUsed->id;
            if (recentProfileName_ != nullptr) {
                recentProfileName_->setText(lastUsed->name);
            }
            if (recentProfileMeta_ != nullptr) {
                std::string meta = lastUsed->lastPlayed > 0
                                       ? ("Last played " + dateOnlyText(lastUsed->lastPlayed) + " at " +
                                          clockText(lastUsed->lastPlayed).substr(0, 5))
                                       : std::string("No game played yet");
                meta += " · " + std::to_string(lastUsed->launches) +
                        (lastUsed->launches == 1 ? " game launched" : " games launched");
                recentProfileMeta_->setText(meta);
            }
            if (recentProfileAvatar_ != nullptr && recentShownAvatar_ != lastUsed->avatar) {
                recentShownAvatar_ = lastUsed->avatar;
                recentProfileAvatar_->setImageFromRes("img/avatars/" + lastUsed->avatar);
            }
            if (recentProfileBtn_ != nullptr) {
                recentProfileBtn_->setText("Play again as " + lastUsed->name);
            }
        } else {
            recentProfileId_.clear();
        }
    }

    if (stripServersVal_ != nullptr) {
        stripServersVal_->setText(epic ? "Epic"
                                       : (backends_.empty() ? "Off" : std::to_string(backends_.size()) + " active"));
    }
    if (stripServersSub_ != nullptr) {
        stripServersSub_->setText(epic ? "Official server"
                                       : (config_.gameServerPort > 0
                                              ? ("Play target " + config_.gameServerHost + ":" + std::to_string(config_.gameServerPort))
                                              : (backends_.empty() ? "Scan in Servers" : "LAN detected")));
    }
    if (stripBackendVal_ != nullptr) {
        stripBackendVal_->setText(epic ? "Epic account"
                                       : (config_.backendName.empty() ? "Configured" : config_.backendName));
    }
    if (stripBackendSub_ != nullptr) {
        stripBackendSub_->setText(epic ? (epicLogged ? epicName : std::string("Not signed in"))
                                       : (config_.serverIp + ":" + std::to_string(config_.backendPort)));
    }
    if (stripPatchesVal_ != nullptr) {
        stripPatchesVal_->setText(allInstalled_ ? "Ready" : "Incomplete");
    }
    if (stripPatchesSub_ != nullptr) {
        if (epic) {
            stripPatchesSub_->setText(allInstalled_ ? "FortPatcher NSO · no redirect" : "Prepare Epic mode");
        } else {
            stripPatchesSub_->setText(allInstalled_ ? (std::to_string(status_.fortniteExpected) + " IPS + SSL + NIFM")
                                                    : "Required before Play");
        }
    }
    if (stripXmppVal_ != nullptr) {
        stripXmppVal_->setText(epic ? "Official"
                                    : (hasReport_ ? ((lastReport_.xmppOk && lastReport_.mcpOk) ? "OK" : "Partial") : "-"));
    }
    if (stripXmppSub_ != nullptr) {
        stripXmppSub_->setText(epic ? (online ? "Epic Games" : "No Internet")
                                    : (!online ? "Offline · local play OK"
                                               : (hasReport_ ? (lastReport_.proxyReachable ? "TLS 443 proxy OK" : "Proxy 443 missing")
                                                             : "Not tested")));
    }

    if (recentLogsBox_ != nullptr) {
        auto recent = getRecentLogs(4);
        std::string sig;
        for (const auto& e : recent) {
            sig += e.timestamp + "|" + e.message + "\n";
        }
        if (sig != recentLogsSig_) {
            recentLogsSig_ = sig;
            recentLogsBox_->clearViews(true);
            if (recent.empty()) {
                recentLogsBox_->addView(vk::makeLabel("No recent activity.", 12.0f, vk::kInkMuted, true));
            } else {
                for (const auto& e : recent) {
                    std::string line = "[" + e.timestamp + "] [" + logSourceName(e.source) + "] " + e.message;
                    recentLogsBox_->addView(vk::makeLabel(line, 11.5f, vk::kInkSoft, true));
                }
            }
        }
    }
}

a::Box* AlkuoneActivity::makeSlotCard(int index) {
    if (index < 0 || index >= static_cast<int>(config_.backendSlots.size())) {
        return new a::Box();
    }
    const BackendSlot slot = config_.backendSlots[static_cast<size_t>(index)];
    const SlotHealth health = index < static_cast<int>(slotHealth_.size()) ? slotHealth_[static_cast<size_t>(index)] : SlotHealth{};
    const bool checking = index < static_cast<int>(slotChecking_.size()) && slotChecking_[static_cast<size_t>(index)];
    const bool isDefault = index == config_.defaultSlot;
    const bool isActive = (slot.port == config_.backendPort) &&
                          (slot.host == config_.serverIp || slot.name == config_.backendName);
    const NVGcolor accent = checking ? vk::kIce
                                     : (health.tested ? (health.online ? vk::kTeal : vk::kCoral) : vk::kInkMuted);

    auto* card = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setPadding(10.0f, 16.0f, 10.0f, 18.0f);
    card->setGap(6.0f);
    card->setAccentStrip(accent, true);

    auto* top = new a::Box(a::Axis::ROW);
    top->setAlignItems(a::AlignItems::CENTER);
    top->setGap(8.0f);
    top->addView(vk::makeTitle(slot.name.empty() ? slot.host : slot.name, 16.5f, vk::kInk));
    if (isDefault) {
        top->addView(new vk::StatusPill("Default", vk::kAmber));
    }
    if (isActive) {
        top->addView(new vk::StatusPill("Active", vk::kAccent));
    }
    if (!slot.apiKey.empty()) {
        top->addView(new vk::StatusPill("API key", vk::kIris));
    }
    if (!slot.notes.empty()) {
        top->addView(new vk::StatusPill(slot.notes, vk::kInkMuted));
    }
    top->addView(growSpacer());
    const std::string healthText = checking ? "Checking..."
                                            : (health.tested ? (health.online ? "Online" : "Offline") : "Not tested");
    top->addView(new vk::StatusPill(healthText, accent));
    if (!checking && health.online && !health.version.empty()) {
        top->addView(new vk::StatusPill("v" + health.version, vk::kAccent));
    }
    if (!checking && health.tested && health.latencyMs > 0) {
        top->addView(new vk::StatusPill(std::to_string(health.latencyMs) + " ms", health.online ? vk::kTeal : vk::kInkMuted));
    }
    card->addView(top);

    std::string detail = slot.host + ":" + std::to_string(slot.port);
    if (health.tested && !health.online && !health.error.empty()) {
        detail += " · " + health.error;
    } else if (health.online && health.toolsCount >= 0) {
        detail += " · MCP: " + std::to_string(health.toolsCount) + " tool(s)";
    }
    card->addView(vk::makeLabel(detail, 11.5f, vk::kInkSoft, true));

    auto* actions = new a::Box(a::Axis::ROW);
    actions->setGap(8.0f);
    auto* useBtn = new vk::AuroraButton(isActive ? "Active" : "Use", !isActive, "check", 36.0f);
    useBtn->setWidth(132.0f);
    useBtn->registerClickAction([this, index](a::View*) {
        activateSlot(index);
        return true;
    });
    actions->addView(useBtn);
    auto* defBtn = new vk::AuroraButton(isDefault ? "Default" : "Set default", isDefault, "save", 36.0f);
    defBtn->setWidth(158.0f);
    defBtn->registerClickAction([this, index](a::View*) {
        setDefaultSlot(index);
        return true;
    });
    actions->addView(defBtn);
    auto* testBtn = new vk::AuroraButton(checking ? "Testing..." : "Test", false, "bolt", 36.0f);
    testBtn->setWidth(120.0f);
    testBtn->registerClickAction([this, index](a::View*) {
        startSlotCheck(index, true);
        return true;
    });
    actions->addView(testBtn);
    auto* delBtn = new vk::AuroraButton("Remove", false, "trash", 36.0f);
    delBtn->setWidth(124.0f);
    delBtn->registerClickAction([this, index](a::View*) {
        deleteSlot(index);
        return true;
    });
    actions->addView(delBtn);
    card->addView(actions);
    return card;
}

a::Box* AlkuoneActivity::makeGameServerCard(const GameServerInfo& gs) {
    const bool isTarget = config_.gameServerPort == gs.port && config_.gameServerHost == gs.host;
    const NVGcolor accent = gs.online ? vk::kTeal : vk::kInkMuted;
    auto* card = new vk::Panel(8.0f, true, a::Axis::ROW);
    card->setAlignItems(a::AlignItems::CENTER);
    card->setPadding(8.0f, 14.0f, 8.0f, 16.0f);
    card->setGap(12.0f);
    card->setAccentStrip(accent, true);
    card->addView(vk::makeIconTile("gamepad", accent, 36.0f));
    auto* col = new a::Box(a::Axis::COLUMN);
    col->setGrow(1.0f);
    col->setGap(2.0f);
    std::string title = gs.name.empty() ? (gs.host + ":" + std::to_string(gs.port)) : gs.name;
    col->addView(vk::makeTitle(title, 15.0f, vk::kInk));
    std::string sub = gs.host + ":" + std::to_string(gs.port);
    if (!gs.version.empty()) {
        sub += " · v" + gs.version;
    }
    if (gs.players >= 0) {
        sub += " · " + std::to_string(gs.players) + (gs.maxPlayers > 0 ? "/" + std::to_string(gs.maxPlayers) : "") + " players";
    }
    sub += gs.fromLan ? " · LAN port" : " · API";
    col->addView(vk::makeLabel(sub, 11.5f, vk::kInkSoft, true));
    card->addView(col);
    card->addView(new vk::StatusPill(gs.online ? "Online" : "Offline", accent));
    auto* useBtn = new vk::AuroraButton(isTarget ? "Play target" : "Use for Play", !isTarget, "check", 38.0f);
    useBtn->setWidth(172.0f);
    useBtn->registerClickAction([this, gs](a::View*) {
        config_.gameServerName = gs.name;
        config_.gameServerHost = gs.host;
        config_.gameServerPort = gs.port;
        addLog(LogSource::BACKEND, "Game server target: " + gs.host + ":" + std::to_string(gs.port));
        saveConfig();
        cu::notify("Play target: " + gs.host + ":" + std::to_string(gs.port), cu::Toast::Done);
        return true;
    });
    card->addView(useBtn);
    return card;
}

void AlkuoneActivity::refreshSlotsList() {
    if (slotsList_ == nullptr) {
        return;
    }
    std::string sig = std::to_string(config_.defaultSlot) + "|" + config_.serverIp + ":" + std::to_string(config_.backendPort) +
                      "|" + config_.backendName + "|" + std::to_string(config_.backendSlots.size());
    for (size_t i = 0; i < config_.backendSlots.size(); ++i) {
        const auto& s = config_.backendSlots[i];
        sig += "|" + s.name + "," + s.host + "," + std::to_string(s.port) + "," + s.apiKey + "," + s.notes;
        if (i < slotHealth_.size()) {
            const auto& h = slotHealth_[i];
            sig += "," + std::string(h.tested ? "1" : "0") + (h.online ? "1" : "0") + "," + h.version + "," +
                   std::to_string(h.latencyMs) + "," + std::to_string(h.toolsCount) + "," + h.error;
        }
        sig += (i < slotChecking_.size() && slotChecking_[i]) ? ",c" : ",-";
    }
    if (sig == slotsSig_) {
        return;
    }
    slotsSig_ = sig;
    slotsList_->clearViews(true);
    if (config_.backendSlots.empty()) {
        slotsList_->addView(vk::makeLabel("No backend slot yet. Press Add slot.", 12.0f, vk::kInkMuted, true));
        return;
    }
    for (size_t i = 0; i < config_.backendSlots.size(); ++i) {
        slotsList_->addView(makeSlotCard(static_cast<int>(i)));
    }
}

void AlkuoneActivity::loadCaches() {
    cache::purge();
    if (!isEpicMode(config_)) {
        const cache::ShopSnapshot shop = cache::loadShop();
        if (shop.valid) {
            shopItems_ = shop.items;
            shopBalance_ = shop.balance;
            shopLockerKnown_ = shop.lockerKnown;
            shopLocker_ = shop.locker;
            for (const auto& id : shopLocker_) {
                for (auto& item : shopItems_) {
                    if (item.id == id) {
                        item.owned = true;
                    }
                }
            }
            shopLoaded_ = true;
            shopFromCache_ = true;
            shopCacheText_ = shop.updatedText;
            addLog(LogSource::LAUNCHER, "Cache: shop loaded (" + std::to_string(shopItems_.size()) + " item(s), updated " +
                                             shop.updatedText + ")");
        }
        const cache::ServersSnapshot servers = cache::loadServers();
        if (servers.valid) {
            gameServers_ = servers.servers;
            gameServersFromCache_ = true;
            gameServersCacheText_ = servers.updatedText;
            gameServersFetched_ = true;
            addLog(LogSource::LAUNCHER, "Cache: game servers loaded (" + std::to_string(gameServers_.size()) +
                                             ", updated " + servers.updatedText + ")");
        }
        const cache::BotsSnapshot botsSnap = cache::loadBots();
        if (botsSnap.valid) {
            bots_.presets = botsSnap.presets;
            bots_.activeId = botsSnap.activeId;
            bots_.ok = true;
            botsFromCache_ = true;
            botsCacheText_ = botsSnap.updatedText;
            botsFetched_ = true;
            addLog(LogSource::LAUNCHER, "Cache: bot presets loaded (" + std::to_string(bots_.presets.size()) +
                                             ", updated " + botsSnap.updatedText + ")");
        }
    }
    addLog(LogSource::LAUNCHER, "Cache: " + std::to_string(cache::totalBytes() / 1024) + " KB in sdcard cache");
}

void AlkuoneActivity::saveShopCache() {
    cache::ShopSnapshot snap;
    snap.updated = static_cast<long long>(std::time(nullptr));
    snap.items = shopItems_;
    snap.balance = shopBalance_;
    snap.lockerKnown = shopLockerKnown_;
    snap.locker = shopLocker_;
    if (cache::saveShop(snap)) {
        const cache::ShopSnapshot saved = cache::loadShop();
        if (saved.valid) {
            shopCacheText_ = saved.updatedText;
        }
        addLog(LogSource::LAUNCHER, "Cache: shop saved (" + std::to_string(shopItems_.size()) + " item(s))");
    } else {
        addLog(LogSource::LAUNCHER, "[E-CACHE-01] Cache: shop write error");
    }
}

void AlkuoneActivity::refreshShopPage() {
    publishLocalApiState();
    const bool haveItems = shopLoaded_ && !shopItems_.empty();
    const bool offlineCache = haveItems && (!netConnected() || shopOfflineCache_);
    shopOfflineCache_ = offlineCache;
    if (shopBanner_ != nullptr && shopBannerLabel_ != nullptr) {
        shopBanner_->setVisibility(offlineCache ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (offlineCache) {
            shopBannerLabel_->setText("Offline, showing cached data" +
                                      (shopCacheText_.empty() ? std::string() : " · Updated " + shopCacheText_));
        }
    }
    if (shopBalanceLabel_ != nullptr) {
        shopBalanceLabel_->setText(shopBalance_ >= 0 ? ("V-Bucks: " + std::to_string(shopBalance_)) : "V-Bucks: -");
    }
    if (shopRefreshBtn_ != nullptr) {
        shopRefreshBtn_->setText(shopBusy_ ? "Loading..." : "Refresh");
    }
    if (shopStatusLabel_ != nullptr) {
        std::string text;
        NVGcolor color = vk::kInkSoft;
        if (shopBusy_ && shopItems_.empty()) {
            text = "Loading catalog, balance and locker...";
            color = vk::kIce;
        } else if (offlineCache) {
            text = "Offline · cached shop" + (shopCacheText_.empty() ? std::string() : " · Updated " + shopCacheText_);
            color = vk::kAmber;
        } else if (shopBusy_) {
            text = "Refreshing catalog, balance and locker...";
            color = vk::kIce;
        } else if (!shopError_.empty() && !haveItems) {
            text = shopError_;
            color = vk::kCoral;
        } else if (!shopError_.empty()) {
            text = shopError_ + " · showing the last loaded data";
            color = vk::kCoral;
        } else if (!shopNotice_.empty()) {
            text = shopNotice_;
            color = vk::kTeal;
        } else if (shopLoaded_) {
            text = "Catalog: " + std::to_string(shopItems_.size()) + " item(s)";
        } else {
            text = "Shop not loaded. Press Refresh.";
        }
        shopStatusLabel_->setText(text);
        shopStatusLabel_->setTextColor(color);
    }
    if (shopLockerLabel_ != nullptr) {
        shopLockerLabel_->setText(shopLockerKnown_ ? ("Locker: " + std::to_string(shopLocker_.size()) + " item(s)")
                                                   : "Locker: not loaded");
    }
    if (shopItemsBox_ == nullptr) {
        return;
    }

    std::string sig = std::string(shopBusy_ ? "b" : "-") + (shopLoaded_ ? "l" : "-") + "|" + shopError_ + "|" +
                      (offlineCache ? "c" + shopCacheText_ : "-") + "|" +
                      std::to_string(shopItems_.size()) + "|" + std::to_string(shopBalance_) + "|" +
                      (shopLockerKnown_ ? "k" : "-") + std::to_string(shopLocker_.size());
    for (const auto& it : shopItems_) {
        sig += "|" + it.id + "," + it.name + "," + std::to_string(it.price) + "," + it.rarity + "," +
               (it.owned ? "1" : "0") + "," + it.description;
    }
    const std::string effectiveSig = sig + "|" + shopNotice_;
    if (effectiveSig == shopSig_) {
        return;
    }
    shopSig_ = effectiveSig;
    shopItemsBox_->clearViews(true);

    auto addEmpty = [this](const char* title, const std::string& message, const std::string& detail) {
        auto* empty = new vk::Panel(10.0f, false, a::Axis::COLUMN);
        empty->setAlignItems(a::AlignItems::CENTER);
        empty->setJustifyContent(a::JustifyContent::CENTER);
        empty->setPadding(26.0f, 26.0f, 26.0f, 26.0f);
        empty->setGap(8.0f);
        empty->addView(vk::makeDisplay(title, 28.0f, vk::kInk));
        empty->addView(vk::makeLabel(message, 13.0f, vk::kInkSoft));
        if (!detail.empty()) {
            auto* d = vk::makeLabel(detail, 11.5f, vk::kInkMuted);
            d->setLineHeight(1.35f);
            empty->addView(d);
        }
        shopItemsBox_->addView(empty);
    };

    if (shopBusy_ && shopItems_.empty()) {
        addEmpty("LOADING SHOP", "Reading the catalog from the local backend.", "");
        return;
    }
    if (shopItems_.empty()) {
        if (!netConnected() && shopError_ == "Offline — connect the Switch to Wi-Fi") {
            addEmpty("OFFLINE", "No cached shop data yet. Connect the Switch to Wi-Fi and press Refresh to save it.", "");
            return;
        }
        if (!shopError_.empty() || shopLoaded_) {
            const bool unsupported = shopError_.find("not available") != std::string::npos ||
                                     shopError_.find("not provided") != std::string::npos ||
                                     shopError_.find("404") != std::string::npos;
            addEmpty(unsupported ? "SHOP CATALOG NOT PROVIDED" : "SHOP UNAVAILABLE",
                     unsupported ? "This backend does not expose the shop catalog yet."
                                 : (shopError_.empty() ? "The shop catalog is empty." : shopError_),
                     "Expected API on the local backend: GET /api/shop/catalog, GET /api/shop/balance, "
                     "POST /api/shop/purchase, GET /api/locker, GET /api/game-servers (X-API-Key header).");
            return;
        }
        addEmpty("SHOP NOT LOADED", "Press Refresh to load the catalog from the local backend.", "");
        return;
    }

    auto rarityColor = [](const std::string& rarity) -> NVGcolor {
        if (rarity == "uncommon") return vk::kTeal;
        if (rarity == "rare") return vk::kAccent;
        if (rarity == "epic") return vk::kViolet;
        if (rarity == "legendary") return vk::kAmber;
        if (rarity == "mythic") return vk::kGold;
        return vk::kInkMuted;
    };
    auto upperRarity = [](std::string r) {
        for (char& c : r) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        return r.empty() ? std::string("COMMON") : r;
    };
    for (const auto& item : shopItems_) {
        bool owned = item.owned;
        for (const auto& id : shopLocker_) {
            if (id == item.id) {
                owned = true;
                break;
            }
        }
        const NVGcolor rarityAccent = rarityColor(item.rarity);
        auto* card = new vk::Panel(8.0f, false, a::Axis::ROW);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setPadding(8.0f, 12.0f, 8.0f, 14.0f);
        card->setGap(12.0f);
        card->setAccentStrip(rarityAccent, true);
        card->addView(vk::makeIconTile("tag", rarityAccent, 42.0f));
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(1.0f);
        col->addView(vk::makeTitle(item.name, 15.5f, vk::kInk));
        col->addView(vk::makeKicker(upperRarity(item.rarity) + (owned ? " · OWNED" : ""), rarityAccent));
        if (!item.description.empty()) {
            col->addView(vk::makeLabel(item.description, 11.0f, vk::kInkMuted, true));
        }
        card->addView(col);
        card->addView(vk::makeTitle(std::to_string(item.price) + " V-Bucks", 15.0f, vk::kGold));
        auto* buyBtn = new vk::AuroraButton(owned ? "Owned" : "BUY", !owned, "tag", 38.0f);
        buyBtn->setWidth(118.0f);
        buyBtn->registerClickAction([this, item, owned](a::View*) {
            if (owned) {
                cu::notify("Already owned: " + item.name, cu::Toast::Info);
                return true;
            }
            startShopPurchase(item);
            return true;
        });
        card->addView(buyBtn);
        shopItemsBox_->addView(card);
    }
}

void AlkuoneActivity::refreshPlayOptionsPage() {
    if (optionsArgsVal_ != nullptr) {
        std::string extra = trim(config_.customArgs);
        optionsArgsVal_->setText(extra.empty() ? "None" : extra);
    }
    if (optionsVersionVal_ != nullptr) {
        optionsVersionVal_->setText(selectedPatchLabel(config_));
    }
}

void AlkuoneActivity::refreshServersPage() {
    if (serversScanBtn_ != nullptr) {
        serversScanBtn_->setText(scanBusy_ ? "Scanning..." : "Scan");
    }
    if (serversMeta_ != nullptr) {
        if (scanBusy_) {
            serversMeta_->setText("Scanning local servers (" + std::to_string(scanPercent_) + "%)...");
        } else if (!backends_.empty()) {
            serversMeta_->setText("Battle Royale · " + std::to_string(backends_.size()) + " server(s) found");
        } else if (scanDone_) {
            serversMeta_->setText("No server found on the local network");
        } else {
            serversMeta_->setText("Battle Royale · local servers & matchmaking");
        }
    }
    if (gameServersMeta_ != nullptr) {
        if (gameServersBusy_) {
            gameServersMeta_->setText("Fetching game servers...");
        } else if (!netConnected() && gameServersFromCache_ && !gameServers_.empty()) {
            gameServersMeta_->setText("Offline, showing cached data · Updated " + gameServersCacheText_);
        } else if (!gameServersError_.empty()) {
            gameServersMeta_->setText("API: " + gameServersError_);
        } else if (gameServersFetched_) {
            gameServersMeta_->setText(gameServersFromCache_ ? ("Cached · Updated " + gameServersCacheText_) : "API checked");
        } else {
            gameServersMeta_->setText("Not checked");
        }
    }
    if (gameServersRefreshBtn_ != nullptr) {
        gameServersRefreshBtn_->setText(gameServersBusy_ ? "Fetching..." : "Fetch");
    }
    if (serversEmpty_ == nullptr || serversList_ == nullptr || gameServersList_ == nullptr) {
        return;
    }
    if (!scanBusy_ && serversDirty_) {
        serversDirty_ = false;
        if (backends_.empty()) {
            serversEmpty_->setVisibility(a::Visibility::VISIBLE);
            serversList_->setVisibility(a::Visibility::GONE);
            serversList_->clearViews(true);
        } else {
            serversEmpty_->setVisibility(a::Visibility::GONE);
            serversList_->setVisibility(a::Visibility::VISIBLE);
            serversList_->clearViews(true);
            const size_t limit = backends_.size() > 3 ? 3 : backends_.size();
            for (size_t i = 0; i < limit; ++i) {
                serversList_->addView(makeServerCard(backends_[i], false));
            }
        }
    }

    // Local game servers: MCP API list merged with the LAN scan (ports 7777/7778/...).
    std::vector<GameServerInfo> merged = gameServers_;
    for (const auto& b : backends_) {
        if (b.kind != "game" && !b.hasGameServer) {
            continue;
        }
        const int port = b.gamePort > 0 ? b.gamePort : 7777;
        bool found = false;
        for (auto& m : merged) {
            if (m.host == b.ip && m.port == port) {
                m.fromLan = true;
                if (m.version.empty() && !b.fortniteBuild.empty()) {
                    m.version = b.fortniteBuild;
                }
                found = true;
                break;
            }
        }
        if (!found) {
            GameServerInfo gs;
            gs.name = b.kind == "game" ? b.name + " (" + b.ip + ")" : b.name + " game server";
            gs.host = b.ip;
            gs.port = port;
            gs.version = b.fortniteBuild;
            gs.online = true;
            gs.fromLan = true;
            merged.push_back(gs);
        }
    }
    std::string sig = std::string(scanBusy_ ? "s" : "-") + (gameServersBusy_ ? "b" : "-") + gameServersError_ + "|" +
                      std::to_string(merged.size()) + "|" + config_.gameServerHost + ":" + std::to_string(config_.gameServerPort);
    for (const auto& gs : merged) {
        sig += "|" + gs.name + "," + gs.host + "," + std::to_string(gs.port) + "," + gs.version + "," +
               std::to_string(gs.players) + "," + std::to_string(gs.maxPlayers) + "," + (gs.online ? "1" : "0") +
               "," + (gs.fromLan ? "1" : "0");
    }
    if (sig == gameServersSig_) {
        return;
    }
    gameServersSig_ = sig;
    gameServersList_->clearViews(true);
    if (merged.empty()) {
        gameServersList_->addView(vk::makeLabel("No local game server detected. Scan the network or press Fetch.",
                                                12.0f, vk::kInkMuted, true));
        return;
    }
    for (const auto& gs : merged) {
        gameServersList_->addView(makeGameServerCard(gs));
    }
}

void AlkuoneActivity::refreshBackendPage() {
    if (backendCurrentTitle_ != nullptr) {
        backendCurrentTitle_->setText(config_.backendName.empty() ? "Active backend" : config_.backendName);
    }
    if (backendCurrentSub_ != nullptr) {
        backendCurrentSub_->setText(config_.serverIp + ":" + std::to_string(config_.backendPort) +
                                    " · WS/XMPP:" + std::to_string(config_.wsPort));
    }
    if (backendPillHttp_ != nullptr) {
        backendPillHttp_->set(hasReport_ ? (lastReport_.backendReachable ? "HTTP OK" : "HTTP FAIL") : "HTTP ?",
                              hasReport_ ? (lastReport_.backendReachable ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendPillTls_ != nullptr) {
        backendPillTls_->set(hasReport_ ? (lastReport_.proxyReachable ? "TLS 443 OK" : "TLS FAIL") : "TLS 443 ?",
                             hasReport_ ? (lastReport_.proxyReachable ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendPillMcp_ != nullptr) {
        backendPillMcp_->set(hasReport_ ? (lastReport_.mcpOk ? "MCP OK" : "MCP ?") : "MCP ?",
                             hasReport_ ? (lastReport_.mcpOk ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendPillXmpp_ != nullptr) {
        backendPillXmpp_->set(hasReport_ ? (lastReport_.xmppOk ? "XMPP OK" : "XMPP FAIL") : "XMPP ?",
                              hasReport_ ? (lastReport_.xmppOk ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendScanBtn_ != nullptr) {
        backendScanBtn_->setText(scanBusy_ ? "Scanning..." : "Scan network");
    }
    if (backendTestBtn_ != nullptr) {
        backendTestBtn_->setText(mcpBusy_ ? "Testing..." : "Test MCP");
    }
    if (backendMcpLabel_ != nullptr) {
        std::string text;
        NVGcolor color = vk::kInkSoft;
        if (mcpBusy_) {
            text = "MCP API: probing...";
            color = vk::kIce;
        } else if (!mcpOnline_) {
            text = mcpError_.empty() ? "MCP API: not tested" : ("MCP API: " + mcpError_);
            color = mcpError_.empty() ? vk::kInkSoft : vk::kCoral;
        } else {
            text = "MCP API: online · " + std::to_string(mcpLatencyMs_) + " ms";
            if (!mcpVersion_.empty()) {
                text += " · v" + mcpVersion_;
            }
            if (mcpToolsCount_ >= 0) {
                text += " · tools (" + std::to_string(mcpToolsCount_) + "): " + mcpToolsSummary_;
            } else {
                text += " · MCP tools not discovered";
            }
            color = vk::kTeal;
        }
        backendMcpLabel_->setText(text);
        backendMcpLabel_->setTextColor(color);
    }
    refreshSlotsList();
    if (!isEpicMode(config_)) {
        scheduleSlotChecks();
    }
    if (backendProgressCard_ != nullptr) {
        backendProgressCard_->setVisibility(scanBusy_ ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (scanBusy_) {
            if (backendProgressLabel_ != nullptr) {
                backendProgressLabel_->setText("Scanning all backends & game servers · " +
                                               std::to_string(scanPercent_) + "%");
            }
            if (backendBar_ != nullptr) {
                backendBar_->set(static_cast<float>(scanPercent_) / 100.0f);
            }
        }
    }
    if (backendResultsList_ != nullptr) {
        // While scanning, keep the page short: the progress panel replaces the list.
        const a::Visibility want = scanBusy_ ? a::Visibility::GONE : a::Visibility::VISIBLE;
        if (backendResultsList_->getVisibility() != want) {
            backendResultsList_->setVisibility(want);
        }
        if (!scanBusy_ && backendResultsDirty_) {
            backendResultsDirty_ = false;
            backendResultsList_->clearViews(true);
            const size_t limit = backends_.size() > 3 ? 3 : backends_.size();
            for (size_t i = 0; i < limit; ++i) {
                backendResultsList_->addView(makeServerCard(backends_[i], true));
            }
        }
    }
}

void AlkuoneActivity::refreshLogsPage() {
    for (int i = 0; i < 4; ++i) {
        if (logTabBtn_[i] != nullptr) {
            const int f = i == 0 ? -1 : (i - 1);
            logTabBtn_[i]->setPrimary(logSourceFilter_ == f);
        }
    }
    if (logFilterVal_ != nullptr) {
        std::string f = trim(logTextFilter_);
        logFilterVal_->setText(f.empty() ? "Filter lines..." : "Filter: " + f);
    }
    if (logLinesBox_ == nullptr) {
        return;
    }
    auto entries = getLogs(logSourceFilter_, logTextFilter_);
    std::string sig = std::to_string(logSourceFilter_) + "|" + logTextFilter_ + "|" + std::to_string(entries.size());
    if (!entries.empty()) {
        sig += "|" + entries.front().timestamp + "|" + entries.front().message + "|" + entries.back().timestamp + "|" +
               entries.back().message;
    }
    if (sig == logsSig_) {
        return;
    }
    logsSig_ = sig;
    logLinesBox_->clearViews(true);
    if (entries.empty()) {
        logLinesBox_->addView(vk::makeLabel("No matching lines.", 12.5f, vk::kInkMuted, true));
        return;
    }
    for (const auto& e : entries) {
        std::string line = "[" + e.timestamp + "] [" + logSourceName(e.source) + "] " + e.message;
        NVGcolor col = vk::kInkSoft;
        if (e.source == LogSource::BACKEND) {
            col = vk::kIce;
        } else if (e.source == LogSource::PATCHES) {
            col = vk::kTeal;
        }
        logLinesBox_->addView(vk::makeLabel(line, 11.5f, col, true));
    }
}

void AlkuoneActivity::refreshSettingsPage() {
    if (cfgMode_ != nullptr) {
        cfgMode_->setText(isEpicMode(config_) ? "Epic Games account" : "Local account");
    }
    if (cfgVersion_ != nullptr) {
        cfgVersion_->setText(selectedPatchLabel(config_));
    }
    if (cfgEpic_ != nullptr) {
        cfgEpic_->setText(epicAuth_.valid() ? (epicAuth_.displayName.empty() ? std::string("Signed in") : epicAuth_.displayName)
                                            : std::string("Not signed in"));
    }
    if (cfgIp_ != nullptr) {
        cfgIp_->setText(config_.serverIp + (isValidIPv4(config_.serverIp) ? "" : " (invalid)"));
    }
    if (cfgUser_ != nullptr) {
        cfgUser_->setText(effectiveUsername(config_));
    }
    if (cfgPass_ != nullptr) {
        const PlayerProfile* act = findProfile(profiles_, profiles_.activeId);
        if (act != nullptr && act->hasPassword()) {
            cfgPass_->setText(profileSessionId_ == act->id ? "Set · hashed" : "Set · asked at launch");
        } else {
            cfgPass_->setText("(no password)");
        }
    }
    if (cfgSound_ != nullptr) {
        cfgSound_->setText(config_.soundEnabled ? "On" : "Off");
    }
    if (cfgApi_ != nullptr) {
        cfgApi_->setText(config_.localApiEnabled ? "On" : "Off");
    }
    if (cfgApiAddr_ != nullptr) {
        cfgApiAddr_->setText(localApiAddressText());
    }
    if (cfgRepo_ != nullptr) {
        cfgRepo_->setText(trim(config_.otaRepo).empty() ? "Disabled" : trim(config_.otaRepo));
    }
    if (cfgMotion_ != nullptr) {
        cfgMotion_->setText(config_.reduceMotion ? "On" : "Off");
    }
    if (cfgFastest_ != nullptr) {
        cfgFastest_->setText(config_.autoSelectFastest ? "On" : "Off");
    }
    if (cfgTheme_ != nullptr) {
        cfgTheme_->setText(themeIsLight(config_) ? "Light" : "Dark");
    }
    if (cfgText_ != nullptr) {
        cfgText_->setText(textSizeLabel(config_.textSize));
    }
}

void AlkuoneActivity::refreshPatchesPage() {
    const bool epic = isEpicMode(config_);
    if (patchPill_[0] != nullptr) {
        patchPill_[0]->set(status_.fortnite ? "Installed" : "Missing", status_.fortnite ? vk::kTeal : vk::kAmber);
    }
    if (patchPill_[1] != nullptr) {
        if (epic) {
            patchPill_[1]->set(status_.ca ? "Present" : "Removed", status_.ca ? vk::kAmber : vk::kTeal);
        } else {
            patchPill_[1]->set(status_.ca ? "Installed" : "Missing", status_.ca ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchPill_[2] != nullptr) {
        if (epic) {
            patchPill_[2]->set(status_.nifm ? "Present" : "Removed", status_.nifm ? vk::kAmber : vk::kTeal);
        } else {
            patchPill_[2]->set(status_.nifm ? "Installed" : "Missing", status_.nifm ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchPill_[3] != nullptr) {
        if (epic) {
            patchPill_[3]->set(status_.hosts ? "Enabled" : "Removed", status_.hosts ? vk::kAmber : vk::kTeal);
        } else {
            patchPill_[3]->set(status_.hosts ? "Active" : "Inactive", status_.hosts ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchPill_[4] != nullptr) {
        if (epic) {
            patchPill_[4]->set(status_.cmdline ? "Epic" : "At launch", status_.cmdline ? vk::kTeal : vk::kInkMuted);
        } else {
            patchPill_[4]->set(status_.cmdline ? "Configured" : "Missing", status_.cmdline ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchFortniteDetail_ != nullptr) {
        patchFortniteDetail_->setText("Official FortPatcher-NX IPS files · " + selectedPatchLabel(config_));
    }
    if (hostsDetail_ != nullptr) {
        hostsDetail_->setText(epic ? "Removed: Fortnite connects to the official servers"
                                   : "Redirects *.epicgames.com to " + config_.serverIp);
    }
    if (cmdDetail_ != nullptr) {
        cmdDetail_->setText(epic ? "UECommandLine.txt · AUTH_TYPE=exchangecode (Epic account)"
                                 : "UECommandLine.txt · account " + effectiveUsername(config_));
    }
    if (installBtn_ != nullptr) {
        installBtn_->setText(installBusy_ ? "Installing..."
                                          : (epic ? "Prepare Epic mode" : "Install patches & proxy"));
    }
    if (installInfo_ != nullptr) {
        if (installBusy_) {
            installInfo_->setText("Do not close Alkuone during installation.");
            installInfo_->setTextColor(vk::kIce);
        } else if (allInstalled_) {
            installInfo_->setText(epic ? "Epic mode ready: Fortnite patches installed, redirects removed."
                                       : "All patches are installed.");
            installInfo_->setTextColor(vk::kInkMuted);
        } else {
            installInfo_->setText(epic ? "Press Prepare Epic mode to remove the local redirects."
                                       : "Some patches are missing: press Install patches & proxy.");
            installInfo_->setTextColor(vk::kInkMuted);
        }
    }
}

void AlkuoneActivity::refreshEpicPage() {
    const bool valid = epicAuth_.valid();
    if (epicStatusPill_ != nullptr) {
        if (epicBusy_) {
            epicStatusPill_->set(epicDeviceCode_.empty() ? "Signing in..." : "Pending", vk::kIce);
        } else if (valid) {
            epicStatusPill_->set("Signed in", vk::kTeal);
        } else {
            epicStatusPill_->set("Not signed in", vk::kAmber);
        }
    }
    if (epicAccount_ != nullptr) {
        if (valid) {
            epicAccount_->setText("Signed in: " + (epicAuth_.displayName.empty() ? std::string("Epic") : epicAuth_.displayName));
        } else {
            epicAccount_->setText(epicBusy_ ? "Signing in..." : "No account signed in");
        }
    }
    const bool pending = epicBusy_ && !epicDeviceCode_.empty();
    if (epicUrl_ != nullptr) {
        if (!epicUrlText_.empty()) {
            epicUrl_->setText(epicUrlText_);
        } else if (valid) {
            epicUrl_->setText("Account already signed in. Sign in again to switch account.");
        } else {
            epicUrl_->setText("-");
        }
    }
    if (epicCode_ != nullptr) {
        epicCode_->setText(epicUserCode_.empty() ? "" : ("Code to validate: " + epicUserCode_));
    }
    if (epicQrHolder_ != nullptr) {
        const bool showQr = pending && !epicUrlText_.empty();
        const a::Visibility want = showQr ? a::Visibility::VISIBLE : a::Visibility::GONE;
        if (epicQrHolder_->getVisibility() != want) {
            epicQrHolder_->setVisibility(want);
        }
        if (showQr && shownEpicQrUrl_ != epicUrlText_) {
            shownEpicQrUrl_ = epicUrlText_;
            epicQrHolder_->clearViews(true);
            epicQrHolder_->addView(new QrView(epicUrlText_, 150.0f));
        } else if (!showQr && !shownEpicQrUrl_.empty()) {
            shownEpicQrUrl_.clear();
            epicQrHolder_->clearViews(true);
        }
    }
    if (epicHint_ != nullptr) {
        if (!epicError_.empty()) {
            epicHint_->setText("Error: " + epicError_);
            epicHint_->setTextColor(vk::kCoral);
        } else if (pending) {
            epicHint_->setText("Waiting for validation on epicgames.com... The page updates automatically.");
            epicHint_->setTextColor(vk::kIce);
        } else {
            epicHint_->setText("Sign in to Epic from your phone or PC: Alkuone shows a QR code, a link and a code to validate.");
            epicHint_->setTextColor(vk::kInkSoft);
        }
    }
    if (epicLoginBtn_ != nullptr) {
        epicLoginBtn_->setVisibility(epicBusy_ ? a::Visibility::GONE : a::Visibility::VISIBLE);
        epicLoginBtn_->setText(valid ? "Sign in again with Epic" : "Sign in with Epic");
    }
    if (epicLogoutBtn_ != nullptr) {
        epicLogoutBtn_->setVisibility((!epicBusy_ && valid) ? a::Visibility::VISIBLE : a::Visibility::GONE);
    }
}

void AlkuoneActivity::refreshVersionsPage() {
    // The 31 season cards and 123 version buttons are built on first open:
    // nothing of the Versions page costs time at startup.
    if (page_ == PAGE_VERSIONS && !versionsBuilt_) {
        populateVersionsPage();
    }
    if (versionsCurrent_ != nullptr) {
        const std::string installed = installedPatchVersion();
        const std::string installedLabel = installed.empty() ? std::string("none")
                                                            : (installed == "all" ? std::string("All versions") : installed);
        versionsCurrent_->setText("Selected: " + selectedPatchLabel(config_) + " · Installed: " + installedLabel +
                                  " · Latest: " + latestPatchVersion());
    }
    const std::string current = toLower(trim(config_.patchVersion)).empty() ? std::string("all")
                                                                            : toLower(trim(config_.patchVersion));
    for (const auto& entry : versionButtons_) {
        if (entry.second != nullptr) {
            entry.second->setPrimary(entry.first == current);
        }
    }
}

void AlkuoneActivity::refreshOtaPage() {
    const bool configured = !trim(config_.otaRepo).empty();
    if (otaCurrent_ != nullptr) {
        otaCurrent_->setText(std::string("Alkuone ") + kAppVersion);
    }
    if (otaRepoLine_ != nullptr) {
        otaRepoLine_->setText(configured ? "OTA repository: " + trim(config_.otaRepo)
                                         : "No OTA repository configured. Enter owner/repo below.");
    }

    std::string latest = "Latest version: not checked";
    std::string pill   = "Not checked";
    NVGcolor color     = vk::kInkMuted;
    if (otaInstalled_) {
        latest = "Version " + otaInstalledVersion_ + " installed. Restart Alkuone.";
        pill   = "Installed";
        color  = vk::kTeal;
    } else if (otaBusy_ && otaInstalling_) {
        latest = "Downloading update...";
        pill   = "In progress";
        color  = vk::kIce;
    } else if (otaBusy_) {
        latest = "Checking for the latest version...";
        pill   = "Checking";
        color  = vk::kIce;
    } else if (!configured) {
        latest = "Latest version: OTA disabled";
        pill   = "Disabled";
    } else if (!otaChecked_) {
        latest = "Latest version: not checked";
    } else if (!ota_.reachable) {
        latest = "Latest version: check failed";
        pill   = "Offline";
        color  = vk::kAmber;
    } else if (ota_.newer) {
        latest = "Latest version: " + ota_.remoteVersion;
        pill   = "Update available";
        color  = vk::kIris;
    } else {
        latest = "Latest version: " + ota_.remoteVersion;
        pill   = "Up to date";
        color  = vk::kTeal;
    }
    if (otaLatest_ != nullptr) {
        otaLatest_->setText(latest);
    }
    if (otaStatusPill_ != nullptr) {
        otaStatusPill_->set(pill, color);
    }

    if (otaProgressCard_ != nullptr) {
        const bool show = otaBusy_ && otaInstalling_;
        otaProgressCard_->setVisibility(show ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (show) {
            if (otaProgressLabel_ != nullptr) {
                char buf[160];
                std::snprintf(buf, sizeof(buf), "Downloading Alkuone %s · %d%%",
                              ota_.remoteVersion.c_str(), otaPercent_);
                otaProgressLabel_->setText(buf);
            }
            if (otaBar_ != nullptr) {
                otaBar_->set(static_cast<float>(otaPercent_) / 100.0f);
            }
        }
    }

    if (otaNotesCard_ != nullptr) {
        const bool showNotes = otaChecked_ && ota_.reachable && !trim(ota_.notes).empty();
        otaNotesCard_->setVisibility(showNotes ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (showNotes) {
            if (otaNotesTitle_ != nullptr) {
                otaNotesTitle_->setText("RELEASE NOTES · v" + ota_.remoteVersion);
            }
            if (otaNotesLabel_ != nullptr) {
                otaNotesLabel_->setText(plainNotes(ota_.notes, 60, 2400));
            }
        }
    }
    if (otaCheckBtn_ != nullptr) {
        const bool showCheck = !otaBusy_ && !otaInstalled_;
        otaCheckBtn_->setVisibility(showCheck ? a::Visibility::VISIBLE : a::Visibility::GONE);
        otaCheckBtn_->setText(otaChecked_ ? "Check for updates again" : "Check for updates");
    }
    if (otaInstallBtn_ != nullptr) {
        const bool showInstall = !otaBusy_ && !otaInstalled_ && otaChecked_ && configured && ota_.reachable && ota_.newer;
        otaInstallBtn_->setVisibility(showInstall ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (ota_.newer) {
            const bool verifiable = !ota_.downloadUrl.empty() && !ota_.sha256.empty() && ota_.size > 0;
            otaInstallBtn_->setText(verifiable ? ("Update to " + ota_.remoteVersion) : "Release asset not verifiable");
        }
    }
    if (otaRestartBtn_ != nullptr) {
        otaRestartBtn_->setVisibility(otaInstalled_ ? a::Visibility::VISIBLE : a::Visibility::GONE);
    }
}

// ---------------------------------------------------------------------------
// Backend setup (local account)
// ---------------------------------------------------------------------------

bool AlkuoneActivity::setupTarget(std::string& host, int& port) const {
    host.clear();
    port = config_.backendPort > 0 ? config_.backendPort : 3551;
    if (isValidIPv4(config_.serverIp) && config_.serverIp != "127.0.0.1") {
        host = config_.serverIp;
        return true;
    }
    if (!backends_.empty() && !backends_.front().ip.empty()) {
        host = backends_.front().ip;
        if (backends_.front().httpPort > 0) {
            port = backends_.front().httpPort;
        }
        return true;
    }
    return false;
}

void AlkuoneActivity::refreshBackendSetupPage() {
    if (page_ != PAGE_BACKEND_SETUP) {
        return;
    }
    const bool online = netConnected();
    const std::string switchIp = localSwitchIp();
    std::string host;
    int port = 3551;
    const bool have = setupTarget(host, port);
    const std::string addr = have ? host + ":" + std::to_string(port) : "";

    if (setupAddressLabel_ != nullptr) {
        if (have) {
            setupAddressLabel_->setText(addr);
        } else if (!online) {
            setupAddressLabel_->setText("No Wi-Fi on the Switch");
        } else if (scanBusy_) {
            setupAddressLabel_->setText("Searching the local network...");
        } else {
            setupAddressLabel_->setText("Press Test connection to search");
        }
    }
    if (setupSwitchIpLabel_ != nullptr) {
        setupSwitchIpLabel_->setText("This Switch: " + (switchIp.empty() ? std::string("not connected") : switchIp));
    }
    if (setupTestBtn_ != nullptr) {
        setupTestBtn_->setText(setupTestBusy_ ? "Testing..." : "Test connection");
    }
    if (setupStatusPill_ != nullptr && setupStatusLabel_ != nullptr) {
        if (setupTestBusy_) {
            setupStatusPill_->set("Testing...", vk::kIce);
            setupStatusLabel_->setText("Checking " + addr + " ...");
        } else if (!online) {
            setupStatusPill_->set("Offline", vk::kAmber);
            setupStatusLabel_->setText("Connect the Switch to Wi-Fi, then test again.");
        } else if (!have) {
            setupStatusPill_->set("Not tested", vk::kInkMuted);
            setupStatusLabel_->setText(scanBusy_ ? "Scanning the local network for a backend..."
                                                 : "Start the backend on your PC, then press Test connection.");
        } else if (!setupTestedFor_.empty() && setupTestedFor_ == addr) {
            if (setupOk_) {
                setupStatusPill_->set("Online", vk::kTeal);
                setupStatusLabel_->setText((setupName_.empty() ? std::string("Backend") : setupName_) +
                                           " answers in " + std::to_string(setupLatencyMs_) + " ms");
            } else {
                setupStatusPill_->set("Not reachable", vk::kCoral);
                setupStatusLabel_->setText(setupStatusText_.empty() ? ("No answer from " + addr) : setupStatusText_);
            }
        } else {
            setupStatusPill_->set("Ready", vk::kIce);
            setupStatusLabel_->setText("Press Test connection.");
        }
    }

    // Scan automatically when no address is known yet.
    if (online && !have && !scanBusy_ && !scanDone_) {
        startScanBackends();
        return;
    }
    // Live test: runs by itself as soon as an address is available.
    if (online && have && !setupTestBusy_ && setupTestedFor_ != addr) {
        startBackendSetupTest();
    }
}

void AlkuoneActivity::startBackendSetupTest() {
    if (setupTestBusy_) {
        return;
    }
    if (!netConnected()) {
        refreshBackendSetupPage();
        return;
    }
    std::string host;
    int port = 3551;
    if (!setupTarget(host, port)) {
        if (!scanBusy_) {
            startScanBackends();
        }
        refreshBackendSetupPage();
        return;
    }
    setupTestBusy_ = true;
    setupTestedFor_ = host + ":" + std::to_string(port);
    setupOk_ = false;
    refreshBackendSetupPage();

    McpEndpoint ep;
    ep.host = host;
    ep.port = port;
    ep.apiKey = config_.apiKey;
    auto alive = root_->aliveToken();
    a::async([this, alive, ep]() {
        SlotHealth h = mcpProbe(ep, 3);
        a::sync([this, alive, h, ep]() {
            if (alive.expired()) {
                return;
            }
            setupTestBusy_ = false;
            setupOk_ = h.online;
            setupLatencyMs_ = h.latencyMs;
            setupName_ = (h.online && !h.version.empty()) ? ("Backend v" + h.version) : std::string();
            setupStatusText_ = h.online ? std::string() : (h.error.empty() ? std::string("No answer from the backend") : h.error);
            addLog(LogSource::BACKEND, "Setup test " + ep.host + ":" + std::to_string(ep.port) + ": " +
                                           (h.online ? ("online (" + std::to_string(h.latencyMs) + " ms)")
                                                     : ("failed (" + setupStatusText_ + ")")));
            if (h.online) {
                mcpBusy_ = false;
                mcpOnline_ = true;
                mcpLatencyMs_ = h.latencyMs;
                mcpVersion_ = h.version;
                mcpToolsCount_ = h.toolsCount;
                mcpToolsSummary_ = h.toolsSummary;
                mcpError_.clear();
            }
            refreshBackendSetupPage();
        });
    });
}

void AlkuoneActivity::useDetectedBackend() {
    if (isEpicMode(config_)) {
        return;
    }
    std::string host;
    int port = 3551;
    if (!setupTarget(host, port)) {
        if (!netConnected()) {
            cu::error("No connection", "Connect the Switch to Wi-Fi, then test again.");
        } else if (!scanBusy_) {
            startScanBackends();
            cu::notify("Scanning the local network...", cu::Toast::Info);
        }
        return;
    }

    // Prefer the configured address when the scan found it, otherwise the best match.
    BackendInfo chosen;
    bool fromScan = false;
    for (const auto& b : backends_) {
        if (b.ip == host && b.httpPort == port) {
            chosen = b;
            fromScan = true;
            break;
        }
    }
    if (!fromScan) {
        if (!backends_.empty() && !(isValidIPv4(config_.serverIp) && config_.serverIp != "127.0.0.1")) {
            chosen = backends_.front();
        } else {
            chosen.ip = host;
            chosen.name = !setupName_.empty() ? setupName_ : (config_.backendName.empty() ? host : config_.backendName);
            chosen.httpPort = port;
            chosen.wsPort = config_.wsPort > 0 ? config_.wsPort : 80;
            chosen.hasHttp = true;
            chosen.hasMcp = setupOk_;
            chosen.statusText = setupOk_ ? "Online" : "Selected";
            chosen.detail = host + ":" + std::to_string(port) + " · backend setup";
        }
    }
    setupTestedFor_.clear();
    setupOk_ = false;
    selectBackend(chosen);
    refreshBackendSetupPage();
    focusLanding(PAGE_BACKEND_SETUP);
}

// ---------------------------------------------------------------------------
// Key art manager
// ---------------------------------------------------------------------------

void AlkuoneActivity::refreshKeyartPage() {
    if (page_ != PAGE_KEYARTS) {
        return;
    }
    if (!keyartStatsValid_) {
        // Reading the cache checks every JPEG on the SD card: worker thread.
        if (!keyartStatsBusy_ && root_ != nullptr) {
            keyartStatsBusy_ = true;
            auto alive = root_->aliveToken();
            a::async([this, alive]() {
                const ArtworkStats stats = artworkStats();
                a::sync([this, alive, stats]() {
                    if (alive.expired()) {
                        return;
                    }
                    keyartStatsBusy_ = false;
                    keyartStats_ = stats;
                    keyartStatsValid_ = true;
                    refreshKeyartPage();
                });
            });
        }
        if (keyartSummary_ != nullptr) {
            keyartSummary_->setText("Reading key art cache...");
        }
        if (keyartDetail_ != nullptr) {
            keyartDetail_->setText("sdmc:/switch/Alkuone/data/images");
        }
        if (keyartDownloadBtn_ != nullptr) {
            keyartDownloadBtn_->setText(artworkBusy_ ? "Downloading..." : "Download missing");
            keyartDownloadBtn_->setPrimary(false);
        }
        return;
    }
    const ArtworkStats stats = keyartStats_;
    if (keyartSummary_ != nullptr) {
        keyartSummary_->setText(formatBytes(stats.bytes) + " · " + std::to_string(stats.cached) + "/" +
                                 std::to_string(stats.seasons) + " seasons cached");
    }
    if (keyartDetail_ != nullptr) {
        std::string detail = std::to_string(stats.missing) + " missing";
        if (stats.unavailable > 0) {
            detail += " · " + std::to_string(stats.unavailable) + " unavailable (HTTP 404)";
        }
        detail += " · sdmc:/switch/Alkuone/data/images";
        keyartDetail_->setText(detail);
    }
    if (keyartStatePill_ != nullptr) {
        if (artworkBusy_) {
            keyartStatePill_->set("Downloading...", vk::kIce);
        } else if (!netConnected()) {
            keyartStatePill_->set("Offline", vk::kAmber);
        } else if (stats.missing == 0) {
            keyartStatePill_->set("Complete", vk::kTeal);
        } else if (artworkPending_) {
            keyartStatePill_->set("Paused · resumes", vk::kAmber);
        } else {
            keyartStatePill_->set("Incomplete", vk::kGold);
        }
    }
    if (keyartProgressCard_ != nullptr) {
        keyartProgressCard_->setVisibility(artworkBusy_ ? a::Visibility::VISIBLE : a::Visibility::GONE);
    }
    if (keyartProgressLabel_ != nullptr) {
        keyartProgressLabel_->setText("Downloading key art · " + std::to_string(artworkDone_) + "/" +
                                      std::to_string(artworkTotal_) + " seasons · " + std::to_string(artworkPercent_) + "%");
    }
    if (keyartBar_ != nullptr) {
        keyartBar_->set(static_cast<float>(artworkPercent_) / 100.0f);
    }
    if (keyartDownloadBtn_ != nullptr) {
        keyartDownloadBtn_->setText(artworkBusy_ ? "Downloading..." : "Download missing");
        keyartDownloadBtn_->setPrimary(stats.missing > 0 || artworkPending_);
    }
    if (keyartClearBtn_ != nullptr) {
        keyartClearBtn_->setText("Clear cache");
    }
}

void AlkuoneActivity::clearKeyartCache() {
    if (artworkBusy_) {
        cu::notify("Key art download in progress, try again in a moment", cu::Toast::Info);
        return;
    }
    auto alive = root_->aliveToken();
    cu::confirm("Clear the key art cache?\n\n" + std::to_string(artworkStats().cached) +
                    " cached seasons will be downloaded again when needed.",
                "Clear", [this, alive]() {
                    if (alive.expired()) {
                        return;
                    }
                    artworkClearCache();
                    artworkPending_ = false;
                    artworkDone_ = 0;
                    artworkPercent_ = 0;
                    keyartStatsValid_ = false;
                    vk::clearMissingKeyart();
                    vk::releaseKeyartLarge();
                    addLog(LogSource::LAUNCHER, "Key art cache cleared");
                    cu::notify("Key art cache cleared", cu::Toast::Done);
                    refreshPlayPage();
                    refreshVersionsPage();
                    refreshProfilePage();
                    refreshKeyartPage();
                    updateKeyartScene();
                    a::Application::requestRedraw();
                },
                nullptr, true);
}

// ---------------------------------------------------------------------------
// Self check and Repair
// ---------------------------------------------------------------------------

void AlkuoneActivity::openSelfCheck() {
    showPage(PAGE_SELFCHECK);
    focusLanding(PAGE_SELFCHECK);
}

void AlkuoneActivity::openRepair() {
    showPage(PAGE_REPAIR);
    focusLanding(PAGE_REPAIR);
}

void AlkuoneActivity::runSelfCheck() {
    if (selfCheckBusy_ || root_ == nullptr) {
        return;
    }
    selfCheckBusy_ = true;
    selfCheckSig_ = "\x01";
    addLog(LogSource::LAUNCHER, "Self check: started");
    refreshSelfCheckPage();
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    std::thread([this, alive, cfg]() {
        std::vector<selfcheck::CheckResult> results;
        try {
            results = selfcheck::runAll(cfg);
        } catch (...) {
            results.clear();
        }
        if (results.empty()) {
            selfcheck::CheckResult r;
            r.code = "E-INT-01";
            r.title = "Self check";
            r.ok = false;
            r.detail = "The check stopped on an internal error";
            r.action = "Restart Alkuone and run the check again.";
            results.push_back(r);
        }
        a::sync([this, alive, results]() {
            if (alive.expired()) {
                return;
            }
            selfCheckBusy_ = false;
            selfCheckDone_ = true;
            selfCheckResults_ = results;
            int ok = 0;
            int fail = 0;
            int skipped = 0;
            for (const auto& r : results) {
                if (r.ok) {
                    ++ok;
                } else if (r.skipped) {
                    ++skipped;
                } else {
                    ++fail;
                }
                const std::string state = r.ok ? std::string("OK ") : (r.skipped ? std::string("SKIP ") : ("FAIL [" + r.code + "] "));
                addLog(LogSource::LAUNCHER, "[SELFCHECK] " + state + r.title + " · " + r.detail +
                                                 (r.ok || r.skipped ? "" : (" · Do: " + r.action)));
            }
            std::string summary = std::to_string(ok) + " OK, " + std::to_string(fail) + " FAIL";
            if (skipped > 0) {
                summary += ", " + std::to_string(skipped) + " SKIPPED";
            }
            addLog(LogSource::LAUNCHER, "Self check: " + summary);
            selfCheckSig_ = "\x01";
            refreshSelfCheckPage();
            cu::notify("Self check: " + summary, fail == 0 ? cu::Toast::Done : cu::Toast::Info);
            a::Application::requestRedraw();
        });
    }).detach();
}

void AlkuoneActivity::refreshSelfCheckPage() {
    if (page_ != PAGE_SELFCHECK) {
        return;
    }
    if (selfCheckRunBtn_ != nullptr) {
        selfCheckRunBtn_->setText(selfCheckBusy_ ? "Running..." : "Run self check");
    }
    int ok = 0;
    int fail = 0;
    int skipped = 0;
    std::string sig = selfCheckBusy_ ? "b" : "-";
    for (const auto& r : selfCheckResults_) {
        if (r.ok) {
            ++ok;
        } else if (r.skipped) {
            ++skipped;
        } else {
            ++fail;
        }
        sig += "|" + r.code + r.title + r.detail + r.action + (r.ok ? "1" : (r.skipped ? "s" : "0"));
    }
    if (selfCheckSummary_ != nullptr) {
        if (selfCheckBusy_) {
            selfCheckSummary_->setText("Running...");
        } else if (!selfCheckDone_) {
            selfCheckSummary_->setText("Not run yet");
        } else {
            std::string summary = std::to_string(ok) + " OK · " + std::to_string(fail) + " FAIL";
            if (skipped > 0) {
                summary += " · " + std::to_string(skipped) + " SKIPPED";
            }
            selfCheckSummary_->setText(summary);
        }
        selfCheckSummary_->setTextColor(!selfCheckDone_ || selfCheckBusy_ ? vk::kInkMuted : (fail == 0 ? vk::kTeal : vk::kCoral));
    }
    if (selfCheckList_ == nullptr || sig == selfCheckSig_) {
        return;
    }
    selfCheckSig_ = sig;
    selfCheckList_->clearViews(true);
    if (selfCheckBusy_) {
        selfCheckList_->addView(vk::makeLabel("Running the checks... Network checks stop after a short timeout.", 12.5f, vk::kIce));
        return;
    }
    if (!selfCheckDone_) {
        selfCheckList_->addView(vk::makeLabel("Press Run self check to start.", 12.5f, vk::kInkMuted));
        return;
    }
    a::View* firstRow = nullptr;
    for (const auto& r : selfCheckResults_) {
        auto* row = new vk::Panel(8.0f, false, a::Axis::COLUMN);
        row->setAlignItems(a::AlignItems::STRETCH);
        row->setPadding(10.0f, 12.0f, 10.0f, 14.0f);
        row->setGap(4.0f);
        const NVGcolor stateColor = r.ok ? vk::kTeal : (r.skipped ? vk::kIce : vk::kCoral);
        row->setAccentStrip(stateColor, true);
        // Focusable so the list scrolls row by row; A on a FAIL opens Repair.
        row->setAccessibilityRole(a::AccessibilityRole::BUTTON);
        const bool rowFailed = !r.ok && !r.skipped;
        row->registerClickAction([this, rowFailed](a::View*) {
            if (rowFailed) {
                openRepair();
            }
            return true;
        });
        auto* top = new a::Box(a::Axis::ROW);
        top->setAlignItems(a::AlignItems::CENTER);
        top->setGap(10.0f);
        top->addView(vk::makeIconTile(r.ok ? "check" : (r.skipped ? "info" : "alert"), stateColor, 30.0f));
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(1.0f);
        col->addView(vk::makeTitle(r.title, 14.5f, vk::kInk));
        auto* detail = vk::makeLabel(r.detail, 12.0f, vk::kInkSoft);
        detail->setLineHeight(1.3f);
        col->addView(detail);
        top->addView(col);
        top->addView(new vk::StatusPill(r.ok ? "OK" : (r.skipped ? "SKIPPED" : "FAIL"), stateColor));
        row->addView(top);
        if (!r.ok && !r.skipped && !r.action.empty()) {
            auto* act = vk::makeLabel("Do: " + r.action, 12.0f, vk::kGold);
            act->setLineHeight(1.3f);
            row->addView(act);
        }
        selfCheckList_->addView(row);
        if (firstRow == nullptr) {
            firstRow = row;
        }
    }
    if (firstRow != nullptr && page_ == PAGE_SELFCHECK) {
        a::Application::giveFocus(firstRow);
    }
}

void AlkuoneActivity::refreshRepairPage() {
    if (page_ != PAGE_REPAIR) {
        return;
    }
    if (repairStatus_ != nullptr) {
        repairStatus_->setText(repairNote_);
    }
    if (repairAllBtn_ != nullptr) {
        repairAllBtn_->setText("REPAIR EVERYTHING");
    }
}

void AlkuoneActivity::clearCachesNow() {
    const long long appBytes = cache::totalBytes();
    const ArtworkStats art = keyartStatsValid_ ? keyartStats_ : artworkStats();
    keyartStatsValid_ = false;
    cache::clear();
    artworkClearCache();
    vk::clearMissingKeyart();
    vk::releaseKeyartLarge();
    shopItems_.clear();
    shopLoaded_ = false;
    shopBusy_ = false;
    shopFromCache_ = false;
    shopOfflineCache_ = false;
    shopBalance_ = -1;
    shopLockerKnown_ = false;
    shopLocker_.clear();
    shopError_.clear();
    shopNotice_.clear();
    shopCacheText_.clear();
    shopSig_.clear();
    gameServers_.clear();
    gameServersFetched_ = false;
    gameServersFromCache_ = false;
    gameServersCacheText_.clear();
    gameServersError_.clear();
    gameServersSig_.clear();
    bots_ = BotsPresets{};
    botsFetched_ = false;
    botsFromCache_ = false;
    botsCacheText_.clear();
    botsError_.clear();
    botsNotice_.clear();
    botsSig_.clear();
    addLog(LogSource::LAUNCHER, "Repair: caches cleared (" + formatBytes(appBytes) + " app cache, " + formatBytes(art.bytes) +
                                     " key art, " + std::to_string(art.cached) + " seasons)");
}

void AlkuoneActivity::clearAllCaches() {
    auto alive = root_->aliveToken();
    const ArtworkStats art = artworkStats();
    cu::confirm_danger("Clear all caches?\n\n• Offline shop and game server cache: " + formatBytes(cache::totalBytes()) +
                           "\n• Downloaded key art: " + std::to_string(art.cached) + " cached seasons, " + formatBytes(art.bytes) +
                           "\n\nThey are downloaded again when needed.",
                       "Clear", [this, alive]() {
                           if (alive.expired()) {
                               return;
                           }
                           clearCachesNow();
                           artworkPending_ = true;
                           repairNote_ = "Caches cleared. Missing key art downloads again when online.";
                           refreshAll();
                           if (netConnected() && !artworkBusy_) {
                               startArtworkDownload();
                           }
                           cu::notify("Caches cleared", cu::Toast::Done);
                           a::Application::requestRedraw();
                       });
}

void AlkuoneActivity::resetConfigNow() {
    config_ = Config{};
    if (profilesLoaded_) {
        if (PlayerProfile* act = activeProfile(profiles_)) {
            applyProfileToConfig(*act);
        }
    }
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Repair: cannot write config.ini");
        cu::error("Configuration", "Cannot save config.ini on the SD card.");
        return;
    }
    addLog(LogSource::LAUNCHER, "Repair: configuration reset to defaults");
    mcpOnline_ = false;
    mcpError_.clear();
    mcpAutoTried_ = false;
    mcpVersion_.clear();
    mcpToolsCount_ = -1;
    mcpToolsSummary_.clear();
    hasReport_ = false;
    lastReport_ = ConnectionReport{};
    slotHealth_.clear();
    slotChecking_.clear();
    scanDone_ = false;
    backends_.clear();
    ota_ = OtaCheck{};
    otaChecked_ = false;
    otaInstalled_ = false;
    otaInstalledVersion_.clear();
    repairNote_ = "Configuration reset to defaults.";
    applyDisplayPrefs();
    sound::setEnabled(config_.soundEnabled);
    a::Application::setReduceMotion(config_.reduceMotion);
    localapi::setEnabled(config_.localApiEnabled);
    refreshAll();
    refreshOnboarding();
    welcomeVisible_ = false;
    if (welcomeBox_ != nullptr) {
        welcomeBox_->setVisibility(a::Visibility::GONE);
    }
    if (onboardingBox_ != nullptr) {
        onboardingBox_->setVisibility(a::Visibility::VISIBLE);
    }
    if (mainLayout_ != nullptr) {
        mainLayout_->setVisibility(a::Visibility::GONE);
    }
    if (onbSubmitBtn_ != nullptr) {
        a::Application::giveFocus(onbSubmitBtn_);
    }
    auto alive = root_->aliveToken();
    a::sync([this, alive]() {
        if (!alive.expired()) {
            rebuildUi();
        }
    });
    a::Application::requestRedraw();
}

void AlkuoneActivity::resetConfiguration() {
    auto alive = root_->aliveToken();
    cu::confirm_danger("Reset the configuration?\n\n• config.ini goes back to defaults: backend slots, account name, IP address, OTA repository and settings.\n• Installed patches, the Epic sign-in and Fortnite files are kept.\n\nAlkuone shows the first-run setup again.",
                       "Reset", [this, alive]() {
                           if (alive.expired()) {
                               return;
                           }
                           resetConfigNow();
                           cu::notify("Configuration reset: first-run setup", cu::Toast::Done);
                       });
}

void AlkuoneActivity::repairAll() {
    auto alive = root_->aliveToken();
    const ArtworkStats art = artworkStats();
    const std::string body = "Repair everything?\n\n• Reset config.ini to defaults (backend slots, account, IP, OTA repository, settings). The first-run setup runs again.\n• Clear the caches: " +
                             formatBytes(cache::totalBytes()) + " app cache, " + std::to_string(art.cached) + " cached key art seasons (" +
                             formatBytes(art.bytes) + ").\n• Download the missing key art again.\n\nInstalled patches, the Epic sign-in and Fortnite files are kept.";
    cu::confirm_danger(body, "Repair", [this, alive]() {
        if (alive.expired()) {
            return;
        }
        clearCachesNow();
        artworkPending_ = true;
        resetConfigNow();
        if (netConnected() && !artworkBusy_) {
            startArtworkDownload(true);
        }
        addLog(LogSource::LAUNCHER, "Repair: all done (config reset, caches cleared, key art download requested)");
        cu::notify("Repair done: config reset, caches cleared, key art download started", cu::Toast::Done);
        a::Application::requestRedraw();
    });
}

// ---------------------------------------------------------------------------
// First-run backend wizard
// ---------------------------------------------------------------------------

void AlkuoneActivity::openWizard() {
    if (wizardBox_ == nullptr) {
        return;
    }
    wizardVisible_ = true;
    wizardStep_ = 0;
    wizardHost_.clear();
    wizardPort_ = 3551;
    wizardTestBusy_ = false;
    wizardTested_ = false;
    wizardTestOk_ = false;
    wizardLatencyMs_ = 0;
    wizardTestMsg_.clear();
    wizardStatusText_.clear();
    wizardFoundSig_ = "\x01";
    if (onboardingBox_ != nullptr) {
        onboardingBox_->setVisibility(a::Visibility::GONE);
    }
    if (mainLayout_ != nullptr) {
        mainLayout_->setVisibility(a::Visibility::GONE);
    }
    wizardBox_->setVisibility(a::Visibility::VISIBLE);
    addLog(LogSource::LAUNCHER, "Backend wizard opened");
    refreshWizard();
    if (netConnected() && !scanBusy_) {
        startScanBackends();
    }
    if (wizardNextBtn_ != nullptr) {
        a::Application::giveFocus(wizardNextBtn_);
    }
    a::Application::requestRedraw();
}

void AlkuoneActivity::refreshWizard() {
    if (!wizardVisible_ || wizardBox_ == nullptr) {
        return;
    }
    for (int i = 0; i < 3; ++i) {
        if (wizardStepBox_[i] != nullptr) {
            wizardStepBox_[i]->setVisibility(i == wizardStep_ ? a::Visibility::VISIBLE : a::Visibility::GONE);
        }
    }
    static const char* kStepNames[3] = { "CHOOSE THE BACKEND", "TEST THE CONNECTION", "FINISH" };
    if (wizardStepLabel_ != nullptr) {
        const int step = (wizardStep_ < 0 || wizardStep_ > 2) ? 0 : wizardStep_;
        wizardStepLabel_->setText(std::string("STEP ") + std::to_string(step + 1) + " OF 3 · " + kStepNames[step]);
    }
    if (wizardFoundBox_ != nullptr) {
        std::string sig = (scanBusy_ ? "s" : "-") + wizardHost_ + ":" + std::to_string(wizardPort_);
        for (const auto& b : backends_) {
            sig += "|" + b.name + "," + b.ip + ":" + std::to_string(b.httpPort) + ":" + std::to_string(b.wsPort);
        }
        if (sig != wizardFoundSig_) {
            wizardFoundSig_ = sig;
            wizardFoundBox_->clearViews(true);
            if (backends_.empty()) {
                wizardFoundBox_->addView(vk::makeLabel(scanBusy_ ? "Searching the local network..."
                                                                : "No backend found yet. Check Wi-Fi and the PC firewall, press Search the network, or type the address.",
                                                       12.0f, vk::kInkMuted));
            } else {
                for (const auto& b : backends_) {
                    const int port = b.httpPort > 0 ? b.httpPort : (b.gamePort > 0 ? b.gamePort : 3551);
                    const bool sel = b.ip == wizardHost_ && port == wizardPort_;
                    auto* btn = new vk::AuroraButton(b.name + " · " + b.ip + ":" + std::to_string(port) + (sel ? " · selected" : ""), sel,
                                                     "server", 40.0f);
                    btn->setGrow(1.0f);
                    const std::string host = b.ip;
                    const int p = port;
                    btn->registerClickAction([this, host, p](a::View*) {
                        wizardHost_ = host;
                        wizardPort_ = p;
                        wizardTested_ = false;
                        wizardTestOk_ = false;
                        wizardTestMsg_.clear();
                        wizardStatusText_.clear();
                        refreshWizard();
                        return true;
                    });
                    wizardFoundBox_->addView(btn);
                }
            }
        }
    }
    if (wizardFoundHint_ != nullptr) {
        wizardFoundHint_->setText(scanBusy_ ? "Scanning the local network..."
                                            : (backends_.empty() ? "No backend detected yet"
                                                                 : std::to_string(backends_.size()) +
                                                                       " backend(s) detected · pick one or type an address"));
    }
    const bool haveAddr = !wizardHost_.empty();
    const std::string addr = wizardHost_ + ":" + std::to_string(wizardPort_);
    if (wizardNextBtn_ != nullptr) {
        wizardNextBtn_->setPrimary(haveAddr);
    }
    if (wizardAddressLabel_ != nullptr) {
        wizardAddressLabel_->setText(haveAddr ? ("Backend address: " + addr)
                                              : "No backend chosen yet. Go back to step 1 and choose or type an address.");
    }
    if (wizardTestBtn_ != nullptr) {
        wizardTestBtn_->setText(wizardTestBusy_ ? "Testing..." : "Test connection");
    }
    if (wizardTestPill_ != nullptr && wizardTestLabel_ != nullptr) {
        if (wizardTestBusy_) {
            wizardTestPill_->set("Testing...", vk::kIce);
            wizardTestLabel_->setText("Checking " + addr + "...");
        } else if (!haveAddr) {
            wizardTestPill_->set("No address", vk::kInkMuted);
            wizardTestLabel_->setText("Return to step 1 and choose or type a backend.");
        } else if (!wizardTested_) {
            wizardTestPill_->set("Not tested", vk::kInkMuted);
            wizardTestLabel_->setText("Press Test connection to check the backend.");
        } else if (wizardTestOk_) {
            wizardTestPill_->set("Online", vk::kTeal);
            wizardTestLabel_->setText("Backend answers in " + std::to_string(wizardLatencyMs_) + " ms" +
                                      (wizardStatusText_.empty() ? std::string() : " · " + wizardStatusText_));
        } else {
            wizardTestPill_->set("Not reachable", vk::kCoral);
            wizardTestLabel_->setText(wizardTestMsg_.empty() ? ("No answer from " + addr) : wizardTestMsg_);
        }
    }
    if (wizardSummary_ != nullptr) {
        if (!haveAddr) {
            wizardSummary_->setText("No backend selected. Go back to step 1 and choose or type one, or skip for now and configure it later in the Backend page.");
        } else {
            std::string s = "Backend: " + addr;
            if (!wizardTested_) {
                s += " · not tested";
            } else if (wizardTestOk_) {
                s += " · test OK (" + std::to_string(wizardLatencyMs_) + " ms)";
            } else {
                s += " · test failed (" + (wizardTestMsg_.empty() ? std::string("no answer") : wizardTestMsg_) + ")";
            }
            s += "\nThis saves the backend slot in config.ini and selects it. You can edit or add slots later in Backend.";
            wizardSummary_->setText(s);
        }
    }
}

void AlkuoneActivity::startWizardTest() {
    if (wizardTestBusy_) {
        return;
    }
    if (wizardHost_.empty()) {
        cu::notify("Choose or type a backend first", cu::Toast::Info);
        return;
    }
    if (!netConnected()) {
        wizardTested_ = true;
        wizardTestOk_ = false;
        wizardTestMsg_ = "No connection: connect the Switch to Wi-Fi and test again.";
        refreshWizard();
        return;
    }
    wizardTestBusy_ = true;
    wizardTested_ = false;
    wizardTestOk_ = false;
    wizardTestMsg_.clear();
    wizardStatusText_.clear();
    const std::string host = wizardHost_;
    const int port = wizardPort_;
    refreshWizard();
    McpEndpoint ep;
    ep.host = host;
    ep.port = port;
    ep.apiKey = config_.apiKey;
    auto alive = root_->aliveToken();
    a::async([this, alive, ep, host, port]() {
        SlotHealth h = mcpProbe(ep, 3);
        a::sync([this, alive, h, ep, host, port]() {
            if (alive.expired()) {
                return;
            }
            wizardTestBusy_ = false;
            wizardTested_ = true;
            wizardTestOk_ = h.online;
            wizardLatencyMs_ = h.latencyMs;
            wizardTestMsg_ = h.online ? std::string() : (h.error.empty() ? std::string("No answer from the backend") : h.error);
            wizardStatusText_ = (h.online && !h.version.empty()) ? ("backend v" + h.version) : std::string();
            addLog(LogSource::BACKEND, "Wizard test " + ep.host + ":" + std::to_string(ep.port) + ": " +
                                           (h.online ? ("online (" + std::to_string(h.latencyMs) + " ms)")
                                                     : ("failed (" + wizardTestMsg_ + ")")));
            refreshWizard();
            a::Application::requestRedraw();
        });
    });
}

void AlkuoneActivity::finishWizard(bool useBackend) {
    if (!wizardVisible_) {
        return;
    }
    if (useBackend && !wizardHost_.empty()) {
        BackendInfo chosen;
        bool found = false;
        for (const auto& b : backends_) {
            const int port = b.httpPort > 0 ? b.httpPort : (b.gamePort > 0 ? b.gamePort : 3551);
            if (b.ip == wizardHost_ && port == wizardPort_) {
                chosen = b;
                found = true;
                break;
            }
        }
        if (!found) {
            chosen.ip = wizardHost_;
            chosen.name = wizardHost_ == "127.0.0.1" ? std::string("Local backend") : ("Backend " + wizardHost_);
            chosen.httpPort = wizardPort_;
            chosen.wsPort = 80;
            chosen.hasHttp = true;
            chosen.hasMcp = wizardTested_ && wizardTestOk_;
            chosen.statusText = (wizardTested_ && wizardTestOk_) ? std::string("Online") : std::string("Selected");
            chosen.detail = wizardHost_ + ":" + std::to_string(wizardPort_) + " · first-run wizard";
        }
        config_.profileCreated = true;
        selectBackend(chosen);
        addLog(LogSource::LAUNCHER, "Backend wizard: slot saved for " + wizardHost_ + ":" + std::to_string(wizardPort_));
    }
    wizardVisible_ = false;
    if (wizardBox_ != nullptr) {
        wizardBox_->setVisibility(a::Visibility::GONE);
    }
    config_.profileCreated = true;
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Backend wizard: cannot save config.ini");
    }
    if (mainLayout_ != nullptr) {
        mainLayout_->setVisibility(a::Visibility::VISIBLE);
    }
    addLog(LogSource::LAUNCHER, (useBackend && !wizardHost_.empty()) ? "Backend wizard: finished" : "Backend wizard: skipped");
    refreshAll();
    showPage(PAGE_PLAY);
    focusLanding(PAGE_PLAY);
    if (!(useBackend && !wizardHost_.empty())) {
        cu::notify("Backend setup skipped: configure it later in Backend", cu::Toast::Info);
    }
    a::Application::requestRedraw();
}

// ---------------------------------------------------------------------------
// Diagnostics
// ---------------------------------------------------------------------------

void AlkuoneActivity::refreshDiagnosticsPage() {
    if (page_ != PAGE_DIAGNOSTICS) {
        return;
    }
    DiagnosticsSnapshot d = collectDiagnostics();
    d.pages = pageTimesText();
    if (diagVersion_ != nullptr) {
        diagVersion_->setText(d.launcher);
    }
    if (diagFirmware_ != nullptr) {
        diagFirmware_->setText(d.firmware);
    }
    if (diagStorage_ != nullptr) {
        diagStorage_->setText(d.storage);
    }
    if (diagNetwork_ != nullptr) {
        diagNetwork_->setText(d.network);
    }
    if (diagFrame_ != nullptr) {
        diagFrame_->setText(d.frame);
    }
    if (diagNetError_ != nullptr) {
        diagNetError_->setText(d.lastError);
        diagNetError_->setTextColor(d.lastError == "None" ? vk::kInkMuted : vk::kInkSoft);
    }
    if (diagStartup_ != nullptr) {
        diagStartup_->setText(d.startup);
    }
    if (diagPages_ != nullptr) {
        diagPages_->setText(d.pages);
    }
    if (diagMemory_ != nullptr) {
        diagMemory_->setText(d.memory);
    }
    if (diagCache_ != nullptr) {
        diagCache_->setText(d.cache);
    }
}

std::string AlkuoneActivity::pageTimesText() const {
    std::string out;
    int col = 0;
    for (int p = 0; p < kPageCount; ++p) {
        if (!pageOpenSeen_[p]) {
            continue;
        }
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s %.0f/%.0f ms", pageTitles_[p].c_str(), pageOpenMs_[p], pageOpenMaxMs_[p]);
        if (col > 0) {
            out += " · ";
        }
        out += buf;
        if (++col == 3) {
            out += '\n';
            col = 0;
        }
    }
    while (!out.empty() && out.back() == '\n') {
        out.pop_back();
    }
    return out.empty() ? "Open a few pages to measure them." : out;
}

void AlkuoneActivity::exportDiagnostics() {
    if (diagExportBusy_ || root_ == nullptr) {
        return;
    }
    diagExportBusy_ = true;
    const std::string pages = pageTimesText();
    auto alive = root_->aliveToken();
    // Reading the log and writing the export file is done on a worker thread so
    // the page never freezes.
    a::async([this, alive, pages]() {
        DiagnosticsSnapshot d = collectDiagnostics();
        d.pages = pages;
        std::string header;
        header += "Alkuone diagnostic report\n";
        header += "Launcher version: " + d.launcher + "\n";
        header += "Firmware: " + d.firmware + "\n";
        header += "SD card: " + d.storage + "\n";
        header += "Network: " + d.network + "\n";
        header += "Cache: " + d.cache + "\n";
        header += "Startup: " + d.startup + "\n";
        header += "Page open (last/max ms):\n" + d.pages + "\n";
        header += "Memory at rest: " + d.memory + "\n";
        header += "Average frame time: " + d.frame + "\n";
        header += "Last network error: " + d.lastError + "\n";
        const std::string path = joinPath(kAppDir, "alkuone-export.txt");
        const bool ok = exportLog(path, header);
        a::sync([this, alive, ok]() {
            if (alive.expired()) {
                return;
            }
            diagExportBusy_ = false;
            if (!ok) {
                cu::error("Export failed", "Cannot write sdmc:/switch/Alkuone/alkuone-export.txt.");
                return;
            }
            addLog(LogSource::LAUNCHER, "Log exported: alkuone-export.txt");
            if (diagExportNote_ != nullptr) {
                diagExportNote_->setText("Exported to sdmc:/switch/Alkuone/alkuone-export.txt");
                diagExportNote_->setTextColor(vk::kTeal);
            }
            cu::notify("Log exported: alkuone-export.txt", cu::Toast::Done);
        });
    });
}

void AlkuoneActivity::toggleAutoSelectFastest() {
    config_.autoSelectFastest = !config_.autoSelectFastest;
    addLog(LogSource::BACKEND, config_.autoSelectFastest ? "Fastest backend at startup: on" : "Fastest backend at startup: off");
    saveConfig();
}

// ---------------------------------------------------------------------------
// Settings helpers
// ---------------------------------------------------------------------------

void AlkuoneActivity::saveConfig() {
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] config.ini save error");
        cu::error("Configuration", "Cannot save to sdmc:/switch/Alkuone/config.ini.");
        return;
    }
    syncActiveProfileFromConfig();
    syncInstalled();
    addLog(LogSource::LAUNCHER, "Configuration saved");
    refreshAll();
    cu::notify("Configuration saved", cu::Toast::Done);
}

void AlkuoneActivity::setPlayMode(const std::string& mode) {
    if (mode != "local" && mode != "epic") {
        return;
    }
    if (toLower(trim(config_.playMode)) == mode) {
        return;
    }
    config_.playMode = mode;
    addLog(LogSource::LAUNCHER, mode == "epic" ? "Account type: Epic Games account"
                                                 : "Account type: local account");
    bool needReboot = false;
    if (mode == "epic") {
        // Switch to the official servers right away: install Fortnite NSO patches and
        // remove the hosts redirection, the SSL CA bypass and the NIFM patch.
        needReboot = status_.ca || status_.nifm || status_.hosts;
        InstallOutcome out = installEpic(config_, "");
        for (const auto& l : out.log) {
            addLog(LogSource::PATCHES, l);
        }
        if (!out.ok) {
            saveConfig();
            cu::error("Epic mode", joinLines(out.log));
            return;
        }
    } else {
        // Back to local: if local patches were already present, point them to the current server.
        syncInstalled();
    }
    saveConfig();
    if (mode == "epic" && needReboot) {
        cu::notice("globe", cu::Check::Warn, "Epic Games account enabled",
                   "Local redirects removed (hosts, SSL CA, NIFM).\nRestart the console so Fortnite can reach the official Epic servers.");
    } else {
        cu::notify(mode == "epic" ? "Epic Games account enabled" : "Local account enabled", cu::Toast::Done);
    }
}

void AlkuoneActivity::syncInstalled() {
    bool hadHosts = false;
    for (const auto& name : listDir(kHostsDir)) {
        if (!endsWith(toLower(name), ".txt")) {
            continue;
        }
        std::string hostsText;
        if (readFile(joinPath(kHostsDir, name), hostsText) && hostsText.find("# >>> Alkuone") != std::string::npos) {
            hadHosts = true;
            break;
        }
    }
    std::string cmdText;
    bool hadCmd = readFile(kUeCommandLinePath, cmdText) &&
                  (cmdText.find("-AUTH_TYPE=epic") != std::string::npos ||
                   cmdText.find("-AUTH_TYPE=exchangecode") != std::string::npos);
    // A profile with a custom password keeps its password in RAM only: never
    // rewrite UECommandLine.txt with the default password while it is locked.
    const PlayerProfile* actP = profilesLoaded_ ? findProfile(profiles_, profiles_.activeId) : nullptr;
    const bool lockedPassword = actP != nullptr && actP->hasPassword() &&
                                !(profileSessionId_ == actP->id && !profileSessionPassword_.empty());
    std::string err;
    if (hadHosts && !isEpicMode(config_) && !installHosts(config_.serverIp, err)) {
        addLog(LogSource::PATCHES, "Hosts update error: " + err);
        cu::error("Redirect", "Cannot update the hosts file:\n" + err);
    }
    if (hadCmd && !isEpicMode(config_) && lockedPassword) {
        addLog(LogSource::PATCHES, "UECommandLine kept: profile password is asked at launch");
    } else if (hadCmd && !isEpicMode(config_) && !installCommandLine(config_, err)) {
        addLog(LogSource::PATCHES, "UECommandLine update error: " + err);
        cu::error("Command line", "Cannot update UECommandLine.txt:\n" + err);
    }
}

void AlkuoneActivity::editServerIp() {
    auto alive = root_->aliveToken();
    cu::prompt_text("Backend IPv4 address", config_.serverIp, 15, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        value = trim(value);
        if (!isValidIPv4(value)) {
            cu::error("Invalid address", "Enter a valid IPv4 address, for example 192.168.1.50.");
            return;
        }
        config_.serverIp = value;
        hasReport_       = false;
        addLog(LogSource::BACKEND, "Server IP changed: " + value);
        saveConfig();
    });
}

void AlkuoneActivity::editUsername(bool onboarding) {
    auto alive = root_->aliveToken();
    cu::prompt_text("Local account name", config_.username, 32, [this, alive, onboarding](std::string value) {
        if (alive.expired()) {
            return;
        }
        value = trim(value);
        if (value.empty()) {
            return;
        }
        config_.username = value;
        if (onboarding) {
            refreshOnboarding();
        } else {
            addLog(LogSource::LAUNCHER, "Account changed: " + value);
            saveConfig();
        }
    });
}

void AlkuoneActivity::editPassword(bool onboarding) {
    auto alive = root_->aliveToken();
    cu::prompt_text("New password (empty = no password)", "", 64, [this, alive, onboarding](std::string value) {
        if (alive.expired()) {
            return;
        }
        const bool isDefault = value.empty() || value == "Rebooted";
        PlayerProfile* act = activeProfile(profiles_);
        if (act != nullptr) {
            if (isDefault) {
                clearProfilePassword(*act);
                if (profileSessionId_ == act->id) {
                    profileSessionId_.clear();
                    profileSessionPassword_.clear();
                }
                config_.password.clear();
            } else {
                setProfilePassword(*act, value);
                profileSessionId_ = act->id;
                profileSessionPassword_ = value;
                config_.password = value;
            }
            if (!saveProfiles(profiles_)) {
                addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
            }
            profilesSig_.clear();
        } else {
            config_.password = isDefault ? std::string() : value;
        }
        // Never log the password value itself.
        addLog(LogSource::LAUNCHER, (act != nullptr && act->hasPassword()) ? "Profile password set (stored as a hash)"
                                                                           : "Profile password cleared (default)");
        if (onboarding) {
            refreshOnboarding();
        } else {
            saveConfig();
        }
    });
}

void AlkuoneActivity::editCustomArgs() {
    auto alive = root_->aliveToken();
    cu::prompt_text("Extra UE arguments", config_.customArgs, 128, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        config_.customArgs = trim(value);
        addLog(LogSource::PATCHES, "UE arguments changed");
        saveConfig();
    });
}

void AlkuoneActivity::editOtaRepo() {
    auto alive = root_->aliveToken();
    cu::prompt_text("GitHub OTA repository (owner/repo)", config_.otaRepo, 80, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        value = trim(value);
        if (!isValidOtaRepo(value)) {
            cu::error("Invalid repository", "Enter owner/repo, for example paindepic/Alkuyone-Launcher.");
            return;
        }
        config_.otaRepo = value;
        otaChecked_     = false;
        ota_            = OtaCheck{};
        otaInstalled_   = false;
        saveConfig();
    });
}

void AlkuoneActivity::editLogFilter() {
    auto alive = root_->aliveToken();
    cu::prompt_text("Filter logs", logTextFilter_, 40, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        logTextFilter_ = trim(value);
        refreshLogsPage();
    });
}

void AlkuoneActivity::search() {
    openQuickSearch();
}

void AlkuoneActivity::openQuickSearch() {
    if (root_ == nullptr || !config_.profileCreated) {
        return;
    }
    auto alive = root_->aliveToken();
    const int returnPage = page_ != PAGE_SEARCH ? page_ : searchReturnPage_;
    cu::prompt_text("Quick search", searchQuery_, 40, [this, alive, returnPage](std::string value) {
        if (alive.expired()) {
            return;
        }
        searchReturnPage_ = returnPage;
        searchQuery_ = trim(value);
        showPage(PAGE_SEARCH);
        if (firstSearchRow_ != nullptr) {
            a::Application::giveFocus(firstSearchRow_);
        } else if (searchField_ != nullptr) {
            a::Application::giveFocus(searchField_);
        }
    });
}

void AlkuoneActivity::openQuickMenu() {
    if (root_ == nullptr) {
        return;
    }
    const bool epic = isEpicMode(config_);
    const std::string account = epic ? "Epic Games account" : "Local account";
    std::vector<cu::Choice> choices;
    if (config_.profileCreated) {
        choices.emplace_back("Switch account type",
                             [this, epic]() {
                                 setPlayMode(epic ? "local" : "epic");
                                 showPage(PAGE_PLAY);
                                 focusLanding(PAGE_PLAY);
                             },
                             "globe", epic ? "Switch to local" : "Switch to Epic", "ACCOUNT");
        if (!epic) {
            choices.emplace_back("Scan the network",
                                 [this]() {
                                     showPage(PAGE_BACKEND);
                                     startScanBackends();
                                     focusLanding(PAGE_BACKEND);
                                 },
                                 "server", "Backends & servers", "ACCOUNT");
            choices.emplace_back("Backend setup",
                                 [this]() {
                                     showPage(PAGE_BACKEND_SETUP);
                                     focusLanding(PAGE_BACKEND_SETUP);
                                 },
                                 "list", "3 steps to connect", "ACCOUNT");
            choices.emplace_back("Player profiles", [this]() { openProfiles(); }, "users", "Local accounts & stats",
                                 "ACCOUNT");
            choices.emplace_back("Game server",
                                 [this]() {
                                     showPage(PAGE_GAMESERVER);
                                     focusLanding(PAGE_GAMESERVER);
                                 },
                                 "server", "Start, stop, restart", "ACCOUNT");
            choices.emplace_back("Bot presets",
                                 [this]() {
                                     showPage(PAGE_BOTPRESETS);
                                     focusLanding(PAGE_BOTPRESETS);
                                 },
                                 "users", "Difficulty presets", "ACCOUNT");
            choices.emplace_back("Players online",
                                 [this]() {
                                     showPage(PAGE_PLAYERS);
                                     focusLanding(PAGE_PLAYERS);
                                 },
                                 "users", "Backend players & states", "ACCOUNT");
        }
        choices.emplace_back("Screenshots",
                             [this]() {
                                 showPage(PAGE_GALLERY);
                                 focusLanding(PAGE_GALLERY);
                             },
                             "shelf", "Capture & gallery", "SYSTEM");
        choices.emplace_back("Backup & restore",
                             [this]() {
                                 showPage(PAGE_BACKUP);
                                 focusLanding(PAGE_BACKUP);
                             },
                             "save", "Config, profiles, caches", "SYSTEM");
        choices.emplace_back("Check for updates",
                             [this]() {
                                 showPage(PAGE_OTA);
                                 startOtaCheck(true);
                                 focusLanding(PAGE_OTA);
                             },
                             "download", "", "SYSTEM");
        choices.emplace_back("What's new", [this]() { openWhatsNew(); }, "sparkle", std::string("v") + kAppVersion,
                             "SYSTEM");
        choices.emplace_back("Diagnostics",
                             [this]() {
                                 showPage(PAGE_DIAGNOSTICS);
                                 focusLanding(PAGE_DIAGNOSTICS);
                             },
                             "activity", "", "SYSTEM");
        choices.emplace_back("Self check", [this]() { openSelfCheck(); }, "shield", "Test the launcher", "SYSTEM");
        choices.emplace_back("Repair", [this]() { openRepair(); }, "tools", "Reset, key art, caches", "SYSTEM");
        choices.emplace_back("Setup wizard", [this]() { openWizard(); }, "list", "Connect a backend", "SYSTEM");
        choices.emplace_back("Key art manager",
                             [this]() {
                                 showPage(PAGE_KEYARTS);
                                 focusLanding(PAGE_KEYARTS);
                             },
                             "palette", "", "SYSTEM");
        choices.emplace_back("Settings",
                             [this]() {
                                 showPage(PAGE_SETTINGS);
                                 focusLanding(PAGE_SETTINGS);
                             },
                             "settings", "", "SYSTEM");
        choices.emplace_back("Reduced motion",
                             [this]() {
                                 toggleReduceMotion();
                                 refreshSettingsPage();
                             },
                             "wave", "", "SYSTEM")
            .switched(config_.reduceMotion);
    }
    // A non-danger line first: the sheet always has a selectable entry, even on
    // the first-run screen (Restart before Quit).
    choices.emplace_back("Restart Alkuone", [this]() { restartApp(); }, "refresh", "", "SYSTEM");
    choices.emplace_back("Quit Alkuone", []() { a::Application::quit(); }, "stop", "", "SYSTEM",
                         cu::Choice::Tone::DANGER);
    cu::pick_actions("Quick menu", choices, std::string("Alkuone v") + kAppVersion + " · " + account);
}

void AlkuoneActivity::openWhatsNew() {
    if (page_ != PAGE_WHATS_NEW) {
        whatsNewReturnPage_ = page_;
    }
    showPage(PAGE_WHATS_NEW);
    focusLanding(PAGE_WHATS_NEW);
}

void AlkuoneActivity::runQuickAction(int action) {
    switch (action) {
        case 1:
            setPlayMode(isEpicMode(config_) ? "local" : "epic");
            showPage(PAGE_PLAY);
            focusLanding(PAGE_PLAY);
            break;
        case 2:
            showPage(PAGE_BACKEND);
            startScanBackends();
            focusLanding(PAGE_BACKEND);
            break;
        case 3:
            showPage(PAGE_OTA);
            startOtaCheck(true);
            focusLanding(PAGE_OTA);
            break;
        case 4:
            showPage(PAGE_BACKEND);
            startMcpProbe(true);
            focusLanding(PAGE_BACKEND);
            break;
        case 5:
            showPage(PAGE_SHOP);
            startShopRefresh(true);
            focusLanding(PAGE_SHOP);
            break;
        case 6:
            showPage(PAGE_PLAY);
            openWizard();
            break;
        default:
            break;
    }
}

void AlkuoneActivity::contextAction() {
    switch (page_) {
        case PAGE_PLAY:
            showPage(PAGE_PLAY_OPTIONS);
            focusLanding(PAGE_PLAY_OPTIONS);
            break;
        case PAGE_SERVERS:
        case PAGE_BACKEND:
            startScanBackends();
            break;
        case PAGE_BACKEND_SETUP:
            startBackendSetupTest();
            break;
        case PAGE_DIAGNOSTICS:
            exportDiagnostics();
            break;
        case PAGE_SELFCHECK:
            runSelfCheck();
            break;
        case PAGE_REPAIR:
            repairAll();
            break;
        case PAGE_KEYARTS:
            startArtworkDownload(true);
            break;
        case PAGE_BACKUP:
            startBackupExport();
            break;
        case PAGE_SHOP:
            startShopRefresh(true);
            break;
        case PAGE_LOGS:
            editLogFilter();
            break;
        case PAGE_SETTINGS:
        case PAGE_SEARCH:
            openQuickSearch();
            break;
        case PAGE_PLAY_OPTIONS:
            showPage(PAGE_VERSIONS);
            focusLanding(PAGE_VERSIONS);
            break;
        case PAGE_PATCHES:
            if (isEpicMode(config_)) {
                showPage(PAGE_EPIC);
                focusLanding(PAGE_EPIC);
            } else if (!installBusy_) {
                startInstall(true);
            }
            break;
        case PAGE_OTA:
            if (!otaBusy_ && !otaInstalling_) {
                startOtaCheck(true);
            }
            break;
        case PAGE_EPIC:
            if (!epicBusy_ && !epicAuth_.valid()) {
                startEpicLogin();
            } else if (epicAuth_.valid()) {
                cu::notify("Epic account already signed in", cu::Toast::Done);
            }
            break;
        case PAGE_PROFILE:
            editUsername(false);
            break;
        case PAGE_PROFILES:
            createProfileFlow();
            break;
        case PAGE_GAMESERVER:
            startGameServerStatus(true);
            break;
        case PAGE_BOTPRESETS:
            startBotsFetch(true);
            break;
        default:
            break;
    }
}

void AlkuoneActivity::cycleSection(int delta) {
    int current = navIndexForPage(page_);
    if (current < 0) {
        current = 0;
    }
    const bool epic = isEpicMode(config_);
    int nextPage = navPageForIndex(current);
    for (int step = 0; step < kNavCount; ++step) {
        current = (current + delta + kNavCount) % kNavCount;
        nextPage = navPageForIndex(current);
        if (epic && isLocalOnlyPage(nextPage)) {
            continue;
        }
        break;
    }
    if (nextPage == page_) {
        return;
    }
    showPage(nextPage);
    focusLanding(nextPage);
}

void AlkuoneActivity::focusLanding(int page) {
    a::View* target = nullptr;
    const int navIdx = navIndexForPage(page);
    switch (page) {
        case PAGE_PLAY:
            target = launchBtn_;
            break;
        case PAGE_SERVERS:
            target = serversScanBtn_;
            break;
        case PAGE_BACKEND:
            target = backendScanBtn_;
            break;
        case PAGE_BACKEND_SETUP:
            target = setupTestBtn_;
            break;
        case PAGE_DIAGNOSTICS:
            target = diagExportBtn_;
            break;
        case PAGE_KEYARTS:
            target = keyartDownloadBtn_;
            break;
        case PAGE_SELFCHECK:
            target = selfCheckRunBtn_;
            break;
        case PAGE_REPAIR:
            target = repairAllBtn_;
            break;
        case PAGE_PROFILES:
            target = profilesNewBtn_;
            break;
        case PAGE_GAMESERVER:
            target = gsStartBtn_;
            break;
        case PAGE_BOTPRESETS:
            target = botsRefreshBtn_;
            break;
        case PAGE_SHOP:
            target = shopRefreshBtn_;
            break;
        case PAGE_LOGS:
            target = logTabBtn_[0];
            break;
        case PAGE_PATCHES:
            target = installBtn_;
            break;
        case PAGE_OTA:
            if (otaCheckBtn_ != nullptr && otaCheckBtn_->getVisibility() == a::Visibility::VISIBLE) {
                target = otaCheckBtn_;
            } else if (otaInstallBtn_ != nullptr && otaInstallBtn_->getVisibility() == a::Visibility::VISIBLE) {
                target = otaInstallBtn_;
            } else if (otaRestartBtn_ != nullptr && otaRestartBtn_->getVisibility() == a::Visibility::VISIBLE) {
                target = otaRestartBtn_;
            }
            break;
        case PAGE_EPIC:
            if (epicLoginBtn_ != nullptr && epicLoginBtn_->getVisibility() == a::Visibility::VISIBLE) {
                target = epicLoginBtn_;
            }
            break;
        case PAGE_VERSIONS:
            target = versionButtons_.empty() ? nullptr : versionButtons_.front().second;
            break;
        case PAGE_SEARCH:
            target = firstSearchRow_ != nullptr ? firstSearchRow_ : searchField_;
            break;
        case PAGE_BACKUP:
            target = backupExportBtn_;
            break;
        default:
            break;
    }
    if (target != nullptr && target->getVisibility() != a::Visibility::VISIBLE) {
        target = nullptr;
    }
    if (target == nullptr && page >= 0 && page < kPageCount && pageBox_[page] != nullptr) {
        // No explicit landing target: focus the first focusable row of the page
        // so no screen opens with the focus lost.
        target = pageBox_[page]->getDefaultFocus();
    }
    if (target != nullptr) {
        a::Application::giveFocus(target);
    } else if (navIdx >= 0 && navIdx < kNavCount && nav_[navIdx] != nullptr) {
        a::Application::giveFocus(nav_[navIdx]);
    }
}

void AlkuoneActivity::updateHints() {
    if (hintActionLabel_ == nullptr) {
        return;
    }
    const char* hint = "A: select · B: back";
    switch (page_) {
        case PAGE_PLAY:
            hint = "X: options · B: back";
            break;
        case PAGE_SERVERS:
            hint = "X: scan · B: back";
            break;
        case PAGE_BACKEND:
            hint = "X: scan · B: back";
            break;
        case PAGE_SHOP:
            hint = "X: refresh · B: back";
            break;
        case PAGE_LOGS:
            hint = "X: filter · B: back";
            break;
        case PAGE_SETTINGS:
            hint = "X: search · B: back";
            break;
        case PAGE_PLAY_OPTIONS:
            hint = "X: version · B: back";
            break;
        case PAGE_PATCHES:
            hint = "X: install · B: back";
            break;
        case PAGE_OTA:
            hint = "X: update · B: back";
            break;
        case PAGE_PROFILE:
            hint = "X: name · B: back";
            break;
        case PAGE_EPIC:
            hint = "X: sign in · B: back";
            break;
        case PAGE_SEARCH:
            hint = "A: open · X: edit · B: back";
            break;
        case PAGE_BACKEND_SETUP:
            hint = "X: test · B: back";
            break;
        case PAGE_DIAGNOSTICS:
            hint = "X: export · B: back";
            break;
        case PAGE_KEYARTS:
            hint = "X: download · B: back";
            break;
        case PAGE_PROFILES:
            hint = "X: new profile · B: back";
            break;
        case PAGE_GAMESERVER:
            hint = "X: refresh · B: back";
            break;
        case PAGE_BOTPRESETS:
            hint = "X: refresh · B: back";
            break;
        case PAGE_WHATS_NEW:
            hint = "B: back";
            break;
        case PAGE_BACKUP:
            hint = "X: export · B: back";
            break;
        default:
            break;
    }
    hintActionLabel_->setText(hint);
}

void AlkuoneActivity::refreshScanProgress() {
    if (serversScanBtn_ != nullptr) {
        serversScanBtn_->setText("Scanning...");
    }
    if (serversMeta_ != nullptr) {
        serversMeta_->setText("Scanning local servers (" + std::to_string(scanPercent_) + "%)...");
    }
    if (backendScanBtn_ != nullptr) {
        backendScanBtn_->setText("Scanning...");
    }
    if (backendProgressCard_ != nullptr) {
        backendProgressCard_->setVisibility(a::Visibility::VISIBLE);
    }
    if (backendProgressLabel_ != nullptr) {
        backendProgressLabel_->setText("Scanning all backends & game servers · " +
                                       std::to_string(scanPercent_) + "%");
    }
    if (backendBar_ != nullptr) {
        backendBar_->set(static_cast<float>(scanPercent_) / 100.0f);
    }
}

// ---------------------------------------------------------------------------
// Actions: Scan / Select / Test / Install / Restore / Launch / OTA
// ---------------------------------------------------------------------------

void AlkuoneActivity::mergeScanIntoSlots() {
    if (isEpicMode(config_)) {
        return;
    }
    bool changed = false;
    if (slotChecking_.size() != config_.backendSlots.size()) {
        slotChecking_.resize(config_.backendSlots.size(), false);
    }
    if (slotHealth_.size() < config_.backendSlots.size()) {
        slotHealth_.resize(config_.backendSlots.size());
    }
    for (const auto& b : backends_) {
        if (b.httpPort <= 0) {
            continue;
        }
        bool exists = false;
        for (auto& s : config_.backendSlots) {
            if (s.host == b.ip && s.port == b.httpPort) {
                exists = true;
                if (s.name.empty()) {
                    s.name = b.name;
                }
                break;
            }
        }
        if (!exists && config_.backendSlots.size() < 16) {
            BackendSlot s;
            s.name = b.name.empty() ? ("Backend " + b.ip) : b.name;
            s.host = b.ip;
            s.port = b.httpPort;
            s.notes = "Detected on LAN";
            config_.backendSlots.push_back(s);
            slotChecking_.push_back(false);
            slotHealth_.push_back(SlotHealth{});
            changed = true;
        }
    }
    if (slotChecking_.size() != config_.backendSlots.size()) {
        slotChecking_.resize(config_.backendSlots.size(), false);
    }
    if (slotHealth_.size() < config_.backendSlots.size()) {
        slotHealth_.resize(config_.backendSlots.size());
    }
    if (changed) {
        config_.save();
    }
}

void AlkuoneActivity::activateSlot(int index) {
    if (index < 0 || index >= static_cast<int>(config_.backendSlots.size())) {
        return;
    }
    const BackendSlot slot = config_.backendSlots[static_cast<size_t>(index)];
    std::string ip;
    if (!resolveIPv4(slot.host, ip)) {
        cu::error("Backend slot", "Cannot resolve host: " + slot.host);
        return;
    }
    config_.serverIp = ip;
    config_.backendPort = slot.port > 0 ? slot.port : 3551;
    config_.backendName = slot.name;
    config_.apiKey = slot.apiKey;
    hasReport_ = false;
    mcpAutoTried_ = false;
    mcpOnline_ = false;
    mcpError_.clear();
    mcpToolsCount_ = -1;
    mcpToolsSummary_.clear();
    mcpVersion_.clear();
    addLog(LogSource::BACKEND, "Slot activated: " + slot.name + " (" + ip + ":" + std::to_string(config_.backendPort) + ")");
    saveConfig();
    cu::notify("Backend: " + slot.name, cu::Toast::Done);
}

void AlkuoneActivity::setDefaultSlot(int index) {
    if (index < 0 || index >= static_cast<int>(config_.backendSlots.size())) {
        return;
    }
    const BackendSlot slot = config_.backendSlots[static_cast<size_t>(index)];
    std::string ip;
    if (!resolveIPv4(slot.host, ip)) {
        cu::error("Backend slot", "Cannot resolve host: " + slot.host);
        return;
    }
    config_.defaultSlot = index;
    config_.serverIp = ip;
    config_.backendPort = slot.port > 0 ? slot.port : 3551;
    config_.backendName = slot.name;
    config_.apiKey = slot.apiKey;
    hasReport_ = false;
    mcpAutoTried_ = false;
    mcpOnline_ = false;
    mcpError_.clear();
    mcpToolsCount_ = -1;
    mcpToolsSummary_.clear();
    mcpVersion_.clear();
    addLog(LogSource::BACKEND, "Default slot: " + slot.name + " (" + ip + ":" + std::to_string(config_.backendPort) + ")");
    saveConfig();
    cu::notify("Default backend: " + slot.name, cu::Toast::Done);
}

void AlkuoneActivity::addSlotFlow() {
    if (isEpicMode(config_)) {
        return;
    }
    auto alive = root_->aliveToken();
    const std::string defName = "Backend " + std::to_string(config_.backendSlots.size() + 1);
    cu::prompt_text("Slot name", defName, 32, [this, alive](std::string name) {
        if (alive.expired()) {
            return;
        }
        name = trim(name);
        if (name.empty()) {
            return;
        }
        cu::prompt_text("URL or IP (host or host:port)", "192.168.1.50", 80, [this, alive, name](std::string addr) {
            if (alive.expired()) {
                return;
            }
            std::string host;
            int parsedPort = 0;
            if (!parseBackendAddress(addr, host, parsedPort)) {
                cu::error("Invalid address", "Enter an IPv4 address or a host name, for example 192.168.1.50.");
                return;
            }
            cu::prompt_text("Port", parsedPort > 0 ? std::to_string(parsedPort) : "3551", 5,
                            [this, alive, name, host](std::string portStr) {
                if (alive.expired()) {
                    return;
                }
                const int port = std::atoi(trim(portStr).c_str());
                if (port <= 0 || port > 65535) {
                    cu::error("Invalid port", "Enter a port between 1 and 65535.");
                    return;
                }
                cu::prompt_text("API key (- for none)", "-", 96,
                                [this, alive, name, host, port](std::string key) {
                    if (alive.expired()) {
                        return;
                    }
                    key = trim(key);
                    if (key == "-") {
                        key.clear();
                    }
                    cu::prompt_text("Notes (- for none)", "-", 64,
                                    [this, alive, name, host, port, key](std::string notes) {
                        if (alive.expired()) {
                            return;
                        }
                        notes = trim(notes);
                        if (notes == "-") {
                            notes.clear();
                        }
                        if (config_.backendSlots.size() >= 16) {
                            cu::error("Slots full", "Maximum 16 backend slots.");
                            return;
                        }
                        BackendSlot s;
                        s.name = name;
                        s.host = host;
                        s.port = port;
                        s.apiKey = key;
                        s.notes = notes;
                        config_.backendSlots.push_back(s);
                        const int idx = static_cast<int>(config_.backendSlots.size()) - 1;
                        slotChecking_.resize(config_.backendSlots.size(), false);
                        slotHealth_.resize(config_.backendSlots.size());
                        if (config_.defaultSlot < 0) {
                            config_.defaultSlot = idx;
                        }
                        addLog(LogSource::BACKEND, "Slot added: " + name + " (" + host + ":" + std::to_string(port) + ")");
                        saveConfig();
                        startSlotCheck(idx, true);
                        cu::notify("Slot added: " + name, cu::Toast::Done);
                    });
                });
            });
        });
    });
}

void AlkuoneActivity::deleteSlot(int index) {
    if (index < 0 || index >= static_cast<int>(config_.backendSlots.size())) {
        return;
    }
    auto alive = root_->aliveToken();
    const std::string name = config_.backendSlots[static_cast<size_t>(index)].name;
    cu::confirm_danger(
        "Remove this backend slot: " + name + "?",
        "Remove", [this, alive, index, name]() {
            if (alive.expired()) {
                return;
            }
            if (index < 0 || index >= static_cast<int>(config_.backendSlots.size())) {
                return;
            }
            config_.backendSlots.erase(config_.backendSlots.begin() + index);
            if (index < static_cast<int>(slotHealth_.size())) {
                slotHealth_.erase(slotHealth_.begin() + index);
            }
            if (index < static_cast<int>(slotChecking_.size())) {
                slotChecking_.erase(slotChecking_.begin() + index);
            }
            if (config_.defaultSlot == index) {
                config_.defaultSlot = config_.backendSlots.empty() ? -1 : 0;
            } else if (config_.defaultSlot > index) {
                --config_.defaultSlot;
            }
            addLog(LogSource::BACKEND, "Slot removed: " + name);
            saveConfig();
            cu::notify("Slot removed: " + name, cu::Toast::Done);
        });
}

void AlkuoneActivity::startSlotCheck(int index, bool announce) {
    if (index < 0 || index >= static_cast<int>(config_.backendSlots.size())) {
        return;
    }
    if (slotChecking_.size() != config_.backendSlots.size()) {
        slotChecking_.resize(config_.backendSlots.size(), false);
    }
    if (slotChecking_[static_cast<size_t>(index)]) {
        return;
    }
    if (!netConnected()) {
        if (announce) {
            cu::error("No connection", "Connect the Switch to Wi-Fi, then test the slot again.");
        }
        return;
    }
    slotChecking_[static_cast<size_t>(index)] = true;
    if (slotHealth_.size() < config_.backendSlots.size()) {
        slotHealth_.resize(config_.backendSlots.size());
    }
    refreshSlotsList();
    const BackendSlot slot = config_.backendSlots[static_cast<size_t>(index)];
    auto alive = root_->aliveToken();
    a::async([this, alive, slot, index, announce]() {
        SlotHealth h = mcpProbe(slotEndpoint(slot), 4);
        a::sync([this, alive, h, index, announce, slot]() {
            if (alive.expired()) {
                return;
            }
            if (slotChecking_.size() != config_.backendSlots.size()) {
                slotChecking_.resize(config_.backendSlots.size(), false);
            }
            if (index < static_cast<int>(slotChecking_.size())) {
                slotChecking_[static_cast<size_t>(index)] = false;
            }
            if (slotHealth_.size() < config_.backendSlots.size()) {
                slotHealth_.resize(config_.backendSlots.size());
            }
            if (index < static_cast<int>(slotHealth_.size())) {
                slotHealth_[static_cast<size_t>(index)] = h;
            }
            addLog(LogSource::BACKEND, "Slot " + slot.name + ": " +
                                            (h.online ? ("online (" + std::to_string(h.latencyMs) + " ms)")
                                                      : ("offline (" + h.error + ")")));
            refreshBackendPage();
            refreshSlotsList();
            if (announce) {
                if (h.online) {
                    cu::notify(slot.name + ": online" + (h.version.empty() ? "" : " · v" + h.version) + " · " +
                                   std::to_string(h.latencyMs) + " ms",
                               cu::Toast::Done);
                } else {
                    cu::error("Slot offline", slot.name + ": " + (h.error.empty() ? "unreachable" : h.error));
                }
            }
        });
    });
}

void AlkuoneActivity::scheduleSlotChecks() {
    if (config_.backendSlots.empty() || !netConnected()) {
        return;
    }
    if (slotChecking_.size() != config_.backendSlots.size()) {
        slotChecking_.resize(config_.backendSlots.size(), false);
    }
    if (slotHealth_.size() < config_.backendSlots.size()) {
        slotHealth_.resize(config_.backendSlots.size());
    }
    for (bool c : slotChecking_) {
        if (c) {
            return;
        }
    }
    for (size_t i = 0; i < config_.backendSlots.size(); ++i) {
        if (i >= slotHealth_.size() || !slotHealth_[i].tested) {
            startSlotCheck(static_cast<int>(i), false);
            return;
        }
    }
}

void AlkuoneActivity::startSlotBatchCheck(bool pickFastest) {
    if (isEpicMode(config_) || config_.backendSlots.empty() || slotBatchBusy_) {
        return;
    }
    if (!netConnected()) {
        addLog(LogSource::BACKEND, "Slot health check skipped: Switch offline");
        return;
    }
    slotBatchBusy_ = true;
    const auto slots = config_.backendSlots;
    if (slotChecking_.size() != slots.size()) {
        slotChecking_.assign(slots.size(), false);
    }
    if (slotHealth_.size() < slots.size()) {
        slotHealth_.resize(slots.size());
    }
    for (size_t i = 0; i < slots.size(); ++i) {
        slotChecking_[i] = true;
    }
    addLog(LogSource::BACKEND, "Slot health check: " + std::to_string(slots.size()) + " slot(s) in background");
    refreshSlotsList();
    auto alive = root_->aliveToken();
    // Own thread: every slot is probed in parallel (3 s timeout) while the UI stays live.
    std::thread([this, alive, slots, pickFastest]() {
        std::vector<SlotHealth> results(slots.size());
        std::vector<std::thread> workers;
        try {
            workers.reserve(slots.size());
            for (size_t i = 0; i < slots.size(); ++i) {
                workers.emplace_back([&results, &slots, i]() {
                    try {
                        results[i] = mcpProbe(slotEndpoint(slots[i]), 3);
                    } catch (...) {
                        results[i] = SlotHealth{};
                    }
                });
            }
        } catch (...) {
        }
        for (auto& t : workers) {
            if (t.joinable()) {
                t.join();
            }
        }
        a::sync([this, alive, results, slots, pickFastest]() {
            if (alive.expired()) {
                return;
            }
            slotBatchBusy_ = false;
            for (size_t i = 0; i < slotChecking_.size(); ++i) {
                slotChecking_[i] = false;
            }
            if (slotHealth_.size() < slots.size()) {
                slotHealth_.resize(slots.size());
            }
            int best = -1;
            for (size_t i = 0; i < slots.size() && i < slotHealth_.size(); ++i) {
                slotHealth_[i] = results[i];
                addLog(LogSource::BACKEND, "Slot " + slots[i].name + ": " +
                                                (results[i].online ? ("online (" + std::to_string(results[i].latencyMs) + " ms)")
                                                                   : ("offline (" + results[i].error + ")")));
                if (results[i].online && (best < 0 || results[i].latencyMs < results[static_cast<size_t>(best)].latencyMs)) {
                    best = static_cast<int>(i);
                }
            }
            refreshBackendPage();
            refreshSlotsList();
            refreshBackendSetupPage();
            if (!pickFastest || !config_.autoSelectFastest || best < 0) {
                return;
            }
            const BackendSlot& slot = slots[static_cast<size_t>(best)];
            std::string ip;
            if (!resolveIPv4(slot.host, ip)) {
                ip = slot.host;
            }
            const int port = slot.port > 0 ? slot.port : 3551;
            const bool alreadyActive = ip == config_.serverIp && port == config_.backendPort;
            if (alreadyActive) {
                return;
            }
            const int latency = results[static_cast<size_t>(best)].latencyMs;
            config_.defaultSlot = best;
            config_.serverIp = ip;
            config_.backendPort = port;
            config_.backendName = slot.name;
            config_.apiKey = slot.apiKey;
            hasReport_ = false;
            mcpAutoTried_ = false;
            mcpOnline_ = false;
            mcpError_.clear();
            mcpToolsCount_ = -1;
            mcpToolsSummary_.clear();
            mcpVersion_.clear();
            if (!config_.save()) {
                cu::error("Configuration", "Cannot save the selected backend.");
                return;
            }
            syncInstalled();
            addLog(LogSource::BACKEND, "Fastest backend selected: " + slot.name + " (" + ip + ":" +
                                            std::to_string(port) + ", " + std::to_string(latency) + " ms)");
            refreshAll();
            cu::notify("Fastest backend: " + slot.name + " · " + std::to_string(latency) + " ms", cu::Toast::Done);
        });
    }).detach();
}

void AlkuoneActivity::startMcpProbe(bool announce) {
    if (mcpBusy_ || isEpicMode(config_)) {
        return;
    }
    if (!netConnected()) {
        mcpBusy_ = false;
        mcpOnline_ = false;
        mcpError_ = "Offline — connect the Switch to Wi-Fi";
        addLog(LogSource::BACKEND, "MCP probe skipped: Switch offline");
        refreshBackendPage();
        if (announce) {
            cu::error("No connection", "Connect the Switch to Wi-Fi, then test the backend again.");
        }
        return;
    }
    mcpBusy_ = true;
    mcpError_.clear();
    refreshBackendPage();
    const McpEndpoint ep = configEndpoint(config_);
    const std::string activeName = config_.backendName;
    const int activePort = config_.backendPort;
    auto alive = root_->aliveToken();
    a::async([this, alive, ep, announce, activeName, activePort]() {
        SlotHealth h = mcpProbe(ep, 4);
        a::sync([this, alive, h, announce, activeName, activePort, ep]() {
            if (alive.expired()) {
                return;
            }
            mcpBusy_ = false;
            mcpOnline_ = h.online;
            mcpLatencyMs_ = h.latencyMs;
            mcpVersion_ = h.version;
            mcpToolsCount_ = h.toolsCount;
            mcpToolsSummary_ = h.toolsSummary;
            mcpError_ = h.online ? ((h.toolsCount < 0 && !h.error.empty()) ? h.error : "")
                                 : (h.error.empty() ? "Backend unreachable" : h.error);
            for (size_t i = 0; i < config_.backendSlots.size(); ++i) {
                const auto& s = config_.backendSlots[i];
                if (s.port == activePort && (s.host == ep.host || s.name == activeName)) {
                    if (slotHealth_.size() < config_.backendSlots.size()) {
                        slotHealth_.resize(config_.backendSlots.size());
                    }
                    if (i < slotHealth_.size()) {
                        slotHealth_[i] = h;
                    }
                    break;
                }
            }
            addLog(LogSource::BACKEND, h.online
                                           ? ("MCP probe: online, " + std::to_string(h.toolsCount) + " tool(s)")
                                           : ("MCP probe failed: " + mcpError_));
            refreshAll();
            if (announce) {
                if (h.online) {
                    cu::notify("MCP online · " + std::to_string(h.latencyMs) + " ms" +
                                   (h.toolsCount >= 0 ? " · " + std::to_string(h.toolsCount) + " tool(s)" : ""),
                               cu::Toast::Done);
                } else {
                    cu::error("Backend unreachable",
                              mcpError_ + "\nCheck that the backend is running, or scan the network in Backend, then test again.");
                }
            }
        });
    });
}

void AlkuoneActivity::startGameServersFetch(bool announce) {
    if (gameServersBusy_ || isEpicMode(config_)) {
        return;
    }
    if (!netConnected()) {
        gameServersFetched_ = true;
        gameServersError_ = "Offline — connect the Switch to Wi-Fi";
        refreshServersPage();
        if (announce) {
            if (gameServersFromCache_ && !gameServers_.empty()) {
                cu::notify("Offline, showing cached data", cu::Toast::Info);
            } else {
                cu::error("No connection", "Connect the Switch to Wi-Fi, then fetch the game servers again.");
            }
        }
        return;
    }
    gameServersBusy_ = true;
    refreshServersPage();
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    a::async([this, alive, cfg, announce]() {
        std::vector<GameServerInfo> found;
        std::string err;
        const bool ok = mcpGameServers(cfg, found, err);
        a::sync([this, alive, ok, found, err, announce]() {
            if (alive.expired()) {
                return;
            }
            gameServersBusy_ = false;
            gameServersFetched_ = true;
            if (ok) {
                gameServers_ = found;
                gameServersError_.clear();
                gameServersFromCache_ = false;
                addLog(LogSource::BACKEND, "Game servers API: " + std::to_string(found.size()) + " server(s)");
                cache::ServersSnapshot snap;
                snap.updated = static_cast<long long>(std::time(nullptr));
                snap.servers = found;
                if (cache::saveServers(snap)) {
                    addLog(LogSource::LAUNCHER, "Cache: game servers saved");
                } else {
                    addLog(LogSource::LAUNCHER, "[E-CACHE-01] Cache: game servers write error");
                }
            } else {
                gameServersError_ = err;
                addLog(LogSource::BACKEND, "Game servers API unavailable: " + err);
            }
            refreshServersPage();
            if (announce) {
                if (ok) {
                    cu::notify(std::to_string(found.size()) + " game server(s) from the API", cu::Toast::Done);
                } else {
                    cu::error("Game server list unavailable", err + "\nCheck the backend on the PC, then press Fetch to retry.");
                }
            }
        });
    });
}

void AlkuoneActivity::startShopRefresh(bool announce) {
    if (shopBusy_ || isEpicMode(config_)) {
        return;
    }
    if (!netConnected()) {
        shopNotice_.clear();
        if (shopLoaded_ && !shopItems_.empty()) {
            // Keep the last known shop and locker on screen.
            shopFromCache_ = true;
            shopOfflineCache_ = true;
            shopError_.clear();
        } else {
            shopLoaded_ = true;
            shopError_ = "Offline — connect the Switch to Wi-Fi";
        }
        refreshShopPage();
        if (announce) {
            if (shopOfflineCache_) {
                cu::notify("Offline, showing cached data", cu::Toast::Info);
            } else {
                cu::error("No connection", "Connect the Switch to Wi-Fi, then press Refresh.");
            }
        }
        return;
    }
    shopBusy_ = true;
    shopError_.clear();
    shopNotice_.clear();
    refreshShopPage();
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    a::async([this, alive, cfg, announce]() {
        ShopCatalog catalog = mcpShopCatalog(cfg);
        ShopBalance balance = mcpShopBalance(cfg);
        LockerResult locker = mcpLocker(cfg);
        a::sync([this, alive, catalog, balance, locker, announce]() {
            if (alive.expired()) {
                return;
            }
            shopBusy_ = false;
            shopLoaded_ = true;
            if (catalog.ok) {
                shopItems_ = catalog.items;
                shopError_.clear();
                shopFromCache_ = false;
                shopOfflineCache_ = false;
            } else {
                // Keep the last known items visible when a refresh fails.
                shopError_ = catalog.error;
            }
            if (balance.ok) {
                shopBalance_ = balance.vbucks;
            }
            if (locker.ok) {
                shopLockerKnown_ = true;
                shopLocker_ = locker.items;
            }
            for (const auto& id : shopLocker_) {
                for (auto& item : shopItems_) {
                    if (item.id == id) {
                        item.owned = true;
                    }
                }
            }
            if (catalog.ok) {
                saveShopCache();
            }
            addLog(LogSource::BACKEND, catalog.ok ? ("Shop catalog: " + std::to_string(catalog.items.size()) + " item(s)" +
                                                       (balance.ok ? ", balance " + std::to_string(balance.vbucks) + " V-Bucks" : ""))
                                                  : ("Shop catalog unavailable: " + catalog.error));
            refreshShopPage();
            if (announce) {
                if (catalog.ok) {
                    cu::notify("Shop loaded: " + std::to_string(catalog.items.size()) + " item(s)", cu::Toast::Done);
                } else if (catalog.unsupported) {
                    cu::info("This backend does not expose the shop catalog yet.");
                } else {
                    cu::error("Shop unavailable", catalog.error + "\nCheck the backend on the PC, then press Refresh.");
                }
            }
        });
    });
}

void AlkuoneActivity::startShopPurchase(const ShopItem& item) {
    if (shopBusy_ || shopPurchaseBusy_ || isEpicMode(config_)) {
        return;
    }
    if (!netConnected()) {
        cu::error("No connection", "Connect the Switch to Wi-Fi, then try the purchase again.");
        return;
    }
    auto alive = root_->aliveToken();
    cu::confirm_danger(
        "Buy " + item.name + " for " + std::to_string(item.price) + " V-Bucks?\n\nThe V-Bucks balance is refreshed after the purchase.",
        "Buy", [this, alive, item]() {
            if (alive.expired()) {
                return;
            }
            shopPurchaseBusy_ = true;
            shopNotice_.clear();
            refreshShopPage();
            const Config cfg = config_;
            a::async([this, alive, cfg, item]() {
                ShopPurchaseResult res = mcpShopPurchase(cfg, item.id, item.price);
                ShopBalance balance;
                LockerResult locker;
                if (res.status == ShopPurchaseResult::Status::Success ||
                    res.status == ShopPurchaseResult::Status::AlreadyOwned) {
                    balance = mcpShopBalance(cfg);
                    locker = mcpLocker(cfg);
                }
                a::sync([this, alive, res, balance, locker, item]() {
                    if (alive.expired()) {
                        return;
                    }
                    shopPurchaseBusy_ = false;
                    if (res.status == ShopPurchaseResult::Status::Success) {
                        if (res.balance >= 0) {
                            shopBalance_ = res.balance;
                        } else if (balance.ok) {
                            shopBalance_ = balance.vbucks;
                        }
                        if (locker.ok) {
                            shopLockerKnown_ = true;
                            shopLocker_ = locker.items;
                        }
                        bool inLocker = false;
                        for (const auto& id : shopLocker_) {
                            if (id == item.id) {
                                inLocker = true;
                                break;
                            }
                        }
                        if (!inLocker) {
                            shopLocker_.push_back(item.id);
                        }
                        for (auto& it : shopItems_) {
                            if (it.id == item.id) {
                                it.owned = true;
                            }
                        }
                        shopNotice_ = "Purchased: " + item.name;
                        saveShopCache();
                        addLog(LogSource::BACKEND, "Shop purchase: " + item.name + " (" + item.id + ")");
                        refreshShopPage();
                        cu::notice("check", cu::Check::Ok, "Purchase complete", item.name + " added to your locker.");
                    } else if (res.status == ShopPurchaseResult::Status::AlreadyOwned) {
                        if (locker.ok) {
                            shopLockerKnown_ = true;
                            shopLocker_ = locker.items;
                        }
                        for (auto& it : shopItems_) {
                            if (it.id == item.id) {
                                it.owned = true;
                            }
                        }
                        shopNotice_ = "Already owned: " + item.name;
                        saveShopCache();
                        addLog(LogSource::BACKEND, "Shop purchase: already owned " + item.id);
                        refreshShopPage();
                        cu::notice("tag", cu::Check::Info, "Already owned", item.name + " is already in your locker.");
                    } else if (res.status == ShopPurchaseResult::Status::Refused) {
                        shopNotice_ = "Refused: " + item.name + " (" + res.message + ")";
                        addLog(LogSource::BACKEND, "Shop purchase refused: " + item.id + " (" + res.message + ")");
                        refreshShopPage();
                        cu::notice("tag", cu::Check::Warn, "Purchase refused", item.name + ": " + res.message);
                    } else {
                        addLog(LogSource::BACKEND, "Shop purchase failed: " + item.id + " (" + res.message + ")");
                        refreshShopPage();
                        cu::error("Purchase failed", res.message);
                    }
                    focusLanding(PAGE_SHOP);
                });
            });
        });
}

void AlkuoneActivity::startScanBackends() {
    if (scanBusy_) {
        return;
    }
    if (!netConnected()) {
        addLog(LogSource::BACKEND, "[E-NET-01] Scan cancelled: Switch offline");
        cu::error("Network required", "Connect the Switch to the same Wi-Fi network as the PC, then try again.");
        return;
    }
    scanBusy_    = true;
    scanPercent_ = 0;
    addLog(LogSource::BACKEND, "LAN scan started (all backends and game servers)");
    refreshServersPage();
    refreshBackendPage();

    const std::string hint = config_.serverIp;
    const int preferredPort = config_.backendPort;
    auto alive = root_->aliveToken();
    // Own thread: the LAN scan can take a minute and must not hold the shared
    // async worker (page refreshes, probes, OTA check would wait behind it).
    std::thread([this, alive, hint, preferredPort]() {
        auto lastPct = std::make_shared<int>(-1);
        std::vector<BackendInfo> found = scanLocalBackends(hint, [this, alive, lastPct](double frac) {
            int pct = static_cast<int>(frac * 100.0 + 0.5);
            if (pct == *lastPct) {
                return;
            }
            *lastPct = pct;
            a::sync([this, alive, pct]() {
                if (alive.expired()) {
                    return;
                }
                scanPercent_ = pct;
                refreshScanProgress();
            });
        }, preferredPort);
        a::sync([this, alive, found]() {
            if (alive.expired()) {
                return;
            }
            scanBusy_ = false;
            scanDone_ = true;
            backends_ = found;
            serversDirty_ = true;
            backendResultsDirty_ = true;
            mergeScanIntoSlots();
            addLog(LogSource::BACKEND, "Scan done: " + std::to_string(found.size()) + " server(s) found");
            for (const auto& b : found) {
                addLog(LogSource::BACKEND, b.name + " · " + b.detail);
            }
            std::string autoNote;
            if (!found.empty()) {
                // Auto-select the best detected backend when the configured one was not found
                // (for example a backend listeniing on a non-standard port like 5595).
                bool currentFound = false;
                const BackendInfo* best = nullptr;
                for (const auto& b : found) {
                    if (b.ip == config_.serverIp && (b.httpPort == 0 || b.httpPort == config_.backendPort)) {
                        currentFound = true;
                    }
                    if (b.httpPort > 0 && best == nullptr) {
                        best = &b;
                    }
                }
                if (best == nullptr) {
                    best = &found[0];
                }
                if (!currentFound) {
                    config_.serverIp    = best->ip;
                    config_.backendName = best->name;
                    if (best->httpPort > 0) {
                        config_.backendPort = best->httpPort;
                    }
                    if (best->wsPort > 0) {
                        config_.wsPort = best->wsPort;
                    }
                    for (size_t si = 0; si < config_.backendSlots.size(); ++si) {
                        if (config_.backendSlots[si].host == best->ip &&
                            config_.backendSlots[si].port == config_.backendPort) {
                            config_.defaultSlot = static_cast<int>(si);
                            config_.apiKey = config_.backendSlots[si].apiKey;
                            break;
                        }
                    }
                    config_.save();
                    syncInstalled();
                    autoNote = " · auto-selected: " + best->name + " " + best->ip + ":" +
                               std::to_string(config_.backendPort);
                    addLog(LogSource::BACKEND, "Backend auto-selected: " + best->name + " (" + best->ip +
                                                    ":" + std::to_string(config_.backendPort) + ")");
                }
            }
            // Refresh the local game servers from the backend that was just found.
            if (!found.empty() && netConnected()) {
                startGameServersFetch(false);
            }
            refreshAll();
            if (found.empty()) {
                cu::refuse("No backend found. Check Wi-Fi and the PC firewall, then rescan.");
            } else if (!autoNote.empty()) {
                cu::notify(std::to_string(found.size()) + " server(s) found, " + config_.backendName + " selected",
                           cu::Toast::Done);
            } else {
                cu::notify(std::to_string(found.size()) + " server(s) found", cu::Toast::Done);
            }
        });
    }).detach();
}

void AlkuoneActivity::selectBackend(const BackendInfo& info) {
    config_.serverIp    = info.ip;
    config_.backendName = info.name;
    if (info.httpPort > 0) {
        config_.backendPort = info.httpPort;
    } else if (config_.backendPort <= 0) {
        config_.backendPort = 3551;
    }
    if (info.wsPort > 0) {
        config_.wsPort = info.wsPort;
    }
    bool slotFound = false;
    for (size_t i = 0; i < config_.backendSlots.size(); ++i) {
        if (config_.backendSlots[i].host == info.ip && config_.backendSlots[i].port == config_.backendPort) {
            config_.defaultSlot = static_cast<int>(i);
            config_.apiKey = config_.backendSlots[i].apiKey;
            slotFound = true;
            break;
        }
    }
    if (!slotFound && config_.backendSlots.size() < 16) {
        BackendSlot s;
        s.name = info.name.empty() ? info.ip : info.name;
        s.host = info.ip;
        s.port = config_.backendPort;
        s.notes = "Detected on LAN";
        config_.backendSlots.push_back(s);
        slotChecking_.resize(config_.backendSlots.size(), false);
        slotHealth_.resize(config_.backendSlots.size());
        config_.defaultSlot = static_cast<int>(config_.backendSlots.size()) - 1;
        config_.apiKey.clear();
    }
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Cannot save the selected backend in config.ini");
        cu::error("Configuration", "Cannot save the selected backend.");
        return;
    }
    syncInstalled();
    lastReport_                  = ConnectionReport{};
    lastReport_.backendReachable = info.hasHttp || info.hasMcp;
    lastReport_.proxyReachable   = info.hasTlsProxy;
    lastReport_.mcpOk            = info.hasMcp;
    lastReport_.xmppOk           = info.hasXmpp;
    lastReport_.gameServerOk     = info.hasGameServer;
    lastReport_.httpPort         = config_.backendPort;
    lastReport_.wsPort           = config_.wsPort;
    lastReport_.gamePort         = info.gamePort;
    lastReport_.backendName      = info.name;
    lastReport_.fortniteBuild    = info.fortniteBuild;
    hasReport_                   = true;
    addLog(LogSource::BACKEND, "Backend selected: " + info.name + " (" + info.ip + ":" +
                                   std::to_string(config_.backendPort) + ")");
    serversDirty_ = true;
    backendResultsDirty_ = true;
    refreshAll();
    cu::notify(info.name + " selected (" + info.ip + ":" + std::to_string(config_.backendPort) + ")",
               cu::Toast::Done);
}

void AlkuoneActivity::testBackendConnection(const std::string& ip, int httpPort, int wsPort) {
    if (testBusy_) {
        return;
    }
    if (!netConnected()) {
        cu::error("No connection", "Connect the Switch to Wi-Fi, then test the connection again.");
        return;
    }
    testBusy_ = true;
    addLog(LogSource::BACKEND, "XMPP/MCP/TLS test to " + ip);
    refreshBackendPage();
    auto alive = root_->aliveToken();
    a::async([this, alive, ip, httpPort, wsPort]() {
        ConnectionReport rep = verifyBackendConnection(ip, httpPort, wsPort);
        a::sync([this, alive, rep]() {
            if (alive.expired()) {
                return;
            }
            testBusy_   = false;
            lastReport_ = rep;
            hasReport_  = true;
            addLog(LogSource::BACKEND, rep.summary);
            for (const auto& l : rep.lines) {
                addLog(LogSource::BACKEND, l);
            }
            refreshAll();
            cu::notice(rep.backendReachable && rep.proxyReachable ? "check" : "bolt",
                       rep.backendReachable && rep.proxyReachable ? cu::Check::Ok : cu::Check::Warn,
                       rep.summary, joinLines(rep.lines));
        });
    });
}

void AlkuoneActivity::startInstall(bool verifyAfter) {
    if (installBusy_) {
        return;
    }
    installBusy_ = true;

    if (isEpicMode(config_)) {
        // Official Epic mode: install Fortnite NSO patches, remove hosts / CA / NIFM redirections
        // and prepare UECommandLine.txt for the official servers.
        addLog(LogSource::PATCHES, "Preparing Epic mode (Fortnite patches, no local redirect)");
        const bool needReboot = status_.ca || status_.nifm || status_.hosts;
        refreshAll();
        const Config cfg = config_;
        const EpicAuth auth = epicAuth_;
        auto alive = root_->aliveToken();
        a::async([this, alive, cfg, auth, needReboot]() {
            std::string err;
            std::string code;
            if (auth.valid()) {
                code = getEpicExchangeCode(auth, err);
            }
            InstallOutcome out = installEpic(cfg, code);
            a::sync([this, alive, out, err, code, needReboot]() {
                if (alive.expired()) {
                    return;
                }
                installBusy_ = false;
                for (const auto& l : out.log) {
                    addLog(LogSource::PATCHES, l);
                }
                if (code.empty() && !err.empty()) {
                    addLog(LogSource::BACKEND, "Epic: " + err);
                }
                refreshAll();
                if (!out.ok) {
                    cu::error("Preparation failed", joinLines(out.log));
                    return;
                }
                std::string rebootNote = needReboot
                                             ? "\nRestart the console to unload the local redirects."
                                             : "";
                if (code.empty()) {
                    cu::notice("globe", cu::Check::Warn, "Epic mode ready",
                               "Local redirects removed and Fortnite patches installed." + rebootNote +
                                   "\nSign in to your Epic account to play on the official servers.");
                    showPage(PAGE_EPIC);
                } else if (needReboot) {
                    cu::notice("globe", cu::Check::Warn, "Epic mode ready",
                               "Fortnite patches installed and redirects removed." + rebootNote);
                } else {
                    cu::notice("check", cu::Check::Ok, "Epic mode ready",
                               "Fortnite will connect to the official Epic servers.");
                }
            });
        });
        return;
    }

    addLog(LogSource::PATCHES, "Installing FortPatcher-NX patches, SSL CA, NIFM, hosts & UECommandLine");
    refreshPlayPage();
    refreshPatchesPage();

    const Config cfg = config_;
    auto alive = root_->aliveToken();
    a::async([this, alive, cfg, verifyAfter]() {
        InstallOutcome out = installAll(cfg);
        ConnectionReport rep;
        if (out.ok && verifyAfter && netConnected() && isValidIPv4(cfg.serverIp)) {
            rep = verifyBackendConnection(cfg.serverIp, cfg.backendPort, cfg.wsPort);
        }
        a::sync([this, alive, out, rep, verifyAfter]() {
            if (alive.expired()) {
                return;
            }
            installBusy_ = false;
            for (const auto& l : out.log) {
                addLog(LogSource::PATCHES, l);
            }
            if (verifyAfter && !rep.lines.empty()) {
                lastReport_ = rep;
                hasReport_  = true;
                addLog(LogSource::BACKEND, rep.summary);
            }
            refreshAll();
            if (out.ok) {
                std::string msg = "Fortnite patches, SSL CA, NIFM, hosts and UECommandLine installed.\n"
                                  "Restart the console to enable the patches.";
                if (!rep.lines.empty()) {
                    msg += "\n\n" + joinLines(rep.lines);
                }
                cu::notice("check", cu::Check::Ok, "Patches & proxy installed", msg);
            } else {
                cu::error("Installation failed", joinLines(out.log));
            }
        });
    });
}

void AlkuoneActivity::startRestore() {
    auto alive = root_->aliveToken();
    cu::confirm_danger(
        "This removes the Alkuone patches (Fortnite, SSL, NIFM), the hosts redirect and restores the "
        "original UECommandLine.txt.\n\nNo game data is touched.",
        "Reset", [this, alive]() {
            if (alive.expired()) {
                return;
            }
            std::vector<std::string> log = restoreAll();
            for (const auto& l : log) {
                addLog(LogSource::PATCHES, l);
            }
            refreshAll();
            cu::notice("restore", cu::Check::Ok, "Original files restored",
                       joinLines(log) + "\nRestart the console to unload the patches.");
        });
}

void AlkuoneActivity::refreshLaunchUi() {
    launchRunningFlag_.store(launchRunning_);
    if (launchBtn_ != nullptr) {
        launchBtn_->setText(launchRunning_ ? "Launching..." : "PLAY");
    }
    if (launchProgCard_ != nullptr) {
        launchProgCard_->setVisibility(launchRunning_ ? a::Visibility::VISIBLE : a::Visibility::GONE);
    }
    if (launchBar_ != nullptr) {
        launchBar_->set(std::clamp(launchProgress_, 0.0f, 1.0f));
    }
    if (launchStepLabel_ != nullptr) {
        launchStepLabel_->setText(launchStepName_.empty() ? std::string("Preparing...") : launchStepName_);
    }
    if (launchCancelBtn_ != nullptr) {
        const bool cancelling = launchCancel_ && launchCancel_->load();
        launchCancelBtn_->setText(cancelling ? "Cancelling..." : "Cancel");
    }
    if (launchErrorCard_ != nullptr) {
        const bool show = !launchRunning_ && !launchErrorStep_.empty();
        launchErrorCard_->setVisibility(show ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (show && launchErrorLabel_ != nullptr) {
            launchErrorLabel_->setText(launchErrorStep_ + " failed. " + launchErrorHint_);
        }
    }
    publishLocalApiState();
    a::Application::requestRedraw();
}

void AlkuoneActivity::cancelLaunch() {
    if (!launchRunning_ || !launchCancel_) {
        return;
    }
    if (!launchCancel_->load()) {
        launchCancel_->store(true);
        launchStepName_ = "Cancelling...";
        addLog(LogSource::LAUNCHER, "Launch sequence cancelled by the user");
        refreshLaunchUi();
    }
}

void AlkuoneActivity::resetLaunchSequence() {
    launchRunning_ = false;
    installBusy_ = false;
    launchStepName_.clear();
    launchProgress_ = 0.0f;
    launchCancel_.reset();
    refreshLaunchUi();
}

void AlkuoneActivity::failLaunchStep(const std::string& step, const std::string& hint) {
    launchRunning_ = false;
    installBusy_ = false;
    launchStepName_.clear();
    launchProgress_ = 0.0f;
    launchCancel_.reset();
    launchErrorStep_ = step;
    launchErrorHint_ = hint.empty() ? std::string("Check the settings, then press PLAY to try again.") : hint;
    addLog(LogSource::LAUNCHER, "Launch failed at step '" + step + "': " + launchErrorHint_);
    refreshAll();
    cu::error("Cannot launch", step + " failed.\n" + launchErrorHint_);
}

void AlkuoneActivity::startLaunch() {
    if (installBusy_ || launchRunning_) {
        return;
    }
    launchErrorStep_.clear();
    launchErrorHint_.clear();

    const bool epic = isEpicMode(config_);
    if (epic) {
        // Step 1 for Epic mode: the Epic account must be signed in with Internet.
        if (!epicAuth_.valid()) {
            failLaunchStep("Checking profile",
                           "No Epic account signed in. Open Epic Games account and sign in to play on the official servers.");
            return;
        }
        if (!netConnected()) {
            failLaunchStep("Checking profile",
                           "Epic mode needs Internet to sign in. Connect Wi-Fi or switch to the local account.");
            return;
        }
    } else {
        PlayerProfile* act = profilesLoaded_ ? activeProfile(profiles_) : nullptr;
        if (act == nullptr) {
            failLaunchStep("Checking profile", "No local profile selected. Open Player profiles and create one.");
            return;
        }
        if (!isValidIPv4(config_.serverIp)) {
            failLaunchStep("Checking profile",
                           "The server address is invalid. Open Settings and enter the backend IPv4 address.");
            return;
        }
        // Step 1 for local mode: the profile and its password. A custom password
        // is only asked here when it is needed for the launch; it stays in RAM.
        if (act->hasPassword() && !(profileSessionId_ == act->id && !profileSessionPassword_.empty())) {
            auto alive = root_->aliveToken();
            const std::string promptId = act->id;
            const std::string promptName = act->name;
            cu::prompt_text("Password for " + promptName, "", 64, [this, alive, promptId, promptName](std::string value) {
                if (alive.expired()) {
                    return;
                }
                if (value.empty()) {
                    resetLaunchSequence();
                    return;
                }
                profileSessionId_ = promptId;
                profileSessionPassword_ = value;
                if (PlayerProfile* cur = activeProfile(profiles_); cur != nullptr && cur->id == promptId) {
                    config_.password = value;
                }
                addLog(LogSource::LAUNCHER, "Profile password entered for " + promptName + " (RAM only, not logged)");
                refreshProfilePage();
                refreshSettingsPage();
                refreshPlayPage();
                startLaunch();
            });
            return;
        }
        config_.password = (act->hasPassword() && profileSessionId_ == act->id) ? profileSessionPassword_ : std::string();
    }

    std::vector<std::string> steps;
    steps.push_back("Checking profile");
    if (epic) {
        steps.push_back("Epic sign-in");
    } else {
        steps.push_back("Patches");
        if (config_.autoStartGameServer) {
            steps.push_back("Game server");
        }
    }
    steps.push_back("Launching Fortnite");
    const int total = static_cast<int>(steps.size());

    launchRunning_ = true;
    installBusy_ = true;
    launchCancel_ = std::make_shared<std::atomic<bool>>(false);
    launchStepName_ = steps[0];
    launchProgress_ = 0.0f;
    addLog(LogSource::LAUNCHER, epic ? "One-button launch: Epic account" : "One-button launch: local account");
    refreshAll();
    refreshLaunchUi();

    const Config cfg = config_;
    const EpicAuth auth = epicAuth_;
    const bool needReboot = status_.ca || status_.nifm || status_.hosts;
    auto cancel = launchCancel_;
    auto alive = root_->aliveToken();
    std::thread([this, alive, cfg, auth, cancel, steps, total, epic, needReboot]() {
        const auto fail = [&](int index, const std::string& hint) {
            const std::string step = steps[static_cast<size_t>(index)];
            a::sync([this, alive, step, hint]() {
                if (alive.expired()) {
                    return;
                }
                failLaunchStep(step, hint);
            });
        };
        const auto post = [&](int index, float frac, const std::string& text) {
            a::sync([this, alive, index, total, frac, text]() {
                if (alive.expired()) {
                    return;
                }
                launchStepName_ = text;
                launchProgress_ = (static_cast<float>(index) + frac) / static_cast<float>(total);
                refreshLaunchUi();
            });
        };
        const auto cancelled = [&]() {
            a::sync([this, alive]() {
                if (alive.expired()) {
                    return;
                }
                resetLaunchSequence();
                cu::notify("Launch cancelled", cu::Toast::Info);
            });
        };

        int idx = 1;
        if (epic) {
            post(idx, 0.0f, "Epic sign-in · requesting exchange code");
            std::string err;
            const std::string code = getEpicExchangeCode(auth, err);
            if (cancel->load()) {
                cancelled();
                return;
            }
            if (code.empty()) {
                fail(idx, "Epic sign-in failed (" + (err.empty() ? std::string("code unavailable") : err) +
                              "). Open Epic Games account and sign in again.");
                return;
            }
            post(idx, 0.5f, "Epic sign-in · writing command line");
            const InstallOutcome out = installEpic(cfg, code);
            a::sync([this, alive, out]() {
                if (alive.expired()) {
                    return;
                }
                for (const auto& l : out.log) {
                    addLog(LogSource::PATCHES, l);
                }
            });
            if (!out.ok) {
                fail(idx, "Epic sign-in or patch setup failed.\n" + joinLines(out.log));
                return;
            }
            if (needReboot) {
                a::sync([this, alive]() {
                    if (alive.expired()) {
                        return;
                    }
                    resetLaunchSequence();
                    refreshAll();
                    cu::notice("globe", cu::Check::Warn, "Restart required",
                               "Local redirects removed and Epic account ready.\nRestart the console, then open Alkuone and press PLAY to join the official Epic servers.");
                });
                return;
            }
            if (cancel->load()) {
                cancelled();
                return;
            }
            post(idx, 1.0f, "Epic sign-in · ready");
            idx++;
        } else {
            post(idx, 0.0f, "Patches · checking");
            const PatchStatus st = checkStatus(cfg);
            if (cancel->load()) {
                cancelled();
                return;
            }
            if (!(st.fortnite && st.ca && st.nifm && st.hosts && st.cmdline)) {
                post(idx, 0.4f, "Patches · installing");
                const InstallOutcome out = installAll(cfg);
                const std::vector<std::string> logs = out.log;
                if (!out.ok) {
                    fail(idx, "Patch installation failed.\n" + joinLines(logs) +
                                  "\nOpen Patches & proxy, then press Install patches & proxy.");
                    return;
                }
                a::sync([this, alive, logs]() {
                    if (alive.expired()) {
                        return;
                    }
                    for (const auto& l : logs) {
                        addLog(LogSource::PATCHES, l);
                    }
                });
            }
            if (cancel->load()) {
                cancelled();
                return;
            }
            post(idx, 1.0f, "Patches · ready");
            idx++;
            if (cfg.autoStartGameServer) {
                post(idx, 0.0f, "Game server · starting");
                const int port = cfg.localServerPort > 0 ? cfg.localServerPort : 7777;
                GameServerAction res = mcpGameServerAction(cfg, "start", port, 2);
                if (cancel->load()) {
                    cancelled();
                    return;
                }
                if (!res.ok && !res.unsupported) {
                    const GameServerStatus stat = mcpGameServerStatus(cfg);
                    if (stat.ok && stat.state == "online") {
                        res.ok = true;
                    } else if (res.error.empty() && !stat.error.empty()) {
                        res.error = stat.error;
                    }
                }
                if (cancel->load()) {
                    cancelled();
                    return;
                }
                if (!res.ok) {
                    if (res.unsupported) {
                        fail(idx, "This backend does not provide game server control.\nOpen Game server and turn Start with Play off, or update the backend.");
                    } else {
                        fail(idx, "Cannot start the local game server on port " + std::to_string(port) +
                                      (res.error.empty() ? std::string() : ": " + res.error) +
                                      ".\nOpen Game server and press Start server, or turn Start with Play off.");
                    }
                    return;
                }
                a::sync([this, alive]() {
                    if (!alive.expired()) {
                        addLog(LogSource::BACKEND, "Game server: start requested by PLAY");
                    }
                });
                post(idx, 1.0f, "Game server · ready");
                idx++;
            }
        }

        if (cancel->load()) {
            cancelled();
            return;
        }
        post(total - 1, 1.0f, "Launching Fortnite");
        a::sync([this, alive, cancel]() {
            if (alive.expired()) {
                return;
            }
            if (cancel->load()) {
                resetLaunchSequence();
                cu::notify("Launch cancelled", cu::Toast::Info);
                return;
            }
            auto alive2 = root_->aliveToken();
            a::delay(220, [this, alive2, cancel]() {
                if (alive2.expired()) {
                    return;
                }
                if (cancel->load()) {
                    resetLaunchSequence();
                    cu::notify("Launch cancelled", cu::Toast::Info);
                    return;
                }
                const bool epicMode = isEpicMode(config_);
                if (!epicMode) {
                    bumpActiveProfileLaunch();
                }
                addLog(LogSource::LAUNCHER, "Launching Fortnite (010025400AECE000)");
                const Result rc = launchFortnite();
                if (R_FAILED(rc)) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned>(rc));
                    failLaunchStep("Launching Fortnite",
                                   std::string("The console refused the launch (") + buf +
                                       "). Try full memory mode: hold R while launching hbmenu.");
                    return;
                }
                launchRunning_ = false;
                installBusy_ = false;
                launchStepName_.clear();
                launchProgress_ = 0.0f;
                launchCancel_.reset();
                refreshAll();
            });
        });
    }).detach();
}

void AlkuoneActivity::startEpicLogin() {
    if (epicBusy_) {
        return;
    }
    if (!netConnected()) {
        cu::error("Epic sign-in", "Connect the Switch to the Internet, then try again.");
        return;
    }
    epicBusy_ = true;
    epicError_.clear();
    epicDeviceCode_.clear();
    epicUrlText_.clear();
    epicUserCode_.clear();
    addLog(LogSource::BACKEND, "Epic sign-in: requesting device code");
    refreshAll();

    auto alive = root_->aliveToken();
    // Own thread: the device-code polling loop waits up to 5 minutes; it must
    // not block the shared async worker for the other background tasks.
    std::thread([this, alive]() {
        EpicDeviceCode dc = startEpicDeviceAuth();
        a::sync([this, alive, dc]() {
            if (alive.expired()) {
                return;
            }
            if (!dc.ok) {
                epicBusy_ = false;
                epicDeviceCode_.clear();
                epicUrlText_.clear();
                epicUserCode_.clear();
                epicError_ = dc.error.empty() ? std::string("Epic sign-in failed") : dc.error;
                addLog(LogSource::BACKEND, "Epic: " + epicError_);
                refreshAll();
                cu::error("Epic sign-in", epicError_);
                return;
            }
            epicDeviceCode_ = dc.deviceCode;
            epicUrlText_ = dc.verificationUri;
            epicUserCode_ = dc.userCode;
            refreshAll();
            cu::notice("globe", cu::Check::Info, "Epic Games sign-in",
                       "Scan the QR code or open this link on your phone or PC:\n" + dc.verificationUri +
                           (dc.userCode.empty() ? "" : "\nCode: " + dc.userCode));
        });
        if (!dc.ok) {
            return;
        }
        EpicAuth auth;
        bool done = false;
        bool failed = false;
        std::string failMsg;
        for (int i = 0; i < 150 && !done; ++i) {
            bool pending = false;
            std::string err;
            if (pollEpicDeviceAuth(dc.deviceCode, auth, pending, err)) {
                done = true;
                break;
            }
            if (!pending) {
                failed = true;
                failMsg = err.empty() ? std::string("Epic sign-in failed") : err;
                break;
            }
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }
        if (done) {
            a::sync([this, alive, auth]() {
                if (alive.expired()) {
                    return;
                }
                epicBusy_ = false;
                epicDeviceCode_.clear();
                epicUrlText_.clear();
                epicUserCode_.clear();
                epicError_.clear();
                epicAuth_ = auth;
                saveEpicAuth(auth);
                const std::string name = auth.displayName.empty() ? std::string("Epic") : auth.displayName;
                addLog(LogSource::BACKEND, "Epic account signed in: " + name);
                refreshAll();
                cu::notify("Epic account signed in: " + name, cu::Toast::Done);
            });
        } else {
            const std::string msg = failed ? failMsg : std::string("timed out. Start sign-in again.");
            a::sync([this, alive, msg]() {
                if (alive.expired()) {
                    return;
                }
                epicBusy_ = false;
                epicDeviceCode_.clear();
                epicUrlText_.clear();
                epicUserCode_.clear();
                epicError_ = msg;
                addLog(LogSource::BACKEND, "Epic: " + msg);
                refreshAll();
                cu::error("Epic sign-in", msg);
            });
        }
    }).detach();
}

void AlkuoneActivity::startEpicLogout() {
    auto alive = root_->aliveToken();
    cu::confirm_danger(
        "Sign out of the Epic Games account?\n\nYou will need to validate a new code to play on the official servers again.",
        "Sign out", [this, alive]() {
            if (alive.expired()) {
                return;
            }
            clearEpicAuth();
            epicAuth_ = EpicAuth{};
            epicDeviceCode_.clear();
            epicUrlText_.clear();
            epicUserCode_.clear();
            epicError_.clear();
            addLog(LogSource::BACKEND, "Epic account signed out");
            refreshAll();
            cu::notify("Epic account signed out", cu::Toast::Done);
        });
}

void AlkuoneActivity::startOtaCheck(bool manual) {
    if (otaBusy_) {
        return;
    }
    const bool configured = !trim(config_.otaRepo).empty();
    if (!configured) {
        if (manual) {
            cu::error("OTA update",
                      "No OTA repository configured.\nEnter owner/repo in Settings > OTA update.");
        }
        refreshOtaPage();
        return;
    }
    if (!netConnected()) {
        addLog(LogSource::LAUNCHER, "[E-NET-01] OTA check skipped: Switch offline");
        if (manual) {
            cu::error("No connection", "Connect the Switch to Wi-Fi, then check for updates again.");
        }
        refreshOtaPage();
        return;
    }

    otaBusy_       = true;
    otaInstalling_ = false;
    addLog(LogSource::LAUNCHER, "OTA check: " + config_.otaRepo);
    refreshOtaPage();

    const Config cfg = config_;
    auto alive = root_->aliveToken();
    a::async([this, alive, cfg, manual]() {
        OtaCheck res = otaCheck(cfg);
        a::sync([this, alive, res, manual]() {
            if (alive.expired()) {
                return;
            }
            ota_          = res;
            otaChecked_   = true;
            otaBusy_      = false;
            otaInstalled_ = false;
            addLog(LogSource::LAUNCHER, res.reachable ? ("OTA: latest release " + res.remoteVersion) : ("[E-OTA-01] OTA error: " + res.error));
            refreshOtaPage();
            if (!res.reachable) {
                if (manual) {
                    cu::error("Update check failed", res.error + "\nCheck the connection, then try again.");
                }
                return;
            }
            if (res.newer) {
                addLog(LogSource::LAUNCHER, "OTA: update " + res.remoteVersion + " available");
                if (!manual && !config_.profileCreated) {
                    return; // no update prompt over the first-run screen
                }
                const std::string notes = trim(res.notes).empty() ? std::string("No release notes.")
                                                                 : plainNotes(res.notes, 9, 520);
                cu::confirm("Update available: Alkuone " + res.remoteVersion + "\n\n" + notes +
                                "\n\nInstall now?",
                            "Update", [this, alive]() {
                                if (alive.expired()) {
                                    return;
                                }
                                showPage(PAGE_OTA);
                                startOtaInstall();
                            });
            } else if (manual) {
                cu::notify(std::string("Alkuone is up to date · v") + kAppVersion, cu::Toast::Done);
            }
        });
    });
}

void AlkuoneActivity::startOtaInstall() {
    if (otaBusy_ || !ota_.newer) {
        return;
    }
    if (!netConnected()) {
        cu::error("No connection", "Connect the Switch to Wi-Fi, then install the update again.");
        return;
    }
    if (ota_.downloadUrl.empty() || ota_.sha256.empty() || ota_.size <= 0) {
        cu::error("Update unavailable",
                  "This release has no verifiable Alkuone.nro (size or SHA-256 missing). Nothing was downloaded.");
        return;
    }
    otaBusy_       = true;
    otaInstalling_ = true;
    otaInstalled_  = false;
    otaPercent_    = 0;
    addLog(LogSource::LAUNCHER, "OTA download " + ota_.remoteVersion);
    refreshOtaPage();

    const std::string url  = ota_.downloadUrl;
    const std::string sha  = ota_.sha256;
    const std::string self = selfPath_;
    const long long size   = ota_.size;
    const std::string ver  = ota_.remoteVersion;
    auto alive = root_->aliveToken();
    // Own thread: the download can last several minutes and must not hold the
    // shared async worker.
    std::thread([this, alive, url, sha, size, self, ver]() {
        auto last = std::make_shared<int>(-1);
        std::string err;
        const bool ok = otaInstall(url, sha, size, self, err, [this, alive, last](double fraction) {
            const int pct = static_cast<int>(fraction * 100.0 + 0.5);
            if (pct == *last) {
                return;
            }
            *last = pct;
            a::sync([this, alive, pct]() {
                if (alive.expired()) {
                    return;
                }
                otaPercent_ = pct;
                refreshOtaPage();
            });
        });
        a::sync([this, alive, ok, err, ver]() {
            if (alive.expired()) {
                return;
            }
            otaBusy_       = false;
            otaInstalling_ = false;
            otaInstalled_  = ok;
            if (ok) {
                otaInstalledVersion_ = ver;
                addLog(LogSource::LAUNCHER, "OTA installed: " + ver);
            } else {
                addLog(LogSource::LAUNCHER, "[E-OTA-02] OTA failed: " + err);
            }
            refreshOtaPage();
            if (!ok) {
                cu::error("Update failed", err);
                return;
            }
            cu::notify("Alkuone " + ver + " installed", cu::Toast::Done);
            cu::confirm("Alkuone " + ver + " is installed.\n\nRestart now to use the new version?", "Restart",
                        [this, alive]() {
                            if (!alive.expired()) {
                                restartApp();
                            }
                        });
        });
    }).detach();
}

void AlkuoneActivity::restartApp() {
    if (prepareNextLoad(selfPath_)) {
        a::Application::quit();
    } else {
        cu::info("Restart Alkuone from hbmenu to use the new version.");
    }
}

// ---------------------------------------------------------------------------
// v0.9.0: Player profiles
// ---------------------------------------------------------------------------

void AlkuoneActivity::loadProfilesAtStartup() {
    profiles_ = loadProfiles();
    if (profiles_.profiles.empty()) {
        PlayerProfile p;
        p.id = "p1";
        const std::string login = trim(config_.username).empty() ? std::string("Player") : trim(config_.username);
        p.name = login;
        p.username = config_.username.empty() ? login : config_.username;
        if (!config_.password.empty() && config_.password != "Rebooted") {
            setProfilePassword(p, config_.password);
            profileSessionId_ = p.id;
            profileSessionPassword_ = config_.password;
        }
        config_.password.clear();
        p.avatar = config_.avatar.empty() ? "og01.png" : config_.avatar;
        p.created = static_cast<long long>(std::time(nullptr));
        profiles_.profiles.push_back(p);
        profiles_.activeId = p.id;
        profilesLoaded_ = true;
        if (saveProfiles(profiles_)) {
            addLog(LogSource::LAUNCHER, "Profiles: first profile created (" + p.name + "), password stored as a hash");
        } else {
            addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
        }
        return;
    }
    const PlayerProfile* match = findProfileByUsername(profiles_, config_.username);
    if (match != nullptr && match->id != profiles_.activeId) {
        profiles_.activeId = match->id;
    }
    PlayerProfile* act = activeProfile(profiles_);
    if (act == nullptr) {
        profiles_.activeId = profiles_.profiles.front().id;
        act = &profiles_.profiles.front();
    }
    profilesLoaded_ = true;
    // Migration: a plain password from a v1 profiles.json or config.ini is kept in RAM only.
    std::string legacy;
    if (takeLegacyProfilePassword(act->id, legacy)) {
        profileSessionId_ = act->id;
        profileSessionPassword_ = legacy;
    } else if (!config_.password.empty() && config_.password != "Rebooted" && act->hasPassword()) {
        profileSessionId_ = act->id;
        profileSessionPassword_ = config_.password;
    }
    config_.password.clear();
    const bool changed = config_.username != act->username || config_.avatar != act->avatar;
    applyProfileToConfig(*act);
    // Rewrite profiles.json in the current format: no plain password stays on the SD card.
    if (!saveProfiles(profiles_)) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
    }
    if (changed && !config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot save config.ini");
    }
    addLog(LogSource::LAUNCHER, "Profiles: " + std::to_string(profiles_.profiles.size()) + " saved, active " + act->name);
}

void AlkuoneActivity::applyProfileToConfig(const PlayerProfile& profile) {
    config_.username = profile.username;
    config_.password = (profile.hasPassword() && profileSessionId_ == profile.id) ? profileSessionPassword_
                                                                                 : std::string();
    if (!profile.avatar.empty()) {
        config_.avatar = profile.avatar;
    }
    shownPlayAvatar_.clear();
    shownProfileAvatar_.clear();
    shownSidebarAvatar_.clear();
}

void AlkuoneActivity::syncActiveProfileFromConfig() {
    if (!profilesLoaded_) {
        return;
    }
    PlayerProfile* act = activeProfile(profiles_);
    if (act == nullptr) {
        return;
    }
    const std::string login = trim(config_.username);
    act->username = config_.username;
    if (!config_.avatar.empty()) {
        act->avatar = config_.avatar;
    }
    if (!login.empty()) {
        act->name = login;
    }
    if (!saveProfiles(profiles_)) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
    }
    profilesSig_.clear();
}

void AlkuoneActivity::openProfiles() {
    showPage(PAGE_PROFILES);
    focusLanding(PAGE_PROFILES);
}

void AlkuoneActivity::switchProfile(const std::string& id) {
    if (!profilesLoaded_) {
        return;
    }
    PlayerProfile* p = nullptr;
    for (auto& it : profiles_.profiles) {
        if (it.id == id) {
            p = &it;
            break;
        }
    }
    if (p == nullptr) {
        return;
    }
    const std::string name = p->name;
    if (profiles_.activeId == id) {
        refreshProfilesPage();
        cu::notify("Profile already active: " + name, cu::Toast::Info);
        return;
    }
    profiles_.activeId = id;
    applyProfileToConfig(*p);
    if (!saveProfiles(profiles_)) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
    }
    addLog(LogSource::LAUNCHER, "Profile switched: " + name + " (" + effectiveUsername(config_) + ")");
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] config.ini save error");
        cu::error("Profile", "Cannot save config.ini on the SD card.");
        return;
    }
    syncInstalled();
    profilesSig_.clear();
    refreshAll();
    cu::notify("Profile: " + name + " · backend account " + effectiveUsername(config_), cu::Toast::Done);
}

void AlkuoneActivity::openProfileSwitcher() {
    if (root_ == nullptr || !config_.profileCreated) {
        return;
    }
    if (isEpicMode(config_)) {
        showPage(PAGE_EPIC);
        focusLanding(PAGE_EPIC);
        return;
    }
    std::vector<cu::Choice> choices;
    for (const auto& p : profiles_.profiles) {
        const bool active = p.id == profiles_.activeId;
        const std::string sub = p.launches > 0
                                    ? (std::to_string(p.launches) + (p.launches == 1 ? " game launched" : " games launched"))
                                    : std::string("Never played");
        const std::string id = p.id;
        choices.emplace_back(p.name + (active ? " · active" : ""), [this, id]() { switchProfile(id); }, "user", sub,
                             "PLAYER PROFILES");
    }
    choices.emplace_back("Manage profiles", [this]() { openProfiles(); }, "list", "Create, switch or delete",
                         "PLAYER PROFILES");
    choices.emplace_back("New profile", [this]() { createProfileFlow(); }, "plus", "", "PLAYER PROFILES");
    cu::pick_actions("Player profile", choices, "Switch account without opening Settings");
}

void AlkuoneActivity::createProfileFlow() {
    if (root_ == nullptr || !profilesLoaded_) {
        return;
    }
    auto alive = root_->aliveToken();
    cu::prompt_text("New profile name", "", 24, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        value = trim(value);
        if (value.empty()) {
            cu::error("New profile", "Enter a profile name.");
            return;
        }
        for (char c : value) {
            if (static_cast<unsigned char>(c) < 32) {
                cu::error("New profile", "The name contains unsupported characters.");
                return;
            }
        }
        for (const auto& p : profiles_.profiles) {
            if (toLower(trim(p.name)) == toLower(value)) {
                cu::error("New profile", "A profile named \"" + value + "\" already exists.");
                return;
            }
        }
        PlayerProfile p;
        p.id = newProfileId(profiles_);
        p.name = value;
        p.username = value;
        char av[16];
        std::snprintf(av, sizeof(av), "og%02d.png", static_cast<int>(profiles_.profiles.size() % 23) + 1);
        p.avatar = av;
        p.created = static_cast<long long>(std::time(nullptr));
        const std::string id = p.id;
        profiles_.profiles.push_back(p);
        if (!saveProfiles(profiles_)) {
            profiles_.profiles.pop_back();
            addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
            cu::error("New profile", "Cannot save sdmc:/switch/Alkuone/profiles.json.");
            return;
        }
        addLog(LogSource::LAUNCHER, "Profile created: " + value);
        profilesSig_.clear();
        switchProfile(id);
    });
}

void AlkuoneActivity::deleteProfileFlow(const std::string& id) {
    if (root_ == nullptr || !profilesLoaded_) {
        return;
    }
    const PlayerProfile* p = findProfile(profiles_, id);
    if (p == nullptr) {
        return;
    }
    if (profiles_.profiles.size() <= 1) {
        cu::error("Delete profile", "Keep at least one profile. Create another profile first.");
        return;
    }
    const std::string name = p->name;
    auto alive = root_->aliveToken();
    cu::confirm_danger("Delete the profile \"" + name +
                           "\"?\n\nIts local stats (games launched, last played) are removed from the Switch. "
                           "Patches, Fortnite and backend data are not touched.",
                       "Delete", [this, alive, id, name]() {
        if (alive.expired()) {
            return;
        }
        auto& list = profiles_.profiles;
        for (auto it = list.begin(); it != list.end(); ++it) {
            if (it->id == id) {
                list.erase(it);
                break;
            }
        }
        if (profileSessionId_ == id) {
            profileSessionId_.clear();
            profileSessionPassword_.clear();
        }
        const bool wasActive = profiles_.activeId == id;
        if (wasActive && !list.empty()) {
            profiles_.activeId = list.front().id;
            applyProfileToConfig(list.front());
        }
        if (!saveProfiles(profiles_)) {
            addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
        }
        if (wasActive) {
            if (!config_.save()) {
                addLog(LogSource::LAUNCHER, "[E-CFG-02] config.ini save error");
            } else {
                syncInstalled();
            }
        }
        profilesSig_.clear();
        addLog(LogSource::LAUNCHER, "Profile deleted: " + name + (wasActive ? " · active profile switched" : ""));
        refreshAll();
        cu::notify("Profile deleted: " + name, cu::Toast::Done);
    });
}

void AlkuoneActivity::bumpActiveProfileLaunch() {
    if (!profilesLoaded_) {
        return;
    }
    PlayerProfile* act = activeProfile(profiles_);
    if (act == nullptr) {
        return;
    }
    act->launches += 1;
    act->lastPlayed = static_cast<long long>(std::time(nullptr));
    if (!saveProfiles(profiles_)) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] Profiles: cannot write profiles.json");
    }
    profilesSig_.clear();
    addLog(LogSource::LAUNCHER, "Profile launch: " + act->name + " (" + std::to_string(act->launches) + ")");
}

a::Box* AlkuoneActivity::buildProfilesPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setPadding(16.0f, 20.0f, 16.0f, 20.0f);
    head->setGap(14.0f);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setAccentStrip(vk::kAmber, true);
    profilesActiveAvatar_ = new vk::RoundedImage();
    profilesActiveAvatar_->setWidth(64.0f);
    profilesActiveAvatar_->setHeight(64.0f);
    profilesActiveAvatar_->setCornerRadius(32.0f);
    profilesActiveAvatar_->setRing(vk::kAccent, vk::kAccent, 2.2f);
    profilesActiveAvatar_->setScalingType(a::ImageScalingType::FILL);
    profilesActiveAvatar_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    head->addView(profilesActiveAvatar_);
    auto* ht = new a::Box(a::Axis::COLUMN);
    ht->setGrow(1.0f);
    ht->setGap(2.0f);
    ht->addView(vk::makeKicker("ACTIVE PROFILE · USED BY THE BACKEND AT LAUNCH", vk::kAmber));
    profilesActiveName_ = vk::makeTitle("Player", 21.0f, vk::kInk);
    ht->addView(profilesActiveName_);
    profilesActiveMeta_ = vk::makeLabel("", 12.0f, vk::kInkSoft, true);
    ht->addView(profilesActiveMeta_);
    head->addView(ht);
    head->addView(new vk::StatusPill("Active", vk::kTeal));
    page->addView(head);

    auto* listHead = new a::Box(a::Axis::ROW);
    listHead->setAlignItems(a::AlignItems::CENTER);
    listHead->addView(vk::makeKicker("LOCAL PROFILES", vk::kAmber));
    listHead->addView(growSpacer());
    profilesCount_ = vk::makeLabel("", 11.5f, vk::kInkMuted, true);
    listHead->addView(profilesCount_);
    page->addView(listHead);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    profilesList_ = new a::Box(a::Axis::COLUMN);
    profilesList_->setGap(8.0f);
    profilesList_->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    scroll->setContentView(profilesList_);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    profilesNewBtn_ = new vk::AuroraButton("New profile", true, "plus", 44.0f);
    profilesNewBtn_->setGrow(1.0f);
    profilesNewBtn_->registerClickAction([this](a::View*) {
        createProfileFlow();
        return true;
    });
    footer->addView(profilesNewBtn_);
    auto* backBtn = new vk::AuroraButton("Back", false, nullptr, 44.0f);
    backBtn->setWidth(140.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY);
        focusLanding(PAGE_PLAY);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

void AlkuoneActivity::refreshProfilesPage() {
    if (page_ != PAGE_PROFILES) {
        return;
    }
    const PlayerProfile* act = findProfile(profiles_, profiles_.activeId);
    if (profilesActiveName_ != nullptr) {
        profilesActiveName_->setText(act != nullptr ? act->name : std::string("No profile"));
    }
    if (profilesActiveMeta_ != nullptr) {
        if (act != nullptr) {
            std::string meta = effectiveUsername(config_);
            meta += " · " + std::to_string(act->launches) +
                    (act->launches == 1 ? " game launched" : " games launched");
            meta += " · last played " + (act->lastPlayed > 0 ? dateOnlyText(act->lastPlayed) : std::string("never"));
            profilesActiveMeta_->setText(meta);
        } else {
            profilesActiveMeta_->setText("Create a profile to play with a local account");
        }
    }
    if (profilesActiveAvatar_ != nullptr && act != nullptr && profilesShownAvatar_ != act->avatar) {
        profilesShownAvatar_ = act->avatar;
        profilesActiveAvatar_->setImageFromRes("img/avatars/" + act->avatar);
    }
    if (profilesCount_ != nullptr) {
        profilesCount_->setText(std::to_string(profiles_.profiles.size()) +
                                (profiles_.profiles.size() == 1 ? " profile" : " profiles"));
    }
    if (profilesList_ == nullptr) {
        return;
    }
    std::string sig = profiles_.activeId;
    for (const auto& p : profiles_.profiles) {
        sig += "|" + p.id + ":" + p.name + ":" + p.username + ":" + p.avatar + ":" + std::to_string(p.launches) +
               ":" + std::to_string(p.lastPlayed);
    }
    if (sig == profilesSig_) {
        return;
    }
    profilesSig_ = sig;
    profilesList_->clearViews(true);
    for (const auto& p : profiles_.profiles) {
        const bool active = p.id == profiles_.activeId;
        auto* card = new vk::Panel(10.0f, false, a::Axis::ROW);
        card->setPadding(12.0f, 14.0f, 12.0f, 14.0f);
        card->setGap(12.0f);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setAccentStrip(active ? vk::kTeal : vk::kInkMuted, true);
        auto* img = new vk::RoundedImage();
        img->setWidth(48.0f);
        img->setHeight(48.0f);
        img->setCornerRadius(24.0f);
        img->setRing(active ? vk::kTeal : vk::kLineSoft, active ? vk::kTeal : vk::kLineSoft, 1.6f);
        img->setScalingType(a::ImageScalingType::FILL);
        img->setImageFromRes("img/avatars/" + p.avatar);
        card->addView(img);
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(2.0f);
        auto* nameRow = new a::Box(a::Axis::ROW);
        nameRow->setAlignItems(a::AlignItems::CENTER);
        nameRow->setGap(8.0f);
        nameRow->addView(vk::makeTitle(p.name, 16.5f, vk::kInk));
        if (active) {
            nameRow->addView(new vk::StatusPill("Active", vk::kTeal));
        }
        col->addView(nameRow);
        const std::string login = !p.hasPassword()
                                      ? (trim(p.username).empty() ? std::string("Player") : trim(p.username)) +
                                            "@projectreboot.dev"
                                      : trim(p.username);
        col->addView(vk::makeLabel("Account: " + login, 11.5f, vk::kInkSoft, true));
        std::string stats = std::to_string(p.launches) + (p.launches == 1 ? " game launched" : " games launched");
        stats += " · last played " + (p.lastPlayed > 0 ? dateOnlyText(p.lastPlayed) : std::string("never"));
        stats += " · created " + dateOnlyText(p.created);
        col->addView(vk::makeLabel(stats, 11.5f, vk::kInkMuted, true));
        card->addView(col);
        const std::string id = p.id;
        if (!active) {
            auto* useBtn = new vk::AuroraButton("Use", true, "check", 38.0f);
            useBtn->setWidth(118.0f);
            useBtn->registerClickAction([this, id](a::View*) {
                switchProfile(id);
                return true;
            });
            card->addView(useBtn);
        }
        auto* delBtn = new vk::AuroraButton("Delete", false, "trash", 38.0f);
        delBtn->setWidth(128.0f);
        delBtn->registerClickAction([this, id](a::View*) {
            deleteProfileFlow(id);
            return true;
        });
        card->addView(delBtn);
        profilesList_->addView(card);
    }
}

// ---------------------------------------------------------------------------
// v0.9.0: Local game server control
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildGameServerPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    auto* body = new a::Box(a::Axis::COLUMN);
    body->setGap(10.0f);
    body->setPadding(0.0f, 2.0f, 0.0f, 2.0f);

    auto* head = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    head->setPadding(16.0f, 20.0f, 16.0f, 20.0f);
    head->setGap(8.0f);
    head->setAccentStrip(vk::kTeal, true);
    auto* top = new a::Box(a::Axis::ROW);
    top->setAlignItems(a::AlignItems::CENTER);
    top->setGap(12.0f);
    top->addView(vk::makeIconTile("server", vk::kTeal, 44.0f));
    auto* titles = new a::Box(a::Axis::COLUMN);
    titles->setGrow(1.0f);
    titles->setGap(2.0f);
    titles->addView(vk::makeKicker("LOCAL GAME SERVER", vk::kTeal));
    titles->addView(vk::makeTitle("Server state", 20.0f, vk::kInk));
    top->addView(titles);
    gsPill_ = new vk::StatusPill("Checking...", vk::kIce);
    top->addView(gsPill_);
    head->addView(top);
    gsEndpoint_ = vk::makeLabel("", 12.5f, vk::kInkSoft, true);
    head->addView(gsEndpoint_);
    gsMessage_ = vk::makeLabel("", 12.5f, vk::kInkSoft);
    gsMessage_->setLineHeight(1.3f);
    head->addView(gsMessage_);
    body->addView(head);

    auto* stats = new vk::Panel(10.0f, false, a::Axis::ROW);
    stats->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    stats->setGap(16.0f);
    stats->setAlignItems(a::AlignItems::CENTER);
    stats->addView(vk::makeIconTile("users", vk::kAccent, 40.0f));
    auto* pcol = new a::Box(a::Axis::COLUMN);
    pcol->setGrow(1.0f);
    pcol->setGap(2.0f);
    pcol->addView(vk::makeKicker("PLAYERS CONNECTED", vk::kAccent));
    gsPlayers_ = vk::makeTitle("-", 24.0f, vk::kInk);
    pcol->addView(gsPlayers_);
    auto* updCol = new a::Box(a::Axis::COLUMN);
    updCol->setGap(2.0f);
    updCol->addView(vk::makeKicker("LAST UPDATE", vk::kIris));
    gsUpdated_ = vk::makeLabel("-", 13.0f, vk::kInkSoft, true);
    updCol->addView(gsUpdated_);
    stats->addView(pcol);
    stats->addView(updCol);
    auto* portCol = new a::Box(a::Axis::COLUMN);
    portCol->setGap(2.0f);
    portCol->addView(vk::makeKicker("SERVER PORT", vk::kGold));
    gsPortVal_ = vk::makeTitle(std::to_string(config_.localServerPort), 24.0f, vk::kInk);
    portCol->addView(gsPortVal_);
    auto* portBtn = new vk::AuroraButton("Change port", false, "pencil", 36.0f);
    portBtn->setWidth(170.0f);
    portBtn->registerClickAction([this](a::View*) {
        changeLocalServerPort();
        return true;
    });
    portCol->addView(portBtn);
    stats->addView(portCol);
    body->addView(stats);

    auto* info = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    info->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    info->setGap(6.0f);
    info->addView(vk::makeKicker("HOW IT WORKS", vk::kIris));
    auto* info1 = vk::makeLabel(
        "The game server runs on your PC with the local backend. Alkuone reads its state every 2 seconds, so starting, "
        "stopping and restarting update by themselves while the UI stays fluid.",
        12.0f, vk::kInkSoft);
    info1->setLineHeight(1.3f);
    info->addView(info1);
    auto* info2 = vk::makeLabel(
        "Backend API: GET /api/game-server/status, POST /api/game-server/start, /stop and /restart (body {\"port\": N}).",
        11.5f, vk::kInkMuted);
    info2->setLineHeight(1.3f);
    info->addView(info2);
    gsAutoBtn_ = new vk::AuroraButton("Start with Play: Off", false, "bolt", 38.0f);
    gsAutoBtn_->setWidth(260.0f);
    gsAutoBtn_->setMarginTop(2.0f);
    gsAutoBtn_->registerClickAction([this](a::View*) {
        toggleAutoStartGameServer();
        return true;
    });
    info->addView(gsAutoBtn_);
    auto* botsBtn = new vk::AuroraButton("Bot presets", false, "users", 38.0f);
    botsBtn->setWidth(190.0f);
    botsBtn->setMarginTop(2.0f);
    botsBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_BOTPRESETS);
        focusLanding(PAGE_BOTPRESETS);
        return true;
    });
    info->addView(botsBtn);
    body->addView(info);

    scroll->setContentView(body);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    gsStartBtn_ = new vk::AuroraButton("Start server", false, "bolt", 44.0f);
    gsStartBtn_->setGrow(1.0f);
    gsStartBtn_->registerClickAction([this](a::View*) {
        startGameServerAction("start");
        return true;
    });
    footer->addView(gsStartBtn_);
    gsRestartBtn_ = new vk::AuroraButton("Restart", false, "refresh", 44.0f);
    gsRestartBtn_->setGrow(1.0f);
    gsRestartBtn_->registerClickAction([this](a::View*) {
        startGameServerAction("restart");
        return true;
    });
    footer->addView(gsRestartBtn_);
    gsStopBtn_ = new vk::AuroraButton("Stop", false, "stop", 44.0f);
    gsStopBtn_->setGrow(1.0f);
    gsStopBtn_->registerClickAction([this](a::View*) {
        startGameServerAction("stop");
        return true;
    });
    footer->addView(gsStopBtn_);
    auto* backBtn = new vk::AuroraButton("Back", false, nullptr, 44.0f);
    backBtn->setWidth(128.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_SERVERS);
        focusLanding(PAGE_SERVERS);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

void AlkuoneActivity::refreshGameServerPage() {
    publishLocalApiState();
    if (page_ != PAGE_GAMESERVER) {
        return;
    }
    const bool online = netConnected();
    const bool epic = isEpicMode(config_);
    std::string state = "checking";
    if (epic) {
        state = "unavailable";
    } else if (!online) {
        state = "offline";
    } else if (gameServerActionBusy_) {
        state = gameServerOp_ == "stop" ? "stopping" : (gameServerOp_ == "restart" ? "restarting" : "starting");
    } else if (gameServerStatus_.unsupported) {
        state = "unavailable";
    } else if (gameServerStatus_.ok) {
        state = gameServerStatus_.state.empty() ? std::string("unknown") : gameServerStatus_.state;
    } else if (!gameServerLastError_.empty()) {
        state = "error";
    } else if (!gameServerStatusFetched_) {
        state = "checking";
    }

    const std::string sig = state + "|" + gameServerLastError_ + "|" + gameServerOp_ + "|" +
                            gameServerStatus_.message + "|" + std::to_string(gameServerStatus_.port) + "|" +
                            std::to_string(gameServerStatus_.players) + "|" +
                            std::to_string(gameServerStatus_.maxPlayers) + "|" + gameServerUpdatedText_ + "|" +
                            std::to_string(config_.localServerPort) + "|" + (online ? "1" : "0") + "|" +
                            (config_.autoStartGameServer ? "1" : "0");
    if (sig == gameServerSig_) {
        return;
    }
    gameServerSig_ = sig;

    if (gsPill_ != nullptr) {
        gsPill_->set(serverStateLabel(state), serverStateColor(state));
    }
    const int showPort = gameServerStatus_.port > 0 ? gameServerStatus_.port : config_.localServerPort;
    if (gsEndpoint_ != nullptr) {
        gsEndpoint_->setText("Backend " + config_.serverIp + ":" + std::to_string(config_.backendPort) +
                             " · game server port " + std::to_string(showPort));
    }
    std::string msg;
    if (epic) {
        msg = "Game server control is available with a local account. Switch the account type on Play to use it.";
    } else if (!online) {
        msg = "The server runs on your PC. Connect the Switch to Wi-Fi and start the backend; this page refreshes by itself.";
    } else if (state == "unavailable") {
        msg = "This backend does not provide the game server control routes. Expected: GET /api/game-server/status and "
              "POST /api/game-server/start, /stop, /restart.";
    } else if (gameServerActionBusy_) {
        msg = "Sending " + gameServerOp_ + " to the backend... The state updates by itself.";
    } else if (state == "error") {
        msg = gameServerLastError_.empty() ? std::string("The backend did not report a server state.") : gameServerLastError_;
    } else if (state == "online") {
        msg = "Server is online. Players and state refresh every 2 seconds.";
    } else if (state == "stopped") {
        msg = "Server is stopped. Press Start server to launch it on port " +
              std::to_string(config_.localServerPort) + ".";
    } else if (state == "starting") {
        msg = "Server is starting. The state updates by itself.";
    } else if (!gameServerStatus_.message.empty()) {
        msg = gameServerStatus_.message;
    } else {
        msg = "Reading the server state from the backend...";
    }
    if (gsMessage_ != nullptr) {
        gsMessage_->setText(msg);
        gsMessage_->setTextColor(state == "error" ? vk::kCoral : vk::kInkSoft);
    }
    if (gsPlayers_ != nullptr) {
        if (!epic && online && gameServerStatus_.ok && gameServerStatus_.players >= 0) {
            std::string txt = std::to_string(gameServerStatus_.players);
            if (gameServerStatus_.maxPlayers >= 0) {
                txt += " / " + std::to_string(gameServerStatus_.maxPlayers);
            }
            txt += gameServerStatus_.players == 1 ? " player connected" : " players connected";
            gsPlayers_->setText(txt);
            gsPlayers_->setTextColor(state == "online" ? vk::kTeal : vk::kInk);
        } else {
            gsPlayers_->setText("-");
            gsPlayers_->setTextColor(vk::kInk);
        }
    }
    if (gsPortVal_ != nullptr) {
        gsPortVal_->setText(std::to_string(config_.localServerPort));
    }
    if (gsUpdated_ != nullptr) {
        gsUpdated_->setText(gameServerUpdatedText_.empty() ? std::string("-") : gameServerUpdatedText_);
    }
    if (gsStartBtn_ != nullptr) {
        gsStartBtn_->setPrimary(state == "stopped" || state == "error");
        gsStartBtn_->setText(gameServerActionBusy_ && gameServerOp_ == "start" ? "Starting..." : "Start server");
    }
    if (gsStopBtn_ != nullptr) {
        gsStopBtn_->setPrimary(state == "online");
        gsStopBtn_->setText(gameServerActionBusy_ && gameServerOp_ == "stop" ? "Stopping..." : "Stop");
    }
    if (gsRestartBtn_ != nullptr) {
        gsRestartBtn_->setText(gameServerActionBusy_ && gameServerOp_ == "restart" ? "Restarting..." : "Restart");
    }
    if (gsAutoBtn_ != nullptr) {
        gsAutoBtn_->setText(config_.autoStartGameServer ? "Start with Play: On" : "Start with Play: Off");
        gsAutoBtn_->setPrimary(config_.autoStartGameServer);
    }
}

void AlkuoneActivity::startGameServerStatus(bool userRequested) {
    if (isEpicMode(config_) || gameServerActionBusy_ || gameServerStatusBusy_) {
        refreshGameServerPage();
        return;
    }
    if (!netConnected()) {
        if (userRequested) {
            cu::error("No connection", "Connect the Switch to Wi-Fi and start the backend, then refresh the server state.");
        }
        refreshGameServerPage();
        return;
    }
    gameServerStatusBusy_ = true;
    if (userRequested) {
        gameServerLastError_.clear();
        gameServerSig_.clear();
    }
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    std::thread([this, alive, cfg, userRequested]() {
        GameServerStatus st;
        try {
            st = mcpGameServerStatus(cfg);
        } catch (...) {
            st.error = "Request failed";
        }
        a::sync([this, alive, st, userRequested]() {
            if (alive.expired()) {
                return;
            }
            gameServerStatusBusy_ = false;
            gameServerStatusFetched_ = true;
            if (st.ok) {
                gameServerStatus_ = st;
                gameServerLastError_.clear();
                gameServerUpdatedText_ = clockText(static_cast<long long>(std::time(nullptr)));
                if (userRequested) {
                    addLog(LogSource::BACKEND, "Game server state: " + st.state);
                }
            } else {
                gameServerStatus_ = st;
                if (st.unsupported) {
                    gameServerLastError_.clear();
                } else {
                    gameServerLastError_ = st.error.empty() ? std::string("No answer from the backend") : st.error;
                }
                if (userRequested) {
                    addLog(LogSource::BACKEND, "Game server state unavailable: " + gameServerLastError_);
                }
            }
            gameServerSig_.clear();
            refreshGameServerPage();
            if (userRequested && st.ok) {
                cu::notify("Server state: " + serverStateLabel(st.state), cu::Toast::Info);
            } else if (userRequested && !st.unsupported) {
                cu::error("Game server", gameServerLastError_);
            }
            a::Application::requestRedraw();
        });
    }).detach();
}

void AlkuoneActivity::startGameServerAction(const std::string& action) {
    if (gameServerActionBusy_) {
        return;
    }
    if (isEpicMode(config_)) {
        cu::error("Game server", "Game server control is available with a local account.");
        return;
    }
    if (!netConnected()) {
        cu::error("No connection", "Connect the Switch to Wi-Fi and start the backend, then try again.");
        return;
    }
    const int port = config_.localServerPort > 0 ? config_.localServerPort : 7777;
    gameServerActionBusy_ = true;
    gameServerOp_ = action;
    gameServerLastError_.clear();
    gameServerSig_.clear();
    addLog(LogSource::BACKEND, "Game server: " + action + " requested on port " + std::to_string(port));
    refreshGameServerPage();
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    std::thread([this, alive, cfg, action, port]() {
        GameServerAction res;
        try {
            res = mcpGameServerAction(cfg, action, port);
        } catch (...) {
            res.error = "Request failed";
        }
        a::sync([this, alive, res, action, port]() {
            if (alive.expired()) {
                return;
            }
            gameServerActionBusy_ = false;
            gameServerOp_.clear();
            if (res.ok) {
                gameServerStatus_.unsupported = false;
                gameServerLastError_.clear();
                gameServerStatus_.ok = true;
                if (!res.state.empty()) {
                    gameServerStatus_.state = res.state;
                } else {
                    gameServerStatus_.state = action == "stop" ? "stopped" : "starting";
                }
                addLog(LogSource::BACKEND, "Game server: " + action + " accepted on port " + std::to_string(port) +
                                               (res.message.empty() ? "" : " · " + res.message));
                cu::notify(res.message.empty() ? ("Game server: " + action + " sent") : res.message, cu::Toast::Done);
            } else {
                gameServerLastError_ = res.error.empty() ? std::string("Action refused by the backend") : res.error;
                if (res.unsupported) {
                    gameServerStatus_.unsupported = true;
                    gameServerStatus_.ok = false;
                }
                addLog(LogSource::BACKEND, "Game server: " + action + " failed · " + gameServerLastError_);
                cu::error("Game server", gameServerLastError_);
            }
            gameServerSig_.clear();
            refreshGameServerPage();
            gameServerNextPoll_ = std::chrono::steady_clock::now();
            if (netConnected() && !gameServerStatusBusy_) {
                startGameServerStatus(false);
            }
            a::Application::requestRedraw();
        });
    }).detach();
}

void AlkuoneActivity::changeLocalServerPort() {
    auto alive = root_->aliveToken();
    cu::prompt_text("Game server port (1024-65535)", std::to_string(config_.localServerPort), 5,
                    [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        int port = 0;
        if (!parsePortStrict(value, port)) {
            cu::error("Invalid port", "Enter a port between 1024 and 65535, for example 7777.");
            return;
        }
        config_.localServerPort = port;
        if (!config_.save()) {
            addLog(LogSource::LAUNCHER, "[E-CFG-02] config.ini save error");
            cu::error("Game server", "Cannot save config.ini on the SD card.");
            return;
        }
        addLog(LogSource::BACKEND, "Game server port set to " + std::to_string(port));
        gameServerSig_.clear();
        refreshAll();
        cu::notify("Game server port: " + std::to_string(port) + " · restart the server to use it", cu::Toast::Done);
    });
}

// ---------------------------------------------------------------------------
// v0.9.0: Bot difficulty presets
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildBotPresetsPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    head->setGap(12.0f);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setAccentStrip(vk::kIris, true);
    head->addView(vk::makeIconTile("users", vk::kIris, 42.0f));
    auto* ht = new a::Box(a::Axis::COLUMN);
    ht->setGrow(1.0f);
    ht->setGap(2.0f);
    ht->addView(vk::makeKicker("BOT DIFFICULTY PRESETS", vk::kIris));
    botsSummary_ = vk::makeTitle("Not loaded", 18.0f, vk::kInk);
    ht->addView(botsSummary_);
    botsStatus_ = vk::makeLabel("Press Refresh presets to load the presets from the backend.", 12.0f, vk::kInkSoft, true);
    ht->addView(botsStatus_);
    head->addView(ht);
    page->addView(head);

    botsBanner_ = new vk::Panel(8.0f, false, a::Axis::ROW);
    botsBanner_->setAlignItems(a::AlignItems::CENTER);
    botsBanner_->setPadding(8.0f, 12.0f, 8.0f, 14.0f);
    botsBanner_->setGap(10.0f);
    botsBanner_->setAccentStrip(vk::kAmber, true);
    botsBanner_->addView(vk::makeIconTile("alert", vk::kAmber, 28.0f));
    botsBannerLabel_ = vk::makeLabel("Offline, showing cached data", 13.0f, vk::kInk);
    botsBannerLabel_->setGrow(1.0f);
    botsBanner_->addView(botsBannerLabel_);
    botsBanner_->setVisibility(a::Visibility::GONE);
    page->addView(botsBanner_);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    botsList_ = new a::Box(a::Axis::COLUMN);
    botsList_->setGap(8.0f);
    botsList_->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    scroll->setContentView(botsList_);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    botsRefreshBtn_ = new vk::AuroraButton("Refresh presets", true, "refresh", 44.0f);
    botsRefreshBtn_->setGrow(1.0f);
    botsRefreshBtn_->registerClickAction([this](a::View*) {
        startBotsFetch(true);
        return true;
    });
    footer->addView(botsRefreshBtn_);
    auto* serverBtn = new vk::AuroraButton("Game server", false, "server", 44.0f);
    serverBtn->setWidth(190.0f);
    serverBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_GAMESERVER);
        focusLanding(PAGE_GAMESERVER);
        return true;
    });
    footer->addView(serverBtn);
    auto* backBtn = new vk::AuroraButton("Back", false, nullptr, 44.0f);
    backBtn->setWidth(128.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_GAMESERVER);
        focusLanding(PAGE_GAMESERVER);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

void AlkuoneActivity::refreshBotPresetsPage() {
    if (page_ != PAGE_BOTPRESETS) {
        return;
    }
    const bool offline = !netConnected();
    std::string activeName;
    for (const auto& p : bots_.presets) {
        if (p.id == bots_.activeId) {
            activeName = p.name;
            break;
        }
    }
    if (botsSummary_ != nullptr) {
        if (!bots_.presets.empty()) {
            botsSummary_->setText(std::to_string(bots_.presets.size()) +
                                  (bots_.presets.size() == 1 ? " preset" : " presets") + " · Active: " +
                                  (activeName.empty() ? (bots_.activeId.empty() ? std::string("none") : bots_.activeId)
                                                      : activeName));
        } else if (botsBusy_) {
            botsSummary_->setText("Loading presets...");
        } else {
            botsSummary_->setText("No presets loaded");
        }
    }
    std::string status;
    NVGcolor statusColor = vk::kInkSoft;
    if (botsBusy_) {
        status = "Loading bot presets from the backend...";
        statusColor = vk::kIce;
    } else if (botsApplyingBusy_) {
        status = "Applying preset... The backend will use it at the next match.";
        statusColor = vk::kIce;
    } else if (!botsError_.empty()) {
        status = "Error: " + botsError_;
        statusColor = vk::kCoral;
    } else if (!botsNotice_.empty()) {
        status = botsNotice_;
        statusColor = vk::kTeal;
    } else if (bots_.unsupported) {
        status = "This backend does not expose bot difficulty presets.";
        statusColor = vk::kAmber;
    } else if (offline && !bots_.presets.empty()) {
        status = "Offline · cached presets (apply needs Wi-Fi and the backend)";
        statusColor = vk::kAmber;
    } else if (!bots_.presets.empty()) {
        status = "Loaded from the backend · the active preset is used at the next match launch";
    } else {
        status = "Press Refresh presets to load the difficulty presets from the backend.";
    }
    if (botsStatus_ != nullptr) {
        botsStatus_->setText(status);
        botsStatus_->setTextColor(statusColor);
    }
    const bool showBanner = offline && !bots_.presets.empty();
    if (botsBanner_ != nullptr && botsBannerLabel_ != nullptr) {
        botsBanner_->setVisibility(showBanner ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (showBanner) {
            botsBannerLabel_->setText("Offline, showing cached data" +
                                      (botsCacheText_.empty() ? std::string() : " · Updated " + botsCacheText_));
        }
    }
    if (botsRefreshBtn_ != nullptr) {
        botsRefreshBtn_->setText(botsBusy_ ? "Loading..." : "Refresh presets");
    }
    if (botsList_ == nullptr) {
        return;
    }
    std::string sig = std::string(botsBusy_ ? "b" : "-") + (botsApplyingBusy_ ? "a" : "-") + "|" + bots_.activeId +
                      "|" + botsError_ + "|" + (bots_.unsupported ? "u" : "-") + "|" + (showBanner ? "1" : "0") +
                      "|" + botsCacheText_;
    for (const auto& p : bots_.presets) {
        sig += "|" + p.id + ":" + p.name + ":" + (p.active ? "1" : "0");
        for (const auto& kv : p.values) {
            sig += ";" + kv.first + "=" + kv.second;
        }
    }
    if (sig == botsSig_) {
        return;
    }
    botsSig_ = sig;
    botsList_->clearViews(true);

    auto addEmptyCard = [this](const char* kicker, const char* title, const std::string& body,
                               const std::vector<std::string>& lines) {
        auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setJustifyContent(a::JustifyContent::CENTER);
        card->setPadding(20.0f, 26.0f, 20.0f, 26.0f);
        card->setGap(6.0f);
        card->addView(vk::makeKicker(kicker, vk::kIris));
        card->addView(vk::makeDisplay(title, 26.0f, vk::kInk));
        auto* b = vk::makeLabel(body, 12.5f, vk::kInkSoft);
        b->setLineHeight(1.35f);
        card->addView(b);
        for (const auto& line : lines) {
            auto* l = vk::makeLabel(line, 11.5f, vk::kInkMuted);
            l->setLineHeight(1.3f);
            card->addView(l);
        }
        botsList_->addView(card);
    };

    if (bots_.presets.empty()) {
        if (botsBusy_) {
            addEmptyCard("BOT PRESETS", "LOADING BOT PRESETS",
                         "Reading the difficulty preset files from the backend...", {});
        } else if (bots_.unsupported) {
            addEmptyCard("BOT PRESETS NOT PROVIDED", "NO PRESET FILES",
                         "This backend does not expose bot difficulty presets yet.",
                         { "Expected API on the local backend:",
                           "GET /api/bots/presets with active id and a presets list (id, name, description, values).",
                           "POST /api/bots/presets/apply with body {\"id\": \"<preset>\"}; the backend keeps it for the next match launch." });
        } else if (!botsError_.empty()) {
            addEmptyCard("BOT PRESETS", "CANNOT LOAD PRESETS",
                         offline ? "Connect the Switch to Wi-Fi and start the backend, then press Refresh presets."
                                 : (botsError_ + "\nPress Refresh presets to try again."),
                         { "The backend lists its difficulty preset files on GET /api/bots/presets." });
        } else {
            addEmptyCard("BOT PRESETS", "NO PRESETS YET",
                         "Press Refresh presets to load the difficulty presets from the backend.",
                         { "Each preset file is shown with its main difficulty values, and the active one is marked." });
        }
        return;
    }

    for (const auto& p : bots_.presets) {
        auto* card = new vk::Panel(10.0f, false, a::Axis::COLUMN);
        card->setPadding(12.0f, 16.0f, 12.0f, 16.0f);
        card->setGap(5.0f);
        card->setAccentStrip(p.active ? vk::kTeal : vk::kIris, true);
        auto* top = new a::Box(a::Axis::ROW);
        top->setAlignItems(a::AlignItems::CENTER);
        top->setGap(10.0f);
        auto* tcol = new a::Box(a::Axis::COLUMN);
        tcol->setGrow(1.0f);
        tcol->setGap(2.0f);
        auto* nameRow = new a::Box(a::Axis::ROW);
        nameRow->setAlignItems(a::AlignItems::CENTER);
        nameRow->setGap(8.0f);
        nameRow->addView(vk::makeTitle(p.name, 17.0f, vk::kInk));
        if (p.active) {
            nameRow->addView(new vk::StatusPill("Active", vk::kTeal));
        }
        tcol->addView(nameRow);
        if (!p.description.empty()) {
            auto* desc = vk::makeLabel(p.description, 12.0f, vk::kInkSoft);
            desc->setLineHeight(1.25f);
            tcol->addView(desc);
        }
        top->addView(tcol);
        const std::string id = p.id;
        const std::string name = p.name;
        const bool active = p.active;
        auto* applyBtn = new vk::AuroraButton(active ? "Active" : "Apply", !active, "check", 38.0f);
        applyBtn->setWidth(154.0f);
        applyBtn->registerClickAction([this, id, active, name](a::View*) {
            if (active) {
                cu::notify("Preset already active: " + name, cu::Toast::Info);
            } else {
                startBotsApply(id);
            }
            return true;
        });
        top->addView(applyBtn);
        card->addView(top);

        if (p.values.empty()) {
            card->addView(vk::makeLabel("No difficulty values in this preset file.", 11.5f, vk::kInkMuted, true));
        } else {
            for (size_t i = 0; i < p.values.size(); i += 2) {
                auto* row = new a::Box(a::Axis::ROW);
                row->setGap(12.0f);
                for (size_t j = i; j < i + 2 && j < p.values.size(); ++j) {
                    auto* cell = new a::Box(a::Axis::COLUMN);
                    cell->setGrow(1.0f);
                    cell->setGap(1.0f);
                    cell->addView(vk::makeLabel(prettyKeyLabel(p.values[j].first), 10.5f, vk::kInkMuted, true));
                    cell->addView(vk::makeLabel(p.values[j].second, 13.5f, vk::kInk, true));
                    row->addView(cell);
                }
                if (i + 1 >= p.values.size()) {
                    row->addView(growSpacer());
                }
                card->addView(row);
            }
        }
        botsList_->addView(card);
    }
}

void AlkuoneActivity::startBotsFetch(bool announce) {
    if (botsBusy_ || botsApplyingBusy_) {
        return;
    }
    if (isEpicMode(config_)) {
        cu::notify("Bot presets are available with a local account", cu::Toast::Info);
        refreshBotPresetsPage();
        return;
    }
    if (!netConnected()) {
        if (bots_.presets.empty()) {
            const cache::BotsSnapshot snap = cache::loadBots();
            if (snap.valid) {
                bots_.presets = snap.presets;
                bots_.activeId = snap.activeId;
                bots_.ok = true;
                botsFromCache_ = true;
                botsCacheText_ = snap.updatedText;
                botsFetched_ = true;
                botsError_.clear();
                bots_.unsupported = false;
            } else if (botsError_.empty()) {
                botsError_ = "Offline · connect the Switch to Wi-Fi and start the backend";
            }
        }
        botsSig_.clear();
        refreshBotPresetsPage();
        if (announce) {
            cu::error("No connection", "Connect the Switch to Wi-Fi and start the backend to load bot presets.");
        }
        return;
    }
    botsBusy_ = true;
    botsError_.clear();
    botsNotice_.clear();
    botsSig_.clear();
    refreshBotPresetsPage();
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    std::thread([this, alive, cfg]() {
        BotsPresets res;
        try {
            res = mcpBotsPresets(cfg);
        } catch (...) {
            res.error = "Request failed";
        }
        a::sync([this, alive, res]() {
            if (alive.expired()) {
                return;
            }
            botsBusy_ = false;
            botsFetched_ = true;
            if (res.ok) {
                bots_ = res;
                botsError_.clear();
                botsFromCache_ = false;
                cache::BotsSnapshot snap;
                snap.updated = static_cast<long long>(std::time(nullptr));
                snap.activeId = bots_.activeId;
                snap.presets = bots_.presets;
                if (cache::saveBots(snap)) {
                    const cache::BotsSnapshot saved = cache::loadBots();
                    if (saved.valid) {
                        botsCacheText_ = saved.updatedText;
                    }
                } else {
                    addLog(LogSource::LAUNCHER, "[E-CACHE-01] Cache: bot presets write error");
                }
                addLog(LogSource::BACKEND, "Bot presets: " + std::to_string(bots_.presets.size()) +
                                               " preset(s), active " +
                                               (bots_.activeId.empty() ? std::string("none") : bots_.activeId));
            } else if (res.unsupported) {
                bots_ = res;
                botsError_.clear();
                botsFromCache_ = false;
                addLog(LogSource::BACKEND, "Bot presets: not provided by backend");
            } else {
                botsError_ = res.error.empty() ? std::string("No answer from the backend") : res.error;
                addLog(LogSource::BACKEND, "Bot presets unavailable: " + botsError_);
            }
            botsSig_.clear();
            refreshBotPresetsPage();
            a::Application::requestRedraw();
        });
    }).detach();
}

void AlkuoneActivity::startBotsApply(const std::string& id) {
    if (botsApplyingBusy_ || botsBusy_) {
        return;
    }
    if (isEpicMode(config_)) {
        cu::error("Bot preset", "Bot presets are available with a local account.");
        return;
    }
    std::string name = id;
    for (const auto& p : bots_.presets) {
        if (p.id == id) {
            name = p.name;
            break;
        }
    }
    if (bots_.activeId == id) {
        cu::notify("Preset already active: " + name, cu::Toast::Info);
        return;
    }
    if (!netConnected()) {
        cu::error("No connection", "Connect the Switch to Wi-Fi and start the backend to apply a preset.");
        return;
    }
    botsApplyingBusy_ = true;
    botsError_.clear();
    botsNotice_.clear();
    botsSig_.clear();
    addLog(LogSource::BACKEND, "Bot preset apply: " + id);
    refreshBotPresetsPage();
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    std::thread([this, alive, cfg, id, name]() {
        std::string activeId;
        std::string err;
        bool ok = false;
        try {
            ok = mcpBotsApply(cfg, id, activeId, err);
        } catch (...) {
            err = "Request failed";
        }
        a::sync([this, alive, ok, id, name, activeId, err]() {
            if (alive.expired()) {
                return;
            }
            botsApplyingBusy_ = false;
            if (ok) {
                bots_.activeId = activeId.empty() ? id : activeId;
                for (auto& p : bots_.presets) {
                    p.active = (p.id == bots_.activeId);
                }
                botsFromCache_ = false;
                cache::BotsSnapshot snap;
                snap.updated = static_cast<long long>(std::time(nullptr));
                snap.activeId = bots_.activeId;
                snap.presets = bots_.presets;
                if (cache::saveBots(snap)) {
                    const cache::BotsSnapshot saved = cache::loadBots();
                    if (saved.valid) {
                        botsCacheText_ = saved.updatedText;
                    }
                } else {
                    addLog(LogSource::LAUNCHER, "[E-CACHE-01] Cache: bot presets write error");
                }
                botsNotice_ = "Active preset: " + name + " · the backend uses it at the next match launch";
                addLog(LogSource::BACKEND, "Bot preset applied: " + id);
                cu::notify("Preset applied: " + name + " (next match)", cu::Toast::Done);
            } else {
                botsError_ = err.empty() ? std::string("The backend refused the preset") : err;
                addLog(LogSource::BACKEND, "Bot preset apply failed: " + botsError_);
                cu::error("Bot preset", botsError_);
            }
            botsSig_.clear();
            refreshBotPresetsPage();
            a::Application::requestRedraw();
        });
    }).detach();
}

// ---------------------------------------------------------------------------
// v1.0.0: settings toggles
// ---------------------------------------------------------------------------

void AlkuoneActivity::toggleSound() {
    config_.soundEnabled = !config_.soundEnabled;
    sound::setEnabled(config_.soundEnabled);
    addLog(LogSource::LAUNCHER, std::string("Navigation sounds: ") + (config_.soundEnabled ? "on" : "off"));
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] config.ini save error");
        cu::error("Configuration", "Cannot save to sdmc:/switch/Alkuone/config.ini.");
        return;
    }
    refreshAll();
    cu::notify(config_.soundEnabled ? "Navigation sounds on" : "Navigation sounds off", cu::Toast::Done);
}

void AlkuoneActivity::toggleAutoStartGameServer() {
    config_.autoStartGameServer = !config_.autoStartGameServer;
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] config.ini save error");
        cu::error("Game server", "Cannot save config.ini on the SD card.");
        return;
    }
    addLog(LogSource::BACKEND, std::string("Game server start with PLAY: ") +
                                  (config_.autoStartGameServer ? "on" : "off"));
    gameServerSig_.clear();
    refreshAll();
    cu::notify(config_.autoStartGameServer ? "The game server starts with PLAY"
                                           : "The game server no longer starts with PLAY",
               cu::Toast::Done);
}

// ---------------------------------------------------------------------------
// v1.1.0: Local API on the LAN
// ---------------------------------------------------------------------------

std::string AlkuoneActivity::localApiAddressText() const {
    const std::string ip = localSwitchIp();
    const std::string port = std::to_string(config_.localApiPort);
    if (ip.empty()) {
        return config_.localApiEnabled ? ("No Wi-Fi · port " + port) : ("port " + port);
    }
    return "http://" + ip + ":" + port;
}

void AlkuoneActivity::publishLocalApiState() {
    if (root_ == nullptr) {
        return;
    }
    const PlayerProfile* act = profilesLoaded_ ? findProfile(profiles_, profiles_.activeId) : nullptr;
    const bool locked = act != nullptr && act->hasPassword() &&
                        !(profileSessionId_ == act->id && !profileSessionPassword_.empty());
    const std::string gsState = gameServerStatus_.ok ? gameServerStatus_.state
                                                     : (isEpicMode(config_) ? "unavailable" : "unknown");
    Json root = Json::object();
    root["ok"] = true;
    root["name"] = "Alkuone";
    root["version"] = kAppVersion;
    root["accountType"] = isEpicMode(config_) ? "epic" : "local";
    Json profile = Json::object();
    if (isEpicMode(config_)) {
        profile["name"] = epicAuth_.valid() ? (epicAuth_.displayName.empty() ? std::string("Epic account") : epicAuth_.displayName)
                                             : std::string("");
        profile["signedIn"] = epicAuth_.valid();
    } else if (act != nullptr) {
        profile["id"] = act->id;
        profile["name"] = act->name;
        profile["username"] = locked ? act->username : effectiveUsername(config_);
        profile["passwordRequired"] = locked;
    }
    root["profile"] = std::move(profile);
    Json gs = Json::object();
    gs["state"] = gsState;
    gs["port"] = gameServerStatus_.port > 0 ? gameServerStatus_.port : config_.localServerPort;
    gs["players"] = gameServerStatus_.players;
    gs["maxPlayers"] = gameServerStatus_.maxPlayers;
    gs["startWithPlay"] = config_.autoStartGameServer;
    root["gameServer"] = std::move(gs);
    Json backend = Json::object();
    backend["online"] = mcpOnline_;
    backend["host"] = config_.serverIp;
    backend["port"] = config_.backendPort;
    root["backend"] = std::move(backend);
    Json shop = Json::object();
    shop["balance"] = shopBalance_;
    Json catalog = Json::array();
    for (const auto& item : shopItems_) {
        Json j = Json::object();
        j["id"] = item.id;
        j["name"] = item.name;
        j["price"] = item.price;
        j["rarity"] = item.rarity;
        j["owned"] = item.owned;
        catalog.push(std::move(j));
    }
    shop["catalog"] = std::move(catalog);
    root["shop"] = std::move(shop);
    Json launch = Json::object();
    launch["running"] = launchRunning_;
    launch["step"] = launchStepName_;
    root["launch"] = std::move(launch);
    Json api = Json::object();
    api["enabled"] = config_.localApiEnabled;
    api["port"] = config_.localApiPort;
    api["address"] = localApiAddressText();
    root["localApi"] = std::move(api);
    const std::string json = root.dump();
    if (json == localApiSig_) {
        return;
    }
    localApiSig_ = json;
    localapi::setStateJson(json);
}

void AlkuoneActivity::toggleLocalApi() {
    config_.localApiEnabled = !config_.localApiEnabled;
    localapi::setEnabled(config_.localApiEnabled);
    addLog(LogSource::LAUNCHER, std::string("Local API: ") + (config_.localApiEnabled ? "on" : "off") + " (port " +
                                     std::to_string(config_.localApiPort) + ")");
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "[E-CFG-02] config.ini save error");
        cu::error("Local API", "Cannot save config.ini on the SD card.");
        return;
    }
    refreshAll();
    cu::notify(config_.localApiEnabled ? "Local API on" : "Local API off (requests answer HTTP 403)", cu::Toast::Done);
}

void AlkuoneActivity::showLocalApiInfo() {
    const std::string ip = localSwitchIp();
    const std::string port = std::to_string(config_.localApiPort);
    const std::string base = ip.empty() ? ("http://<console-ip>:" + port) : ("http://" + ip + ":" + port);
    std::string text = std::string(config_.localApiEnabled ? "Enabled" : "Disabled") + " · port " + port + "\n";
    if (ip.empty()) {
        text += "Connect the console to Wi-Fi to get its address.\n";
    }
    text += "GET " + base + "/api/status: version, active profile, game server state, balance, catalog.\n";
    text += "POST " + base + "/api/launch: start the Play sequence on the console.\n";
    text += "When the Local API is off, every request answers HTTP 403 with a clear message.";
    cu::notice("globe", cu::Check::Info, "Local API", text);
}

// ---------------------------------------------------------------------------
// v1.1.0: Players & friends
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildPlayersPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    head->setGap(12.0f);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setAccentStrip(vk::kTeal, true);
    head->addView(vk::makeIconTile("users", vk::kTeal, 42.0f));
    auto* ht = new a::Box(a::Axis::COLUMN);
    ht->setGrow(1.0f);
    ht->setGap(2.0f);
    ht->addView(vk::makeKicker("PLAYERS & FRIENDS", vk::kTeal));
    playersSummaryLabel_ = vk::makeTitle("Not loaded", 18.0f, vk::kInk);
    ht->addView(playersSummaryLabel_);
    playersStatus_ = vk::makeLabel("Press Refresh players to load the players online on the backend.", 12.0f, vk::kInkSoft, true);
    ht->addView(playersStatus_);
    head->addView(ht);
    page->addView(head);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    playersList_ = new a::Box(a::Axis::COLUMN);
    playersList_->setGap(8.0f);
    playersList_->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    scroll->setContentView(playersList_);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    playersRefreshBtn_ = new vk::AuroraButton("Refresh players", true, "refresh", 44.0f);
    playersRefreshBtn_->setGrow(1.0f);
    playersRefreshBtn_->registerClickAction([this](a::View*) {
        startPlayersFetch(true);
        return true;
    });
    footer->addView(playersRefreshBtn_);
    auto* serverBtn = new vk::AuroraButton("Game server", false, "server", 44.0f);
    serverBtn->setWidth(190.0f);
    serverBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_GAMESERVER);
        focusLanding(PAGE_GAMESERVER);
        return true;
    });
    footer->addView(serverBtn);
    auto* backBtn = new vk::AuroraButton("Back", false, nullptr, 44.0f);
    backBtn->setWidth(128.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY);
        focusLanding(PAGE_PLAY);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

void AlkuoneActivity::startPlayersFetch(bool announce) {
    if (playersBusy_ || isEpicMode(config_)) {
        return;
    }
    if (!netConnected()) {
        playersError_ = "No connection";
        if (announce) {
            cu::notify("Offline: connect Wi-Fi to load the players", cu::Toast::Info);
        }
        refreshPlayersPage();
        return;
    }
    playersBusy_ = true;
    playersError_.clear();
    if (announce) {
        addLog(LogSource::BACKEND, "Players: refresh requested");
    }
    refreshPlayersPage();
    const Config cfg = config_;
    auto alive = root_->aliveToken();
    a::async([this, alive, cfg]() {
        PlayersList res = mcpPlayers(cfg);
        a::sync([this, alive, res]() {
            if (alive.expired()) {
                return;
            }
            playersBusy_ = false;
            playersFetched_ = true;
            players_ = res;
            if (res.ok) {
                playersError_.clear();
            } else if (res.unsupported) {
                playersError_.clear();
            } else {
                playersError_ = res.error.empty() ? std::string("Cannot load the players") : res.error;
            }
            addLog(LogSource::BACKEND, res.ok ? ("Players online: " + std::to_string(res.players.size()))
                                              : ("Players: " + (res.unsupported ? std::string("not provided by the backend") : playersError_)));
            refreshPlayersPage();
        });
    });
}

void AlkuoneActivity::refreshPlayersPage() {
    if (page_ != PAGE_PLAYERS) {
        return;
    }
    if (playersSummaryLabel_ != nullptr) {
        if (playersBusy_) {
            playersSummaryLabel_->setText("Loading players...");
        } else if (players_.ok) {
            playersSummaryLabel_->setText(std::to_string(players_.players.size()) +
                                          (players_.players.size() == 1 ? " player" : " players") + " on the backend");
        } else {
            playersSummaryLabel_->setText("No players loaded");
        }
    }
    std::string status;
    NVGcolor statusColor = vk::kInkSoft;
    const bool offline = !netConnected();
    if (playersBusy_) {
        status = "Loading the players online from the backend...";
        statusColor = vk::kIce;
    } else if (!playersError_.empty()) {
        status = "Error: " + playersError_ + (offline ? "" : " · Press Refresh players to try again.");
        statusColor = vk::kCoral;
    } else if (players_.unsupported) {
        status = "This backend does not expose the players list.";
        statusColor = vk::kAmber;
    } else if (players_.ok) {
        status = "Loaded from the backend · names and states refresh on demand";
        statusColor = vk::kTeal;
    } else if (offline) {
        status = "Offline · connect Wi-Fi to load the players from the backend.";
        statusColor = vk::kAmber;
    } else {
        status = "Press Refresh players to load the players online on the backend.";
    }
    if (playersStatus_ != nullptr) {
        playersStatus_->setText(status);
        playersStatus_->setTextColor(statusColor);
    }
    if (playersRefreshBtn_ != nullptr) {
        playersRefreshBtn_->setText(playersBusy_ ? "Loading..." : "Refresh players");
    }
    if (playersList_ == nullptr) {
        return;
    }
    std::string sig = std::string(playersBusy_ ? "b" : "-") + (players_.ok ? "o" : "-") +
                      (players_.unsupported ? "u" : "-") + "|" + playersError_ + "|" + (offline ? "1" : "0");
    for (const auto& p : players_.players) {
        sig += "|" + p.name + ":" + p.state + ":" + std::to_string(p.level) + ":" + p.platform;
    }
    if (sig == playersSig_) {
        return;
    }
    playersSig_ = sig;
    playersList_->clearViews(true);

    auto addEmptyCard = [this](const char* kicker, const char* title, const std::string& body,
                               const std::vector<std::string>& lines) {
        auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setJustifyContent(a::JustifyContent::CENTER);
        card->setPadding(20.0f, 26.0f, 20.0f, 26.0f);
        card->setGap(6.0f);
        card->addView(vk::makeKicker(kicker, vk::kTeal));
        card->addView(vk::makeDisplay(title, 26.0f, vk::kInk));
        auto* b = vk::makeLabel(body, 12.5f, vk::kInkSoft);
        b->setLineHeight(1.35f);
        card->addView(b);
        for (const auto& line : lines) {
            auto* l = vk::makeLabel(line, 11.5f, vk::kInkMuted);
            l->setLineHeight(1.3f);
            card->addView(l);
        }
        playersList_->addView(card);
    };

    if (!players_.ok || players_.players.empty()) {
        if (playersBusy_) {
            addEmptyCard("PLAYERS & FRIENDS", "LOADING PLAYERS",
                         "Reading the players online from the backend...", {});
        } else if (players_.unsupported) {
            addEmptyCard("PLAYERS NOT PROVIDED", "NO PLAYER LIST",
                         "This backend does not expose the players route yet.",
                         { "Expected API on the local backend:",
                           "GET /api/players with a list of {\"name\": \"...\", \"state\": \"online|in_lobby|in_match|away\", \"level\": 12, \"platform\": \"Switch\"}." });
        } else if (!playersError_.empty()) {
            addEmptyCard("PLAYERS & FRIENDS", "CANNOT LOAD PLAYERS",
                         offline ? "Connect the Switch to Wi-Fi and start the backend, then press Refresh players."
                                 : (playersError_ + "\nPress Refresh players to try again."),
                         { "The backend lists its online players on GET /api/players." });
        } else if (players_.ok) {
            addEmptyCard("PLAYERS & FRIENDS", "NOBODY ONLINE",
                         "No player is connected to the backend right now.",
                         { "Press Refresh players after a match starts or a friend joins." });
        } else {
            addEmptyCard("PLAYERS & FRIENDS", "NO PLAYERS YET",
                         offline ? "Connect the Switch to Wi-Fi to load the players."
                                 : "Press Refresh players to load the players online on the backend.",
                         { "Each player is shown with their name, their state and their level." });
        }
        return;
    }

    for (const auto& p : players_.players) {
        NVGcolor accent = vk::kTeal;
        if (p.state == "in match") {
            accent = vk::kGold;
        } else if (p.state == "in lobby") {
            accent = vk::kIce;
        } else if (p.state == "away") {
            accent = vk::kAmber;
        } else if (p.state == "offline") {
            accent = vk::kInkMuted;
        }
        auto* card = new vk::Panel(10.0f, false, a::Axis::ROW);
        card->setPadding(10.0f, 16.0f, 10.0f, 16.0f);
        card->setGap(12.0f);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setAccentStrip(accent, true);
        card->addView(vk::makeIconTile("user", accent, 36.0f));
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(2.0f);
        col->addView(vk::makeTitle(p.name, 16.0f, vk::kInk));
        std::string detail;
        if (p.level > 0) {
            detail += "Level " + std::to_string(p.level);
        }
        if (!p.platform.empty()) {
            if (!detail.empty()) {
                detail += " · ";
            }
            detail += p.platform;
        }
        if (detail.empty()) {
            detail = "Connected to the local backend";
        }
        col->addView(vk::makeLabel(detail, 11.5f, vk::kInkSoft, true));
        card->addView(col);
        std::string label;
        for (char c : p.state) {
            label += c;
        }
        if (!label.empty()) {
            label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
        } else {
            label = "Online";
        }
        card->addView(new vk::StatusPill(label, accent));
        playersList_->addView(card);
    }
}

// ---------------------------------------------------------------------------
// v1.1.0: Screenshot gallery
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildGalleryPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    head->setGap(12.0f);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setAccentStrip(vk::kIce, true);
    head->addView(vk::makeIconTile("shelf", vk::kIce, 42.0f));
    auto* ht = new a::Box(a::Axis::COLUMN);
    ht->setGrow(1.0f);
    ht->setGap(2.0f);
    ht->addView(vk::makeKicker("SCREENSHOT GALLERY", vk::kIce));
    gallerySummary_ = vk::makeTitle("No screenshots", 18.0f, vk::kInk);
    ht->addView(gallerySummary_);
    galleryStatus_ = vk::makeLabel("Press Capture screenshot to save a picture of this screen on the SD card.", 12.0f,
                                   vk::kInkSoft, true);
    ht->addView(galleryStatus_);
    head->addView(ht);
    page->addView(head);

    galleryPreviewCard_ = new vk::Panel(10.0f, false, a::Axis::ROW);
    galleryPreviewCard_->setPadding(12.0f, 16.0f, 12.0f, 16.0f);
    galleryPreviewCard_->setGap(14.0f);
    galleryPreviewCard_->setAlignItems(a::AlignItems::CENTER);
    galleryPreviewCard_->setAccentStrip(vk::kGold, true);
    galleryPreviewImg_ = new vk::RoundedImage();
    galleryPreviewImg_->setWidth(420.0f);
    galleryPreviewImg_->setHeight(236.0f);
    galleryPreviewImg_->setCornerRadius(8.0f);
    galleryPreviewImg_->setScalingType(a::ImageScalingType::FILL);
    galleryPreviewImg_->setRing(vk::kLine, vk::kLine, 1.0f);
    galleryPreviewCard_->addView(galleryPreviewImg_);
    auto* pvCol = new a::Box(a::Axis::COLUMN);
    pvCol->setGrow(1.0f);
    pvCol->setGap(6.0f);
    pvCol->addView(vk::makeKicker("PREVIEW", vk::kGold));
    galleryPreviewInfo_ = vk::makeLabel("", 13.0f, vk::kInk);
    galleryPreviewInfo_->setLineHeight(1.3f);
    galleryPreviewInfo_->setGrow(1.0f);
    pvCol->addView(galleryPreviewInfo_);
    galleryPreviewClose_ = new vk::AuroraButton("Close preview", false, nullptr, 38.0f);
    galleryPreviewClose_->setWidth(190.0f);
    galleryPreviewClose_->registerClickAction([this](a::View*) {
        galleryPreviewName_.clear();
        galleryShownPreview_.clear();
        refreshGalleryPage();
        return true;
    });
    pvCol->addView(galleryPreviewClose_);
    galleryPreviewCard_->addView(pvCol);
    galleryPreviewCard_->setVisibility(a::Visibility::GONE);
    page->addView(galleryPreviewCard_);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    galleryList_ = new a::Box(a::Axis::COLUMN);
    galleryList_->setGap(8.0f);
    galleryList_->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    scroll->setContentView(galleryList_);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    galleryCaptureBtn_ = new vk::AuroraButton("Capture screenshot", true, "shelf", 44.0f);
    galleryCaptureBtn_->setGrow(1.0f);
    galleryCaptureBtn_->registerClickAction([this](a::View*) {
        startCaptureScreenshot();
        return true;
    });
    footer->addView(galleryCaptureBtn_);
    galleryRefreshBtn_ = new vk::AuroraButton("Refresh", false, "refresh", 44.0f);
    galleryRefreshBtn_->setWidth(160.0f);
    galleryRefreshBtn_->registerClickAction([this](a::View*) {
        galleryError_.clear();
        galleryNotice_.clear();
        refreshGalleryPage();
        return true;
    });
    footer->addView(galleryRefreshBtn_);
    auto* backBtn = new vk::AuroraButton("Back", false, nullptr, 44.0f);
    backBtn->setWidth(128.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY);
        focusLanding(PAGE_PLAY);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

void AlkuoneActivity::startCaptureScreenshot() {
    if (galleryCapturing_) {
        return;
    }
    galleryCapturing_ = true;
    galleryError_.clear();
    galleryNotice_.clear();
    refreshGalleryPage();
    auto alive = root_->aliveToken();
    a::async([this, alive]() {
        std::string name;
        std::string err;
        const bool ok = gallery::captureScreen(name, err);
        a::sync([this, alive, ok, name, err]() {
            if (alive.expired()) {
                return;
            }
            galleryCapturing_ = false;
            if (ok) {
                galleryNotice_ = "Screenshot saved: " + name;
                galleryPreviewName_ = name;
                galleryShownPreview_.clear();
                cu::notify("Screenshot saved: " + name, cu::Toast::Done);
            } else {
                galleryError_ = err;
                addLog(LogSource::LAUNCHER, "Screenshot failed: " + err);
                cu::error("Screenshots", err);
            }
            refreshGalleryPage();
        });
    });
}

void AlkuoneActivity::selectScreenshot(const std::string& name) {
    galleryPreviewName_ = name;
    galleryNotice_.clear();
    galleryError_.clear();
    refreshGalleryPage();
}

void AlkuoneActivity::deleteScreenshot(const std::string& name) {
    bool removed = false;
    for (const auto& c : galleryCaptures_) {
        if (c.name == name) {
            removed = gallery::deleteCapture(c);
            break;
        }
    }
    if (removed) {
        if (galleryPreviewName_ == name) {
            galleryPreviewName_.clear();
            galleryShownPreview_.clear();
        }
        galleryNotice_ = "Screenshot deleted: " + name;
        galleryError_.clear();
        cu::notify("Screenshot deleted", cu::Toast::Done);
    } else {
        galleryError_ = "Cannot delete " + name + " from the SD card.";
        cu::error("Screenshots", galleryError_);
    }
    refreshGalleryPage();
}

void AlkuoneActivity::refreshGalleryPage() {
    if (page_ != PAGE_GALLERY) {
        return;
    }
    galleryCaptures_ = gallery::listCaptures();
    const gallery::Capture* preview = nullptr;
    for (const auto& c : galleryCaptures_) {
        if (c.name == galleryPreviewName_) {
            preview = &c;
            break;
        }
    }
    if (preview == nullptr) {
        galleryPreviewName_.clear();
        galleryShownPreview_.clear();
    }
    long long totalBytes = 0;
    for (const auto& c : galleryCaptures_) {
        totalBytes += c.bytes;
    }
    if (gallerySummary_ != nullptr) {
        if (galleryCaptures_.empty()) {
            gallerySummary_->setText("No screenshots");
        } else {
            gallerySummary_->setText(std::to_string(galleryCaptures_.size()) +
                                     (galleryCaptures_.size() == 1 ? " screenshot" : " screenshots") + " · " +
                                     formatBytes(totalBytes) + " on the SD card");
        }
    }
    std::string status;
    NVGcolor statusColor = vk::kInkSoft;
    if (galleryCapturing_) {
        status = "Capturing the screen...";
        statusColor = vk::kIce;
    } else if (!galleryError_.empty()) {
        status = "Error: " + galleryError_;
        statusColor = vk::kCoral;
    } else if (!galleryNotice_.empty()) {
        status = galleryNotice_;
        statusColor = vk::kTeal;
    } else if (galleryCaptures_.empty()) {
        status = "Press Capture screenshot to save a picture of this screen on the SD card.";
    } else {
        status = "Saved in sdmc:/switch/Alkuone/screenshots · View opens a preview, Delete asks for confirmation";
    }
    if (galleryStatus_ != nullptr) {
        galleryStatus_->setText(status);
        galleryStatus_->setTextColor(statusColor);
    }
    if (galleryCaptureBtn_ != nullptr) {
        galleryCaptureBtn_->setText(galleryCapturing_ ? "Capturing..." : "Capture screenshot");
    }
    if (galleryPreviewCard_ != nullptr && galleryPreviewImg_ != nullptr && galleryPreviewInfo_ != nullptr) {
        const bool show = preview != nullptr;
        galleryPreviewCard_->setVisibility(show ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (show) {
            if (galleryShownPreview_ != preview->name) {
                galleryShownPreview_ = preview->name;
                galleryPreviewImg_->setImageFromFile(preview->path);
            }
            galleryPreviewInfo_->setText(preview->name + "\nSaved " + preview->date + " · " + formatBytes(preview->bytes) +
                                         "\nsdmc:/switch/Alkuone/screenshots/" + preview->name);
        }
    }
    if (galleryList_ == nullptr) {
        return;
    }
    std::string sig = std::string(galleryCapturing_ ? "c" : "-") + (galleryCapturing_ ? "1" : "0") + "|" +
                      galleryError_ + "|" + galleryPreviewName_;
    for (const auto& c : galleryCaptures_) {
        sig += "|" + c.name + ":" + std::to_string(c.bytes);
    }
    if (sig == gallerySig_) {
        return;
    }
    gallerySig_ = sig;
    galleryList_->clearViews(true);

    if (galleryCaptures_.empty()) {
        auto* card = new vk::Panel(12.0f, false, a::Axis::COLUMN);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setJustifyContent(a::JustifyContent::CENTER);
        card->setPadding(20.0f, 26.0f, 20.0f, 26.0f);
        card->setGap(6.0f);
        card->addView(vk::makeKicker("SCREENSHOTS", vk::kIce));
        card->addView(vk::makeDisplay(galleryCapturing_ ? "CAPTURING..." : "NO SCREENSHOTS YET", 26.0f, vk::kInk));
        auto* b = vk::makeLabel(galleryCapturing_ ? "Saving a picture of the current screen on the SD card."
                                                  : "Press Capture screenshot to save a picture of this screen on the SD card.",
                                12.5f, vk::kInkSoft);
        b->setLineHeight(1.35f);
        card->addView(b);
        auto* l = vk::makeLabel("Files are stored in sdmc:/switch/Alkuone/screenshots as JPEG.", 11.5f, vk::kInkMuted);
        l->setLineHeight(1.3f);
        card->addView(l);
        galleryList_->addView(card);
        return;
    }

    for (const auto& c : galleryCaptures_) {
        auto* card = new vk::Panel(10.0f, true, a::Axis::ROW);
        card->setPadding(10.0f, 14.0f, 10.0f, 14.0f);
        card->setGap(14.0f);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setAccentStrip(galleryPreviewName_ == c.name ? vk::kGold : vk::kIce, true);
        auto* thumb = new vk::RoundedImage();
        thumb->setWidth(176.0f);
        thumb->setHeight(99.0f);
        thumb->setCornerRadius(6.0f);
        thumb->setScalingType(a::ImageScalingType::FILL);
        thumb->setRing(vk::kLine, vk::kLine, 1.0f);
        thumb->setImageFromFileAsync(c.path);
        card->addView(thumb);
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(3.0f);
        col->addView(vk::makeTitle(c.name, 15.0f, vk::kInk));
        col->addView(vk::makeLabel("Saved " + c.date + " · " + formatBytes(c.bytes), 12.0f, vk::kInkSoft, true));
        col->addView(vk::makeLabel(galleryPreviewName_ == c.name ? "Showing in the preview above" : "JPEG · SD card",
                                   11.0f, vk::kInkMuted, true));
        card->addView(col);
        const std::string name = c.name;
        const bool viewing = galleryPreviewName_ == c.name;
        auto* viewBtn = new vk::AuroraButton(viewing ? "Viewing" : "View", !viewing, "eye", 36.0f);
        viewBtn->setWidth(140.0f);
        viewBtn->registerClickAction([this, name](a::View*) {
            selectScreenshot(name);
            return true;
        });
        card->addView(viewBtn);
        auto* delBtn = new vk::AuroraButton("Delete", false, "trash", 36.0f);
        delBtn->setWidth(140.0f);
        delBtn->registerClickAction([this, name](a::View*) {
            auto alive = root_->aliveToken();
            cu::confirm_danger("Delete " + name + " from the SD card? This cannot be undone.", "Delete screenshot",
                               [this, alive, name]() {
                                   if (alive.expired()) {
                                       return;
                                   }
                                   deleteScreenshot(name);
                               });
            return true;
        });
        card->addView(delBtn);
        galleryList_->addView(card);
    }
}

// ---------------------------------------------------------------------------
// Backup and restore page (v1.2.0)
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildBackupPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    page->setGap(10.0f);

    auto* head = new vk::Panel(12.0f, false, a::Axis::ROW);
    head->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    head->setGap(12.0f);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setAccentStrip(vk::kAmber, true);
    head->addView(vk::makeIconTile("save", vk::kAmber, 42.0f));
    auto* ht = new a::Box(a::Axis::COLUMN);
    ht->setGrow(1.0f);
    ht->setGap(2.0f);
    ht->addView(vk::makeKicker("BACKUP & RESTORE", vk::kAmber));
    ht->addView(vk::makeTitle("Save or restore your data", 18.0f, vk::kInk));
    backupStatus_ = vk::makeLabel("", 12.0f, vk::kInkSoft);
    backupStatus_->setLineHeight(1.3f);
    ht->addView(backupStatus_);
    head->addView(ht);
    page->addView(head);

    auto* actions = new a::Box(a::Axis::ROW);
    actions->setGap(10.0f);
    backupExportBtn_ = new vk::AuroraButton("Export backup", true, "download", 44.0f);
    backupExportBtn_->setGrow(1.0f);
    backupExportBtn_->registerClickAction([this](a::View*) {
        startBackupExport();
        return true;
    });
    actions->addView(backupExportBtn_);
    backupRefreshBtn_ = new vk::AuroraButton("Refresh list", false, "refresh", 44.0f);
    backupRefreshBtn_->setWidth(190.0f);
    backupRefreshBtn_->registerClickAction([this](a::View*) {
        backupNotice_.clear();
        backupSig_ = "\x01";
        refreshBackupPage();
        return true;
    });
    actions->addView(backupRefreshBtn_);
    page->addView(actions);

    auto* listHead = new a::Box(a::Axis::ROW);
    listHead->setAlignItems(a::AlignItems::CENTER);
    listHead->addView(vk::makeKicker("SAVED BACKUPS ON THE SD CARD", vk::kAmber));
    listHead->addView(growSpacer());
    backupCount_ = vk::makeLabel("", 11.5f, vk::kInkMuted, true);
    listHead->addView(backupCount_);
    page->addView(listHead);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    backupList_ = new a::Box(a::Axis::COLUMN);
    backupList_->setGap(8.0f);
    backupList_->setPadding(0.0f, 2.0f, 0.0f, 2.0f);
    scroll->setContentView(backupList_);
    page->addView(scroll);

    auto* footer = new a::Box(a::Axis::ROW);
    footer->setGap(10.0f);
    auto* note = vk::makeLabel("One dated file in sdmc:/switch/Alkuone/backup holds config.ini, profiles.json and the caches.",
                               11.5f, vk::kInkMuted, true);
    note->setGrow(1.0f);
    note->setHorizontalAlign(a::HorizontalAlign::RIGHT);
    footer->addView(note);
    auto* backBtn = new vk::AuroraButton("Back", false, nullptr, 44.0f);
    backBtn->setWidth(128.0f);
    backBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_SETTINGS);
        focusLanding(PAGE_SETTINGS);
        return true;
    });
    footer->addView(backBtn);
    page->addView(footer);
    return page;
}

void AlkuoneActivity::refreshBackupPage() {
    if (page_ != PAGE_BACKUP) {
        return;
    }
    backups_ = backup::list();
    if (backupStatus_ != nullptr) {
        if (backupBusy_) {
            backupStatus_->setText(backupNotice_.empty() ? "Working..." : backupNotice_);
            backupStatus_->setTextColor(vk::kIce);
        } else if (!backupNotice_.empty()) {
            backupStatus_->setText(backupNotice_);
            backupStatus_->setTextColor(vk::kInkSoft);
        } else {
            backupStatus_->setText("Export writes your configuration, profiles and caches in one dated file. Restore replaces them with the chosen file.");
            backupStatus_->setTextColor(vk::kInkSoft);
        }
    }
    if (backupExportBtn_ != nullptr) {
        backupExportBtn_->setText(backupBusy_ ? "Working..." : "Export backup");
    }
    if (backupRefreshBtn_ != nullptr) {
        backupRefreshBtn_->setText("Refresh list");
    }
    long long total = 0;
    for (const auto& b : backups_) {
        total += b.bytes > 0 ? b.bytes : 0;
    }
    if (backupCount_ != nullptr) {
        if (backups_.empty()) {
            backupCount_->setText("No backup yet");
        } else {
            backupCount_->setText(std::to_string(backups_.size()) + (backups_.size() == 1 ? " backup · " : " backups · ") +
                                  formatBytes(total));
        }
    }
    if (backupList_ == nullptr) {
        return;
    }
    std::string sig = std::string(backupBusy_ ? "b" : "-") + backupNotice_ + "|";
    for (const auto& b : backups_) {
        sig += b.name + ":" + b.appVersion + ":" + std::to_string(b.bytes) + "|";
    }
    if (sig == backupSig_) {
        return;
    }
    backupSig_ = sig;
    backupList_->clearViews(true);
    if (backups_.empty()) {
        auto* card = new vk::Panel(10.0f, false, a::Axis::COLUMN);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setPadding(18.0f, 22.0f, 18.0f, 22.0f);
        card->setGap(6.0f);
        card->addView(vk::makeDisplay("NO BACKUP YET", 24.0f, vk::kInk));
        auto* text = vk::makeLabel("Press Export backup to save config.ini, profiles.json and the caches in one dated file on the SD card.",
                                   12.5f, vk::kInkSoft);
        text->setLineHeight(1.35f);
        text->setHorizontalAlign(a::HorizontalAlign::CENTER);
        card->addView(text);
        backupList_->addView(card);
        return;
    }
    for (const auto& b : backups_) {
        const bool newer = backup::isNewerVersion(b.appVersion);
        auto* card = new vk::Panel(8.0f, false, a::Axis::ROW);
        card->setPadding(10.0f, 14.0f, 10.0f, 14.0f);
        card->setGap(12.0f);
        card->setAlignItems(a::AlignItems::CENTER);
        card->setAccentStrip(newer ? vk::kAmber : vk::kTeal, true);
        card->addView(vk::makeIconTile("save", newer ? vk::kAmber : vk::kTeal, 36.0f));
        auto* col = new a::Box(a::Axis::COLUMN);
        col->setGrow(1.0f);
        col->setGap(2.0f);
        col->addView(vk::makeTitle(dateTimeText(b.created) + "  ·  Alkuone " + b.appVersion, 15.5f, vk::kInk));
        std::string detail = std::to_string(b.profiles) + (b.profiles == 1 ? " profile" : " profiles") + " · " +
                             std::to_string(b.cacheFiles) + " cache file(s) · " + std::to_string(b.keyartFiles) +
                             " key art file(s) · " + formatBytes(b.bytes);
        col->addView(vk::makeLabel(detail, 11.5f, vk::kInkSoft, true));
        if (newer) {
            col->addView(vk::makeLabel("Newer than this Alkuone " + std::string(kAppVersion) + " · restore is refused", 11.5f,
                                       vk::kAmber, true));
        }
        card->addView(col);
        if (newer) {
            card->addView(new vk::StatusPill("Newer", vk::kAmber));
        }
        auto* restoreBtn = new vk::AuroraButton("Restore", false, "restore", 36.0f);
        restoreBtn->setWidth(150.0f);
        const backup::BackupInfo info = b;
        restoreBtn->registerClickAction([this, info](a::View*) {
            confirmRestoreBackup(info);
            return true;
        });
        card->addView(restoreBtn);
        backupList_->addView(card);
    }
}

std::string AlkuoneActivity::backupContentsText(const backup::BackupInfo& info) const {
    std::string out;
    if (info.hasConfig) {
        out += "• config.ini: settings, backend slots, account and theme\n";
    }
    if (info.hasProfiles) {
        out += "• profiles.json: " + std::to_string(info.profiles) + (info.profiles == 1 ? " profile" : " profiles") + "\n";
    }
    out += "• App cache: " + std::to_string(info.cacheFiles) + (info.cacheFiles == 1 ? " file" : " files") + "\n";
    out += "• Key art cache: " + std::to_string(info.keyartFiles) + (info.keyartFiles == 1 ? " file" : " files");
    return out;
}

void AlkuoneActivity::confirmRestoreBackup(const backup::BackupInfo& info) {
    if (backupBusy_) {
        return;
    }
    if (backup::isNewerVersion(info.appVersion)) {
        addLog(LogSource::LAUNCHER, "Backup refused (newer version): " + info.name + " · Alkuone " + info.appVersion);
        cu::error("Restore backup", backup::newerMessage(info.appVersion));
        return;
    }
    const std::string body = "Restore this backup?\n\nBackup: " + info.name + "\nMade with Alkuone " + info.appVersion + " on " +
                             dateTimeText(info.created) + " (" + formatBytes(info.bytes) + ")\n\nIt replaces on the SD card:\n" +
                             backupContentsText(info) +
                             "\n\nSettings, profiles and caches return to this backup. Everything else (patches, Epic sign-in, Fortnite files, screenshots) is kept.";
    auto alive = root_->aliveToken();
    cu::confirm_danger(body, "Restore", [this, alive, info]() {
        if (alive.expired()) {
            return;
        }
        restoreBackupNow(info);
    });
}

void AlkuoneActivity::startBackupExport() {
    if (backupBusy_) {
        return;
    }
    backupBusy_ = true;
    backupNotice_ = "Exporting config, profiles and caches...";
    backupSig_ = "\x01";
    refreshBackupPage();
    auto alive = root_->aliveToken();
    std::thread([this, alive]() {
        const backup::ExportResult res = backup::exportNow();
        a::sync([this, alive, res]() {
            if (alive.expired()) {
                return;
            }
            backupBusy_ = false;
            if (res.ok) {
                addLog(LogSource::LAUNCHER, "Backup exported: " + res.path);
                backupNotice_ = "Backup saved: " + baseName(res.path);
                cu::notify("Backup saved on the SD card", cu::Toast::Done);
            } else {
                addLog(LogSource::LAUNCHER, "Backup export failed: " + res.error);
                backupNotice_ = res.error;
                cu::error("Backup", res.error);
            }
            backupSig_ = "\x01";
            refreshBackupPage();
        });
    }).detach();
}

void AlkuoneActivity::restoreBackupNow(const backup::BackupInfo& info) {
    if (backupBusy_) {
        return;
    }
    backupBusy_ = true;
    backupNotice_ = "Restoring " + info.name + "...";
    backupSig_ = "\x01";
    refreshBackupPage();
    auto alive = root_->aliveToken();
    std::thread([this, alive, info]() {
        const backup::RestoreResult res = backup::restore(info);
        a::sync([this, alive, res, info]() {
            if (alive.expired()) {
                return;
            }
            backupBusy_ = false;
            backupSig_ = "\x01";
            if (!res.ok) {
                addLog(LogSource::LAUNCHER, "Backup restore failed: " + res.error);
                backupNotice_ = res.error;
                refreshBackupPage();
                cu::error("Restore backup", res.error);
                return;
            }
            addLog(LogSource::LAUNCHER, "Backup restored: " + info.name + " (" + res.summary + ")");
            backupNotice_ = "Restored " + info.name + ": " + res.summary;
            reloadAfterRestore();
            cu::notify("Backup restored", cu::Toast::Done);
        });
    }).detach();
}

void AlkuoneActivity::reloadAfterRestore() {
    Config loaded;
    if (loaded.load()) {
        config_ = loaded;
    } else {
        config_ = Config{};
        config_.welcomeSeen = true;
    }
    profiles_ = loadProfiles();
    profilesLoaded_ = true;
    syncActiveProfileFromConfig();
    applyDisplayPrefs();
    sound::setEnabled(config_.soundEnabled);
    a::Application::setReduceMotion(config_.reduceMotion);
    if (!vk::motionEnabled()) {
        pageAnim_ = 1.0f;
    }
    localapi::setEnabled(config_.localApiEnabled);
    shopItems_.clear();
    shopLoaded_ = false;
    shopBusy_ = false;
    shopFromCache_ = false;
    shopOfflineCache_ = false;
    shopBalance_ = -1;
    shopLockerKnown_ = false;
    shopLocker_.clear();
    shopError_.clear();
    shopNotice_.clear();
    shopCacheText_.clear();
    shopSig_.clear();
    gameServers_.clear();
    gameServersFetched_ = false;
    gameServersFromCache_ = false;
    gameServersCacheText_.clear();
    gameServersError_.clear();
    gameServersSig_.clear();
    bots_ = BotsPresets{};
    botsFetched_ = false;
    botsFromCache_ = false;
    botsCacheText_.clear();
    botsError_.clear();
    botsNotice_.clear();
    botsSig_.clear();
    loadCaches();
    vk::clearMissingKeyart();
    vk::releaseKeyartLarge();
    rebuildUi();
}

} // namespace alkuone
