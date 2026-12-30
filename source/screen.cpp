#include "screen.hpp"

#include "fsutil.hpp"
#include "launch.hpp"
#include "paths.hpp"
#include "version.hpp"

#include <switch.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <initializer_list>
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

a::Box* makeStripCell(const char* kicker, a::Label*& valueOut, a::Label*& subOut) {
    auto* cell = new a::Box(a::Axis::COLUMN);
    cell->setGrow(1.0f);
    cell->setGap(3.0f);
    cell->addView(vk::makeKicker(kicker));
    valueOut = vk::makeTitle("—", 18.0f, vk::kInk);
    subOut   = vk::makeLabel("", 12.0f, vk::kInkSoft, true);
    cell->addView(valueOut);
    cell->addView(subOut);
    return cell;
}

a::Box* makeRule(float opacity = 1.0f) {
    auto* rule = new a::Box();
    rule->setHeight(1.0f);
    rule->setWidthPercentage(100.0f);
    rule->setBackgroundColor(nvgRGBA(0x2A, 0x3A, 0x50, static_cast<unsigned char>(255.0f * opacity)));
    rule->setFocusable(false);
    return rule;
}

} // namespace

AlkuoneActivity::AlkuoneActivity(std::string selfPath) : selfPath_(std::move(selfPath)) {
    addLog(LogSource::LAUNCHER, "AlkuoneActivity: constructor start");
    vk::initDisplayFont();
    addLog(LogSource::LAUNCHER, std::string("Alkuone ") + kAppVersion + " (data " + kDataVersion + ")");
    if (!config_.load()) {
        addLog(LogSource::LAUNCHER, "config.ini not found or unreadable");
        config_.save();
        addLog(LogSource::LAUNCHER, "Premier lancement : config.ini créé");
    } else {
        addLog(LogSource::LAUNCHER, "config.ini loaded");
    }
    addLog(LogSource::LAUNCHER, "Config: server_ip=" + config_.serverIp +
                                     " backend_port=" + std::to_string(config_.backendPort) +
                                     " ws_port=" + std::to_string(config_.wsPort) +
                                     " ota_repo=" + (trim(config_.otaRepo).empty() ? "(none)" : trim(config_.otaRepo)) +
                                     " language=" + config_.language +
                                     " profile_created=" + (config_.profileCreated ? "true" : "false"));
    addLog(LogSource::LAUNCHER, std::string("SD files: config=") + (fileExists(kConfigPath) ? "ok" : "missing") +
                                     " self=" + (fileExists(selfPath_) ? "ok" : "missing") +
                                     " log=" + (fileExists(joinPath(kAppDir, "alkuone.log")) ? "ok" : "missing"));
    addLog(LogSource::LAUNCHER, std::string("romfs: fortnite_ips=") + (dirExists(kRomfsFortniteDir) ? "ok" : "missing") +
                                     " ca=" + (dirExists(kRomfsCaDir) ? "ok" : "missing") +
                                     " nifm=" + (dirExists(kRomfsNifmDir) ? "ok" : "missing"));
    epicAuth_ = loadEpicAuth();
    addLog(LogSource::LAUNCHER, std::string("Compte Epic : ") + (epicAuth_.valid() ? "connecte" : "non connecte"));
    addLog(LogSource::LAUNCHER, std::string("Alkuone ") + kAppVersion + " initialisé");
    addLog(LogSource::BACKEND, "Backend configuré : " + config_.serverIp + ":" + std::to_string(config_.backendPort));

    pageTitles_[PAGE_PLAY]         = "JOUER";
    pageTitles_[PAGE_SERVERS]      = "SERVEURS";
    pageTitles_[PAGE_BACKEND]      = "BACKEND";
    pageTitles_[PAGE_LOGS]         = "LOGS";
    pageTitles_[PAGE_INFO]         = "INFO";
    pageTitles_[PAGE_SETTINGS]     = "PARAMÈTRES";
    pageTitles_[PAGE_PLAY_OPTIONS] = "OPTIONS DE JEU";
    pageTitles_[PAGE_PATCHES]      = "PATCHS & PROXY";
    pageTitles_[PAGE_OTA]          = "MISE À JOUR OTA";
    pageTitles_[PAGE_PROFILE]      = "PROFIL";
    pageTitles_[PAGE_EPIC]         = "COMPTE EPIC";
    pageTitles_[PAGE_VERSIONS]     = "VERSION FORTNITE";
    pageTitles_[PAGE_SEARCH]       = "RECHERCHE";

    addLog(LogSource::LAUNCHER, "Building root shell");
    root_          = new vk::Shell();
    addLog(LogSource::LAUNCHER, "Building main layout");
    mainLayout_    = buildMainLayout();
    addLog(LogSource::LAUNCHER, "Building onboarding");
    onboardingBox_ = buildOnboarding();
    root_->addView(mainLayout_);
    root_->addView(onboardingBox_);

    const bool needOnboarding = !config_.profileCreated;
    addLog(LogSource::LAUNCHER, needOnboarding ? "Showing onboarding (no profile yet)"
                                               : "Showing main layout");
    mainLayout_->setVisibility(needOnboarding ? a::Visibility::GONE : a::Visibility::VISIBLE);
    onboardingBox_->setVisibility(needOnboarding ? a::Visibility::VISIBLE : a::Visibility::GONE);

    // Aurore calls setContentView(createContentView()) when the activity is pushed.
    // Do not call setContentView here: the second call would delete the tree.
    addLog(LogSource::LAUNCHER, "Vue racine definie");

    root_->registerAction("Retour", a::BUTTON_B, [this](a::View*) {
        if (!config_.profileCreated) {
            return false;
        }
        if (page_ == PAGE_SEARCH) {
            showPage(searchReturnPage_);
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

    // Controller shortcuts: Y opens the quick search, X runs the page's main
    // action, L/R move between the six sidebar sections.
    root_->registerAction("Recherche rapide", a::BUTTON_Y, [this](a::View*) {
        if (!config_.profileCreated) {
            return false;
        }
        openQuickSearch();
        return true;
    }, true);
    root_->registerAction("Action rapide", a::BUTTON_X, [this](a::View*) {
        if (!config_.profileCreated) {
            return false;
        }
        contextAction();
        return true;
    }, true);
    root_->registerAction("Section précédente", a::BUTTON_LB, [this](a::View*) {
        if (!config_.profileCreated) {
            return false;
        }
        cycleSection(-1);
        return true;
    }, true);
    root_->registerAction("Section suivante", a::BUTTON_RB, [this](a::View*) {
        if (!config_.profileCreated) {
            return false;
        }
        cycleSection(1);
        return true;
    }, true);

    addLog(LogSource::LAUNCHER, "AlkuoneActivity: showing first page");
    showPage(PAGE_PLAY);
    addLog(LogSource::LAUNCHER, "AlkuoneActivity: constructor done");
}

void AlkuoneActivity::willAppear(bool resetState) {
    a::Activity::willAppear(resetState);
    if (bootChecked_) {
        return;
    }
    bootChecked_ = true;
    addLog(LogSource::LAUNCHER, "Affichage de l'ecran d'accueil");
    refreshAll();
    addLog(LogSource::LAUNCHER, "Donnees rafraichies");
    if (config_.autoUpdateCheck && !trim(config_.otaRepo).empty() && isValidOtaRepo(config_.otaRepo)) {
        startOtaCheck(false);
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
    wm->setImageFromRes("img/alkuone_wordmark.png");
    wm->setWidth(148.0f);
    wm->setHeight(40.0f);
    wm->setScalingType(a::ImageScalingType::FIT);
    titleCol->addView(wm);
    titleCol->addView(vk::makeKicker("PREMIER LANCEMENT · PROFIL REBOOT", vk::kGold));
    head->addView(titleCol);
    card->addView(head);

    auto* rule = makeRule(0.8f);
    card->addView(rule);

    card->addView(vk::makeTitle("Crée ton profil", 22.0f, vk::kInk));
    card->addView(vk::makeLabel("Ce compte local est envoyé au backend Reboot. Le mode serveur Epic officiel utilise ton compte Epic Games.",
                                12.5f, vk::kInkSoft));

    auto* userRow = new vk::Panel(8.0f, true);
    userRow->setHeight(64.0f);
    userRow->setPadding(0.0f, 16.0f, 0.0f, 14.0f);
    userRow->setGap(13.0f);
    userRow->addView(vk::makeIconTile("user", vk::kAccent, 36.0f));
    auto* ut = new a::Box(a::Axis::COLUMN);
    ut->setGrow(1.0f);
    ut->setGap(1.0f);
    ut->addView(vk::makeTitle("Nom du compte", 15.0f, vk::kInk));
    ut->addView(vk::makeLabel("Affiché dans le lanceur et envoyé au backend", 11.5f, vk::kInkMuted, true));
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
    passRow->setHeight(64.0f);
    passRow->setPadding(0.0f, 16.0f, 0.0f, 14.0f);
    passRow->setGap(13.0f);
    passRow->addView(vk::makeIconTile("lock", vk::kAccent, 36.0f));
    auto* pt = new a::Box(a::Axis::COLUMN);
    pt->setGrow(1.0f);
    pt->setGap(1.0f);
    pt->addView(vk::makeTitle("Mot de passe (optionnel)", 15.0f, vk::kInk));
    pt->addView(vk::makeLabel("Vide = compte local @projectreboot.dev", 11.5f, vk::kInkMuted, true));
    passRow->addView(pt);
    onbPassVal_ = vk::makeTitle("(défaut)", 14.5f, vk::kInk);
    passRow->addView(onbPassVal_);
    passRow->addView(chevron());
    passRow->registerClickAction([this](a::View*) {
        editPassword(true);
        return true;
    });
    card->addView(passRow);

    auto* submitBtn = new vk::AuroraButton("Créer mon profil et continuer", true, "check", 54.0f);
    submitBtn->setMarginTop(4.0f);
    submitBtn->registerClickAction([this](a::View*) {
        finishOnboarding();
        return true;
    });
    card->addView(submitBtn);

    card->addView(vk::makeLabel("Modifiable à tout moment dans Profil ou Paramètres.", 11.5f, vk::kInkMuted, true));
    outer->addView(card);
    return outer;
}

void AlkuoneActivity::finishOnboarding() {
    if (trim(config_.username).empty()) {
        config_.username = "Player";
    }
    config_.profileCreated = true;
    if (!config_.save()) {
        cu::error("Profil", "Impossible d'enregistrer config.ini sur la carte SD.");
        return;
    }
    addLog(LogSource::LAUNCHER, "Profil créé : " + effectiveUsername(config_));
    onboardingBox_->setVisibility(a::Visibility::GONE);
    mainLayout_->setVisibility(a::Visibility::VISIBLE);
    refreshAll();
    cu::notify("Profil créé : " + effectiveUsername(config_), cu::Toast::Done);
    showPage(PAGE_PLAY);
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
    wordmark->setImageFromRes("img/alkuone_wordmark.png");
    wordmark->setWidth(118.0f);
    wordmark->setHeight(32.0f);
    wordmark->setScalingType(a::ImageScalingType::FIT);
    names->addView(wordmark);
    names->addView(vk::makeKicker("SWITCH LAUNCHER"));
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
    searchCard->addView(vk::makeLabel("Trouver un réglage", 13.0f, vk::kInkMuted, true));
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
    static const char* kIcons[kNavCount] = { "gamepad", "search", "server", "code", "info", "settings" };
    static const char* kLabels[kNavCount] = { "Jouer", "Serveurs", "Backend", "Logs", "Info", "Paramètres" };
    for (int i = 0; i < kNavCount; ++i) {
        nav_[i] = new vk::NavItem(kIcons[i], kLabels[i], [this, i]() { showPage(i); });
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
    netPill_ = new vk::StatusPill("Hors ligne", vk::kAmber);
    netRow->addView(netPill_);
    netRow->addView(growSpacer());
    netRow->addView(vk::makeLabel(std::string("v") + kAppVersion, 11.5f, vk::kInkMuted, true));
    bar->addView(netRow);

    hintActionLabel_ = vk::makeLabel("A : choisir   B : retour", 10.5f, vk::kInkMuted, true);
    bar->addView(hintActionLabel_);
    bar->addView(vk::makeLabel("L/R : sections   Y : recherche   + : quitter", 10.0f, vk::kInkMuted, true));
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
    titleLabel_ = vk::makeDisplay(pageTitles_[PAGE_PLAY], 42.0f, vk::kInk);
    top->addView(titleLabel_);
    top->addView(growSpacer());
    top->addView(new vk::StatusPill(std::string("v") + kAppVersion, vk::kAccent));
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
    auto* hero = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    hero->setAlignItems(a::AlignItems::STRETCH);
    hero->setPadding(18.0f, 22.0f, 16.0f, 22.0f);
    hero->setGap(12.0f);

    auto* upper = new a::Box(a::Axis::ROW);
    upper->setGap(24.0f);
    upper->setAlignItems(a::AlignItems::STRETCH);

    // Left column: kicker, Fortnite wordmark, mode selector, backend selector
    auto* leftCol = new a::Box(a::Axis::COLUMN);
    leftCol->setGrow(1.0f);
    leftCol->setGap(6.0f);
    heroKicker_ = vk::makeKicker("MODE DE JEU · SERVEUR PRIVÉ LOCAL", vk::kGold);
    leftCol->addView(heroKicker_);
    leftCol->addView(vk::makeDisplay("FORTNITE", 54.0f, vk::kInk));
    heroSub_ = vk::makeLabel("FortPatcher-NX · Toutes versions", 12.5f, vk::kInkSoft, true);
    leftCol->addView(heroSub_);

    auto* modeLabel = vk::makeKicker("MODE DE JEU");
    modeLabel->setMarginTop(8.0f);
    leftCol->addView(modeLabel);
    auto* modeRow = new a::Box(a::Axis::ROW);
    modeRow->setGap(8.0f);
    modeEpicBtn_ = new vk::AuroraButton("Serveur Epic officiel", false, "globe", 44.0f);
    modeEpicBtn_->setGrow(1.0f);
    modeEpicBtn_->registerClickAction([this](a::View*) {
        setPlayMode("epic");
        return true;
    });
    modeRow->addView(modeEpicBtn_);
    modeLocalBtn_ = new vk::AuroraButton("Serveur privé local", false, "server", 44.0f);
    modeLocalBtn_->setGrow(1.0f);
    modeLocalBtn_->registerClickAction([this](a::View*) {
        setPlayMode("local");
        return true;
    });
    modeRow->addView(modeLocalBtn_);
    leftCol->addView(modeRow);

    auto* pickLabel = vk::makeKicker("BACKEND LOCAL / COMPTE EPIC");
    pickLabel->setMarginTop(8.0f);
    leftCol->addView(pickLabel);
    auto* pickRow = new a::Box(a::Axis::ROW);
    pickRow->setGap(8.0f);
    playBackendBtn_ = new vk::AuroraButton("Backend actif", false, "server", 44.0f);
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

    auto* statusRow = new a::Box(a::Axis::ROW);
    statusRow->setAlignItems(a::AlignItems::CENTER);
    playStatusPill_ = new vk::StatusPill("À installer", vk::kAmber);
    statusRow->addView(playStatusPill_);
    rightCol->addView(statusRow);
    playStatusSub_ = vk::makeLabel("Installe les patchs avant de lancer", 12.0f, vk::kInkSoft, true);
    rightCol->addView(playStatusSub_);

    launchBtn_ = new vk::AuroraButton("JOUER", true, "gamepad", 66.0f);
    launchBtn_->registerClickAction([this](a::View*) {
        startLaunch();
        return true;
    });
    rightCol->addView(launchBtn_);

    playInstallBtn_ = new vk::AuroraButton("Installer patchs & proxy", false, "shield", 40.0f);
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
    playAvatarImg_ = new vk::RoundedImage();
    playAvatarImg_->setWidth(28.0f);
    playAvatarImg_->setHeight(28.0f);
    playAvatarImg_->setCornerRadius(14.0f);
    playAvatarImg_->setRing(vk::kAccent, vk::kAccent, 1.5f);
    playAvatarImg_->setScalingType(a::ImageScalingType::FILL);
    playAvatarImg_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    acct->addView(playAvatarImg_);

    playUserVal_ = vk::makeTitle(effectiveUsername(config_), 14.0f, vk::kInk);
    acct->addView(playUserVal_);
    acct->addView(vk::makeLabel("·", 13.0f, vk::kInkMuted, true));
    playPassVal_ = vk::makeLabel("(défaut)", 12.5f, vk::kInkMuted, true);
    acct->addView(playPassVal_);
    acct->addView(growSpacer());

    auto* optsBtn = new vk::AuroraButton("Options", false, "settings", 36.0f);
    optsBtn->setWidth(126.0f);
    optsBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY_OPTIONS);
        return true;
    });
    acct->addView(optsBtn);

    auto* profBtn = new vk::AuroraButton("Profil", false, "user", 36.0f);
    profBtn->setWidth(112.0f);
    profBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PROFILE);
        return true;
    });
    acct->addView(profBtn);

    hero->addView(acct);
    page->addView(hero);

    // 4-column status strip
    auto* strip = new vk::Panel(10.0f, false, a::Axis::ROW);
    strip->setPadding(12.0f, 20.0f, 12.0f, 20.0f);
    strip->setGap(16.0f);
    strip->addView(makeStripCell("SERVEURS", stripServersVal_, stripServersSub_));
    strip->addView(makeStripCell("BACKEND", stripBackendVal_, stripBackendSub_));
    strip->addView(makeStripCell("PATCHS", stripPatchesVal_, stripPatchesSub_));
    strip->addView(makeStripCell("XMPP / MCP", stripXmppVal_, stripXmppSub_));
    page->addView(strip);

    // Recent activity
    auto* recentHead = new a::Box(a::Axis::ROW);
    recentHead->setAlignItems(a::AlignItems::CENTER);
    recentHead->setMarginTop(2.0f);
    recentHead->addView(vk::makeKicker("ACTIVITÉ RÉCENTE"));
    recentHead->addView(growSpacer());
    auto* allLogsBtn = new vk::AuroraButton("Tous les logs", false, "code", 32.0f);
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
        cu::notify("Scanne le réseau pour découvrir les backends", cu::Toast::Info);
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
    verRow->setHeight(74.0f);
    verRow->setPadding(0.0f, 20.0f, 0.0f, 18.0f);
    verRow->setGap(14.0f);
    verRow->addView(vk::makeIconTile("download", vk::kGold, 38.0f));
    auto* vt = new a::Box(a::Axis::COLUMN);
    vt->setGrow(1.0f);
    vt->setGap(2.0f);
    vt->addView(vk::makeTitle("Version Fortnite / patchs", 16.0f, vk::kInk));
    vt->addView(vk::makeLabel("Patchs FortPatcher-NX commutables (mode serveur privé)", 12.0f, vk::kInkSoft, true));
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
    texts->addView(vk::makeTitle("Arguments de lancement personnalisés", 16.0f, vk::kInk));
    texts->addView(vk::makeLabel("Arguments supplémentaires passés à UECommandLine.txt", 12.0f, vk::kInkSoft, true));
    row->addView(texts);
    optionsArgsVal_ = vk::makeLabel("Aucun", 13.0f, vk::kInkMuted, true);
    row->addView(optionsArgsVal_);
    row->addView(chevron());
    row->registerClickAction([this](a::View*) {
        editCustomArgs();
        return true;
    });
    page->addView(row);

    auto* resetCard = new vk::Panel(10.0f, false);
    resetCard->setHeight(78.0f);
    resetCard->setPadding(0.0f, 20.0f, 0.0f, 18.0f);
    resetCard->setGap(14.0f);
    resetCard->addView(vk::makeIconTile("restore", vk::kAmber, 38.0f));
    auto* rt = new a::Box(a::Axis::COLUMN);
    rt->setGrow(1.0f);
    rt->setGap(2.0f);
    rt->addView(vk::makeTitle("Réinitialiser les patchs", 16.0f, vk::kInk));
    rt->addView(vk::makeLabel("Restaure les fichiers d'origine de la console", 12.0f, vk::kInkSoft, true));
    resetCard->addView(rt);
    auto* resetBtn = new vk::AuroraButton("Réinitialiser", false, "restore", 40.0f);
    resetBtn->setWidth(158.0f);
    resetBtn->registerClickAction([this](a::View*) {
        startRestore();
        return true;
    });
    resetCard->addView(resetBtn);
    page->addView(resetCard);

    page->addView(growSpacer());
    auto* backBtn = new vk::AuroraButton("Retour à Jouer", false, "chevron-left", 44.0f);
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
    std::string heading = info.name + (forBackendPage ? " accessible" : "");
    top->addView(vk::makeTitle(heading, 18.0f, vk::kInk));

    std::string launcherTag = "Reboot";
    if (info.kind == "corev2") {
        launcherTag = "CoreV2";
    } else if (info.kind == "retilted") {
        launcherTag = "Retilted";
    } else if (info.kind == "neonite") {
        launcherTag = "Neonite";
    } else if (info.kind == "game") {
        launcherTag = "Jeu";
    } else if (info.kind == "unknown") {
        launcherTag = "LAN";
    }
    top->addView(new vk::StatusPill(launcherTag, vk::kAccent));
    if (info.hasGameServer && info.gamePort > 0) {
        top->addView(new vk::StatusPill("Jeu :" + std::to_string(info.gamePort), vk::kTeal));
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
    const std::string useLabel = isCurrent ? std::string("Sélectionné")
                                           : (forBackendPage ? std::string("SÉLECTIONNER") : std::string("UTILISER"));
    auto* useBtn = new vk::AuroraButton(useLabel, !isCurrent, "check", 40.0f);
    useBtn->setWidth(194.0f);
    useBtn->registerClickAction([this, info](a::View*) {
        selectBackend(info);
        return true;
    });
    actions->addView(useBtn);

    auto* testBtn = new vk::AuroraButton("Tester XMPP/MCP", false, "bolt", 40.0f);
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
    serversMeta_ = vk::makeLabel("Battle Royale · serveurs locaux & matchmaking", 13.0f, vk::kInkSoft, true);
    topRow->addView(serversMeta_);
    topRow->addView(growSpacer());
    serversScanBtn_ = new vk::AuroraButton("Rechercher", false, "refresh", 42.0f);
    serversScanBtn_->setWidth(164.0f);
    serversScanBtn_->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    topRow->addView(serversScanBtn_);
    page->addView(topRow);

    serversEmpty_ = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    serversEmpty_->setGrow(1.0f);
    serversEmpty_->setAlignItems(a::AlignItems::CENTER);
    serversEmpty_->setJustifyContent(a::JustifyContent::CENTER);
    serversEmpty_->setPadding(30.0f, 30.0f, 30.0f, 30.0f);
    serversEmpty_->setGap(10.0f);
    auto* emblem = new vk::RoundedImage();
    emblem->setImageFromRes("img/alkuone_mark.png");
    emblem->setWidth(64.0f);
    emblem->setHeight(64.0f);
    emblem->setCornerRadius(14.0f);
    emblem->setScalingType(a::ImageScalingType::FILL);
    serversEmpty_->addView(emblem);
    serversEmpty_->addView(vk::makeDisplay("AUCUN SERVEUR", 34.0f, vk::kInk));
    serversEmpty_->addView(vk::makeLabel("Héberge un serveur (CoreV2, Reboot, Retilted, Neonite) puis scanne le réseau local.",
                                         13.0f, vk::kInkSoft, true));
    auto* emptyBtn = new vk::AuroraButton("SCANNER LE RÉSEAU LOCAL", true, "search", 52.0f);
    emptyBtn->setMarginTop(8.0f);
    emptyBtn->setWidth(370.0f);
    emptyBtn->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    serversEmpty_->addView(emptyBtn);
    page->addView(serversEmpty_);

    serversList_ = new a::Box(a::Axis::COLUMN);
    serversList_->setGap(10.0f);
    serversList_->setVisibility(a::Visibility::GONE);
    page->addView(serversList_);
    return page;
}

// ---------------------------------------------------------------------------
// Page 3: Backend
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildBackendPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* cur = new vk::Panel(12.0f, false, a::Axis::COLUMN);
    cur->setAlignItems(a::AlignItems::STRETCH);
    cur->setPadding(16.0f, 20.0f, 16.0f, 20.0f);
    cur->setGap(10.0f);

    auto* curTop = new a::Box(a::Axis::ROW);
    curTop->setAlignItems(a::AlignItems::CENTER);
    auto* curText = new a::Box(a::Axis::COLUMN);
    curText->setGrow(1.0f);
    curText->setGap(2.0f);
    curText->addView(vk::makeKicker("BACKEND ACTIF"));
    backendCurrentTitle_ = vk::makeTitle("Backend actif", 20.0f, vk::kInk);
    backendCurrentSub_   = vk::makeLabel("127.0.0.1:3551", 13.0f, vk::kInkSoft, true);
    curText->addView(backendCurrentTitle_);
    curText->addView(backendCurrentSub_);
    curTop->addView(curText);

    backendTestBtn_ = new vk::AuroraButton("Tester connexion", false, "bolt", 40.0f);
    backendTestBtn_->setWidth(178.0f);
    backendTestBtn_->registerClickAction([this](a::View*) {
        testBackendConnection(config_.serverIp, config_.backendPort, config_.wsPort);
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
    page->addView(cur);

    auto* bar = new a::Box(a::Axis::ROW);
    bar->setGap(10.0f);
    bar->setMarginTop(12.0f);
    backendScanBtn_ = new vk::AuroraButton("SCANNER LE RÉSEAU", true, "search", 48.0f);
    backendScanBtn_->setGrow(1.0f);
    backendScanBtn_->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    bar->addView(backendScanBtn_);

    auto* proxyPatchBtn = new vk::AuroraButton("Installer patchs & proxy", false, "shield", 48.0f);
    proxyPatchBtn->setGrow(1.0f);
    proxyPatchBtn->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    bar->addView(proxyPatchBtn);
    page->addView(bar);

    backendProgressCard_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    backendProgressCard_->setAlignItems(a::AlignItems::STRETCH);
    backendProgressCard_->setPadding(12.0f, 18.0f, 12.0f, 18.0f);
    backendProgressCard_->setGap(8.0f);
    backendProgressCard_->setMarginTop(10.0f);
    backendProgressLabel_ = vk::makeLabel("Scan du réseau local en cours…", 13.0f, vk::kInkSoft, true);
    backendProgressCard_->addView(backendProgressLabel_);
    backendBar_ = new ck::Bar();
    backendBar_->setHeight(8.0f);
    backendProgressCard_->addView(backendBar_);
    backendProgressCard_->setVisibility(a::Visibility::GONE);
    page->addView(backendProgressCard_);

    backendResultsList_ = new a::Box(a::Axis::COLUMN);
    backendResultsList_->setGap(10.0f);
    backendResultsList_->setMarginTop(12.0f);
    page->addView(backendResultsList_);

    page->addView(growSpacer());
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
    static const char* kLabels[4] = { "Tout", "Lanceur", "Backend", "Patchs" };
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
    auto* clearBtn = new vk::AuroraButton("Effacer", false, "restore", 38.0f);
    clearBtn->setWidth(128.0f);
    clearBtn->registerClickAction([this](a::View*) {
        clearLogs();
        addLog(LogSource::LAUNCHER, "Logs effacés");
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
    logFilterVal_ = vk::makeLabel("Filtrer les lignes…", 13.0f, vk::kInkMuted, true);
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
    infoWordmark->setImageFromRes("img/alkuone_wordmark.png");
    infoWordmark->setWidth(164.0f);
    infoWordmark->setHeight(44.0f);
    infoWordmark->setScalingType(a::ImageScalingType::FIT);
    texts->addView(infoWordmark);
    texts->addView(vk::makeTitle("by static270", 14.0f, vk::kAccent));
    texts->addView(vk::makeLabel(std::string("Reboot Launcher sur Nintendo Switch · version ") + kAppVersion, 12.5f,
                                 vk::kInkSoft, true));
    top->addView(texts);
    top->addView(new vk::StatusPill("GPLv3", vk::kAccent));
    page->addView(top);

    auto* body = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    body->setAlignItems(a::AlignItems::STRETCH);
    body->setPadding(18.0f, 22.0f, 18.0f, 22.0f);
    body->setGap(10.0f);
    body->setMarginTop(12.0f);
    body->addView(vk::makeKicker("À PROPOS"));
    auto para = [&](const std::string& text) {
        auto* l = vk::makeLabel(text, 13.0f, vk::kInkSoft);
        l->setLineHeight(1.4f);
        body->addView(l);
    };
    para("Alkuone propose deux modes de jeu : serveur privé local (backend Reboot : CoreV2, Retilted, Neonite, LawinServer — patchs "
         "NSO FortPatcher-NX commutables par version, bypass SSL CA, patch NIFM, redirection hosts Atmosphère et UECommandLine.txt) "
         "ou serveur officiel Epic Games (compte Epic, device auth et AUTH_TYPE=exchangecode, méthode FortniteSwitchLatestLauncher).");
    para("Le scan réseau détecte tous les backends et serveurs de jeu : ports HTTP 3551, 5595, 8080, 3000, 8000, 80, 443... "
         "et ports de jeu 7777, 7778, 5595, avec vérification Switch -> proxy TLS 443 -> HTTP / MCP / XMPP Matchmaking.");
    para("Thème Graphite : surfaces opaques, ombres portées et fond flouté inspirés du lanceur Epic Games ; titres en Burbank, la police de Fortnite. "
         "Interface : Aurore · Cadran (GPLv3). Patchs : FortPatcher-NX (MIT), exefs_patches. Références : FortniteSwitchLatestLauncher et FortPatcher-NX.");
    page->addView(body);

    page->addView(growSpacer());
    return page;
}

// ---------------------------------------------------------------------------
// Page 6: Paramètres
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildSettingsPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto makeRow = [page](const char* icon, NVGcolor accent, const std::string& title,
                          const std::string& subtitle, a::Label*& valueOut, const char* trailingText,
                          bool withChevron, std::function<void()> onClick) {
        auto* card = new vk::Panel(8.0f, true);
        card->setHeight(50.0f);
        card->setPadding(0.0f, 16.0f, 0.0f, 14.0f);
        card->setGap(12.0f);
        card->setMarginTop(4.0f);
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
        page->addView(card);
    };

    a::Label* dummyTheme = nullptr;
    a::Label* dummyFiles = nullptr;
    a::Label* dummyDir   = nullptr;

    makeRow("gamepad", vk::kGold, "Mode de jeu", "Serveur Epic officiel ou serveur privé local", cfgMode_, "", true,
            [this]() { setPlayMode(isEpicMode(config_) ? "local" : "epic"); });
    makeRow("globe", vk::kAccent, "Compte Epic Games", "Connexion pour les serveurs officiels", cfgEpic_, "", true,
            [this]() { showPage(PAGE_EPIC); });
    makeRow("download", vk::kAccent, "Version Fortnite (patchs)", "Patchs FortPatcher-NX commutables", cfgVersion_, "", true,
            [this]() { showPage(PAGE_VERSIONS); });
    makeRow("globe", vk::kIris, "Langue", "Choisis la langue utilisée dans le lanceur", cfgLang_, "Français", true,
            [this]() { cycleLanguage(); });
    makeRow("eye", vk::kIris, "Thème", "Système visuel du lanceur", dummyTheme, "Graphite", false,
            []() { cu::notify("Thème Graphite (style lanceur Epic Games)", cu::Toast::Info); });
    makeRow("package", vk::kTeal, "Fichiers internes", "Patchs FortPatcher-NX, SSL, NIFM, hosts et proxy", dummyFiles,
            nullptr, true, [this]() { showPage(PAGE_PATCHES); });
    makeRow("folder", vk::kAmber, "Dossier d'installation", "sdmc:/switch/Alkuone/config.ini", dummyDir,
            "Patchs & proxy", true, [this]() { if (isEpicMode(config_)) { showPage(PAGE_EPIC); } else { startInstall(true); } });
    makeRow("server", vk::kAccent, "Adresse du serveur", "IPv4 du backend Reboot", cfgIp_, "", true,
            [this]() { editServerIp(); });
    makeRow("user", vk::kAccent, "Profil Reboot", "Avatar, nom du compte et fond de lobby", cfgUser_, "", true,
            [this]() { showPage(PAGE_PROFILE); });
    makeRow("lock", vk::kIris, "Mot de passe", "Vide = mot de passe par défaut", cfgPass_, "", true,
            [this]() { editPassword(false); });
    makeRow("download", vk::kTeal, "Mise à jour OTA", "Dépôt GitHub et vérification automatique", cfgRepo_, "", true,
            [this]() { showPage(PAGE_OTA); });

    (void)dummyTheme;
    (void)dummyFiles;
    (void)dummyDir;
    page->addView(growSpacer());
    return page;
}

// ---------------------------------------------------------------------------
// Sub-views: Patchs / OTA / Profil
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildPatchesPage() {
    auto* page = new a::Box(a::Axis::COLUMN);
    auto* intro = vk::makeLabel("Patchs Atmosphère & proxy pour connecter Fortnite au backend Reboot.", 13.0f,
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
        { "download", vk::kAccent, "Patchs Fortnite (NSO)", "Fichiers IPS officiels FortPatcher-NX commutables" },
        { "shield", vk::kAccent, "Bypass SSL CA", "Sysmodule ssl · accepte le certificat du proxy 443" },
        { "bolt", vk::kAmber, "Patch NIFM", "Désactive le test de connexion de la console" },
        { "globe", vk::kIris, "Redirection hosts", "Redirige *.epicgames.com vers le serveur" },
        { "code", vk::kTeal, "Ligne de commande", "UECommandLine.txt · compte Reboot" },
    };
    for (int i = 0; i < 5; ++i) {
        auto* row = new vk::Panel(8.0f, false);
        row->setHeight(58.0f);
        row->setPadding(0.0f, 18.0f, 0.0f, 16.0f);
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
        patchPill_[i] = new vk::StatusPill("Absent", vk::kAmber);
        row->addView(patchPill_[i]);
        page->addView(row);
    }

    page->addView(growSpacer());
    installInfo_ = vk::makeLabel("", 12.5f, vk::kInkMuted, true);
    installInfo_->setMarginBottom(6.0f);
    page->addView(installInfo_);

    installBtn_ = new vk::AuroraButton("INSTALLER PATCHS & PROXY", true, "shield", 54.0f);
    installBtn_->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    page->addView(installBtn_);

    auto* note = vk::makeLabel("Redémarre la console après l'installation. Lance pc/reboot-lan-proxy.py sur le PC.",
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
    otaLatest_  = vk::makeLabel("Dernière version : non vérifiée", 13.0f, vk::kInkSoft, true);
    texts->addView(otaCurrent_);
    texts->addView(otaLatest_);
    card->addView(texts);
    otaStatusPill_ = new vk::StatusPill("Non vérifiée", vk::kInkMuted);
    card->addView(otaStatusPill_);
    page->addView(card);

    otaRepoLine_ = vk::makeLabel("", 12.0f, vk::kInkMuted, true);
    otaRepoLine_->setMarginTop(8.0f);
    otaRepoLine_->setMarginLeft(4.0f);
    page->addView(otaRepoLine_);

    auto* repoRow = new vk::Panel(8.0f, true);
    repoRow->setHeight(60.0f);
    repoRow->setPadding(0.0f, 16.0f, 0.0f, 14.0f);
    repoRow->setGap(12.0f);
    repoRow->setMarginTop(8.0f);
    repoRow->addView(vk::makeIconTile("upload", vk::kIris, 34.0f));
    auto* rt = new a::Box(a::Axis::COLUMN);
    rt->setGrow(1.0f);
    rt->addView(vk::makeTitle("Dépôt OTA GitHub", 15.0f, vk::kInk));
    rt->addView(vk::makeLabel("Format owner/repo", 11.5f, vk::kInkMuted, true));
    repoRow->addView(rt);
    repoRow->addView(chevron());
    repoRow->registerClickAction([this](a::View*) {
        editOtaRepo();
        return true;
    });
    page->addView(repoRow);

    otaProgressCard_ = new vk::Panel(10.0f, false, a::Axis::COLUMN);
    otaProgressCard_->setAlignItems(a::AlignItems::STRETCH);
    otaProgressCard_->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    otaProgressCard_->setGap(10.0f);
    otaProgressCard_->setMarginTop(12.0f);
    otaProgressLabel_ = vk::makeLabel("Téléchargement…", 13.0f, vk::kInkSoft, true);
    otaProgressCard_->addView(otaProgressLabel_);
    otaBar_ = new ck::Bar();
    otaBar_->setHeight(8.0f);
    otaProgressCard_->addView(otaBar_);
    otaProgressCard_->setVisibility(a::Visibility::GONE);
    page->addView(otaProgressCard_);

    page->addView(growSpacer());

    otaInstallBtn_ = new vk::AuroraButton("INSTALLER LA MISE À JOUR", true, "download", 54.0f);
    otaInstallBtn_->registerClickAction([this](a::View*) {
        startOtaInstall();
        return true;
    });
    otaInstallBtn_->setVisibility(a::Visibility::GONE);
    page->addView(otaInstallBtn_);

    otaRestartBtn_ = new vk::AuroraButton("REDÉMARRER ALKUONE", true, "refresh", 54.0f);
    otaRestartBtn_->registerClickAction([this](a::View*) {
        restartApp();
        return true;
    });
    otaRestartBtn_->setVisibility(a::Visibility::GONE);
    otaRestartBtn_->setMarginTop(10.0f);
    page->addView(otaRestartBtn_);

    otaCheckBtn_ = new vk::AuroraButton("Vérifier les mises à jour", false, "refresh", 46.0f);
    otaCheckBtn_->registerClickAction([this](a::View*) {
        startOtaCheck(true);
        return true;
    });
    otaCheckBtn_->setMarginTop(10.0f);
    page->addView(otaCheckBtn_);
    return page;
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
    ht->addView(profileName_);
    ht->addView(profileMail_);
    head->addView(ht);

    auto* editUserBtn = new vk::AuroraButton("Nom", false, "user", 40.0f);
    editUserBtn->setWidth(112.0f);
    editUserBtn->registerClickAction([this](a::View*) {
        editUsername(false);
        return true;
    });
    head->addView(editUserBtn);

    auto* editPassBtn = new vk::AuroraButton("Mot de passe", false, "lock", 40.0f);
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
    avLabel->addView(vk::makeKicker("AVATARS · 23"));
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
    lobbyHead->addView(vk::makeKicker("FOND DE LOBBY"));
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
    titles->addView(vk::makeTitle("Compte Epic Games", 22.0f, vk::kInk));
    titles->addView(vk::makeLabel("Fortnite actuel sur les serveurs officiels Epic", 12.5f, vk::kInkSoft, true));
    top->addView(titles);
    epicStatusPill_ = new vk::StatusPill("Non connecté", vk::kAmber);
    top->addView(epicStatusPill_);
    card->addView(top);

    epicAccount_ = vk::makeTitle("Aucun compte connecté", 17.0f, vk::kInk);
    card->addView(epicAccount_);
    epicHint_ = vk::makeLabel("Connecte ton compte Epic depuis un téléphone ou un PC : Alkuone te donne un lien et un code à valider.", 13.0f, vk::kInkSoft);
    epicHint_->setLineHeight(1.35f);
    card->addView(epicHint_);

    auto* codeCard = new a::Box(a::Axis::COLUMN);
    codeCard->setAlignItems(a::AlignItems::STRETCH);
    codeCard->setPadding(14.0f, 18.0f, 14.0f, 18.0f);
    codeCard->setGap(6.0f);
    codeCard->setCornerRadius(8.0f);
    codeCard->setBackgroundColor(nvgRGB(0x0E, 0x15, 0x1E));
    codeCard->setBorderThickness(1.0f);
    codeCard->setBorderColor(vk::kLineSoft);
    codeCard->addView(vk::makeKicker("LIEN DE CONNEXION EPIC"));
    epicUrl_ = vk::makeLabel("—", 14.0f, vk::kAccent);
    epicUrl_->setLineHeight(1.25f);
    codeCard->addView(epicUrl_);
    epicCode_ = vk::makeLabel("", 13.0f, vk::kInkSoft, true);
    codeCard->addView(epicCode_);
    card->addView(codeCard);

    auto* actions = new a::Box(a::Axis::ROW);
    actions->setGap(10.0f);
    actions->setMarginTop(2.0f);
    epicLoginBtn_ = new vk::AuroraButton("SE CONNECTER À EPIC", true, "globe", 48.0f);
    epicLoginBtn_->setWidth(280.0f);
    epicLoginBtn_->registerClickAction([this](a::View*) {
        startEpicLogin();
        return true;
    });
    actions->addView(epicLoginBtn_);
    epicLogoutBtn_ = new vk::AuroraButton("Déconnecter", false, "restore", 48.0f);
    epicLogoutBtn_->setWidth(174.0f);
    epicLogoutBtn_->registerClickAction([this](a::View*) {
        startEpicLogout();
        return true;
    });
    actions->addView(epicLogoutBtn_);
    actions->addView(growSpacer());
    auto* backBtn = new vk::AuroraButton("Retour à Jouer", false, "chevron-left", 44.0f);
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
    note->addView(vk::makeKicker("COMMENT ÇA MARCHE"));
    auto addNote = [&](const char* t) {
        auto* l = vk::makeLabel(t, 12.5f, vk::kInkSoft);
        l->setLineHeight(1.35f);
        note->addView(l);
    };
    addNote("1. Alkuone ouvre la page de connexion Epic : valide le code depuis ton téléphone ou ton PC.");
    addNote("2. Alkuone enregistre une authentification d'appareil (device auth) sur la carte SD.");
    addNote("3. Au lancement, il échange ce jeton contre un code de connexion et écrit UECommandLine.txt avec AUTH_TYPE=exchangecode (méthode FortniteSwitchLatestLauncher).");
    addNote("Le mode Epic retire la redirection hosts, le bypass SSL et le patch NIFM. Seuls les patchs Fortnite FortPatcher-NX restent installés.");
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
    auto* backBtn = new vk::AuroraButton("Retour", false, "chevron-left", 44.0f);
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
    versionsList_->setGap(8.0f);
    scroll->setContentView(versionsList_);
    page->addView(scroll);

    versionButtons_.clear();
    auto addVersionBtn = [this](a::Box* target, const std::string& label, const std::string& value, float width) {
        auto* btn = new vk::AuroraButton(label, false, nullptr, 44.0f);
        btn->setWidth(width);
        btn->registerClickAction([this, value](a::View*) {
            config_.patchVersion = value;
            addLog(LogSource::PATCHES, "Version Fortnite (patchs) : " +
                                            (value == "all" ? std::string("toutes versions") : value));
            saveConfig();
            return true;
        });
        target->addView(btn);
        versionButtons_.emplace_back(value, btn);
    };
    auto* allRow = new a::Box(a::Axis::ROW);
    allRow->setGap(8.0f);
    addVersionBtn(allRow, "Toutes versions (auto)", "all", 280.0f);
    versionsList_->addView(allRow);

    const auto& versions = availablePatchVersions();
    const int perRow = 6;
    const float btnW = 136.0f;
    for (size_t base = 0; base < versions.size(); base += static_cast<size_t>(perRow)) {
        auto* row = new a::Box(a::Axis::ROW);
        row->setGap(8.0f);
        for (size_t i = base; i < base + static_cast<size_t>(perRow) && i < versions.size(); ++i) {
            addVersionBtn(row, versions[i].version, versions[i].version, btnW);
        }
        versionsList_->addView(row);
    }
    if (versions.empty()) {
        versionsList_->addView(vk::makeLabel("Liste des versions indisponible (romfs:/patches_versions.txt).", 13.0f,
                                             vk::kInkMuted, true));
    }
    return page;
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
    searchQueryLabel_ = vk::makeLabel("Rechercher un réglage, une page ou une action…", 13.5f, vk::kInkMuted, true);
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
        int action; // 0 = open page, 1 = toggle mode, 2 = scan, 3 = OTA check, 4 = test backend
    };
    static const SearchEntry kEntries[] = {
        { "Jouer", "Lancer Fortnite et choisir le mode de jeu", "gamepad",
          "jouer play home fortnite lancer mode", PAGE_PLAY, 0 },
        { "Serveurs", "Serveurs locaux détectés sur le réseau", "server",
          "serveurs server lan local matchmaking scanner", PAGE_SERVERS, 0 },
        { "Backend", "Scanner et tester le backend actif", "globe",
          "backend scanner reseau scan xmpp mcp port tester connexion", PAGE_BACKEND, 0 },
        { "Logs", "Journal du lanceur, du backend et des patchs", "code",
          "logs journal console activite historique filtrer", PAGE_LOGS, 0 },
        { "Paramètres", "Langue, IP, compte, mises à jour", "settings",
          "parametres settings configuration langue theme ip mot de passe compte ota", PAGE_SETTINGS, 0 },
        { "Options de jeu", "Arguments de lancement personnalisés", "play",
          "options jeu arguments lancement custom uecommandline", PAGE_PLAY_OPTIONS, 0 },
        { "Patchs & proxy", "FortPatcher-NX, proxy TLS, hosts et fichiers internes", "shield",
          "patchs proxy ssl nifm hosts ips fortpatcher fichiers internes installer", PAGE_PATCHES, 0 },
        { "Mise à jour OTA", "Vérifier et installer une nouvelle version", "download",
          "ota maj mise a jour update github verifier installer", PAGE_OTA, 0 },
        { "Profil", "Nom, avatar et fond de lobby", "user",
          "profil profile avatar lobby nom fond", PAGE_PROFILE, 0 },
        { "Compte Epic", "Connexion au serveur officiel Epic Games", "lock",
          "compte epic device auth exchange code connexion officiel", PAGE_EPIC, 0 },
        { "Version Fortnite", "Version et patchs FortPatcher-NX", "package",
          "version fortnite patches fortpatcher choisir", PAGE_VERSIONS, 0 },
        { "Info", "À propos d'Alkuone et crédits", "info",
          "info a propos credits version licence static270", PAGE_INFO, 0 },
        { "Basculer le mode de jeu", "Serveur Epic officiel ou serveur privé local", "restore",
          "basculer mode jeu epic officiel prive local", -1, 1 },
        { "Scanner le réseau", "Rechercher tous les backends et serveurs de jeu", "search",
          "scanner reseau rechercher serveurs backend local scan", -1, 2 },
        { "Tester le backend", "Vérifier HTTP, TLS, MCP et XMPP du backend actif", "bolt",
          "tester backend connexion http tls mcp xmpp", -1, 4 },
        { "Vérifier les mises à jour", "Chercher une nouvelle version d'Alkuone", "refresh",
          "verifier mise a jour ota update alkuone", -1, 3 },
    };

    const std::string q = toLower(trim(searchQuery_));
    if (searchQueryLabel_ != nullptr) {
        if (q.empty()) {
            searchQueryLabel_->setText("Rechercher un réglage, une page ou une action…");
            searchQueryLabel_->setTextColor(vk::kInkMuted);
        } else {
            searchQueryLabel_->setText("« " + trim(searchQuery_) + " »");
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
        const std::string hay = toLower(std::string(e.title) + " " + e.sub + " " + e.keywords);
        if (!q.empty() && hay.find(q) == std::string::npos) {
            continue;
        }
        ++count;
        auto* row = new vk::Panel(8.0f, true);
        row->setHeight(52.0f);
        row->setPadding(0.0f, 12.0f, 0.0f, 14.0f);
        row->setGap(12.0f);
        row->setAlignItems(a::AlignItems::CENTER);
        row->setAccessibilityRole(a::AccessibilityRole::BUTTON);
        const bool gold = (e.page == PAGE_PLAY) || (e.action == 1);
        row->addView(vk::makeIconTile(e.icon, gold ? vk::kGold : vk::kAccent, 34.0f));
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
        empty->addView(vk::makeDisplay("AUCUN RÉSULTAT", 28.0f, vk::kInk));
        empty->addView(vk::makeLabel("Essaie : jouer, backend, patchs, ota, epic, profil, scanner…", 12.5f,
                                     vk::kInkMuted, true));
        searchResultsBox_->addView(empty);
    }
    if (searchCountLabel_ != nullptr) {
        searchCountLabel_->setText(count == 1 ? "1 résultat" : std::to_string(count) + " résultats");
    }
}

void AlkuoneActivity::selectAvatar(const std::string& filename) {
    config_.avatar = filename;
    addLog(LogSource::LAUNCHER, "Avatar sélectionné : " + filename);
    saveConfig();
}

void AlkuoneActivity::selectLobby(const std::string& filename) {
    config_.lobby = filename;
    addLog(LogSource::LAUNCHER, "Fond de lobby sélectionné : " + filename);
    if (root_ != nullptr) {
        root_->setBackdrop(filename);
    }
    saveConfig();
}

// ---------------------------------------------------------------------------
// Navigation & Refresh
// ---------------------------------------------------------------------------

void AlkuoneActivity::showPage(int page) {
    if (page < 0 || page >= kPageCount) {
        return;
    }
    page_ = page;
    for (int i = 0; i < kPageCount; ++i) {
        if (pageBox_[i] != nullptr) {
            pageBox_[i]->setVisibility(i == page ? a::Visibility::VISIBLE : a::Visibility::GONE);
        }
    }
    int navIdx = -1;
    if (page < kNavCount) {
        navIdx = page;
    } else if (page == PAGE_PLAY_OPTIONS || page == PAGE_EPIC || page == PAGE_VERSIONS) {
        navIdx = PAGE_PLAY;
    } else if (page != PAGE_SEARCH) {
        navIdx = PAGE_SETTINGS;
    }
    for (int i = 0; i < kNavCount; ++i) {
        if (nav_[i] != nullptr) {
            nav_[i]->setSelected(i == navIdx);
        }
    }
    if (titleLabel_ != nullptr) {
        titleLabel_->setText(pageTitles_[page]);
    }
    updateHints();
    // Only refresh the page being shown: navigation stays instant.
    refreshActivePage();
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
            break;
        case PAGE_BACKEND:
            refreshBackendPage();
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
    refreshOnboarding();
    refreshProfile();
    refreshNetwork();
    refreshPlayPage();
    refreshPlayOptionsPage();
    refreshServersPage();
    refreshBackendPage();
    refreshLogsPage();
    refreshSettingsPage();
    refreshPatchesPage();
    refreshOtaPage();
    refreshProfilePage();
    refreshEpicPage();
    refreshVersionsPage();
}

void AlkuoneActivity::refreshOnboarding() {
    if (onbUserVal_ != nullptr) {
        onbUserVal_->setText(trim(config_.username).empty() ? "Player" : trim(config_.username));
    }
    if (onbPassVal_ != nullptr) {
        onbPassVal_->setText(config_.password.empty() ? "(défaut)" : "••••••••");
    }
}

void AlkuoneActivity::refreshProfile() {
    const std::string user = effectiveUsername(config_);
    if (userName_ != nullptr) {
        userName_->setText(user);
    }
    if (userMail_ != nullptr) {
        std::string mail = toLower(user);
        if (mail.find('@') == std::string::npos) {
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
    const std::string user = effectiveUsername(config_);
    if (profileName_ != nullptr) {
        profileName_->setText(user);
    }
    if (profileMail_ != nullptr) {
        std::string mail = toLower(user);
        if (mail.find('@') == std::string::npos) {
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
}

void AlkuoneActivity::refreshNetwork() {
    const bool online = netConnected();
    if (netPill_ != nullptr) {
        netPill_->set(online ? "Réseau OK" : "Hors ligne", online ? vk::kTeal : vk::kAmber);
    }
}

void AlkuoneActivity::refreshPlayPage() {
    const bool epic = isEpicMode(config_);
    const bool epicLogged = epicAuth_.valid();
    const std::string epicName = epicAuth_.displayName.empty() ? std::string("Epic") : epicAuth_.displayName;

    if (heroKicker_ != nullptr) {
        heroKicker_->setText(epic ? "MODE DE JEU · SERVEUR ÉPIC OFFICIEL" : "MODE DE JEU · SERVEUR PRIVÉ LOCAL");
        heroKicker_->setTextColor(epic ? vk::kAccent : vk::kGold);
    }
    if (heroSub_ != nullptr) {
        if (epic) {
            heroSub_->setText("Fortnite actuel · serveur officiel Epic Games");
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
            playBackendBtn_->setText(epicLogged ? ("Compte Epic : " + epicName) : "Compte Epic : se connecter");
        } else if (backends_.size() > 1) {
            playBackendBtn_->setText(bLabel + " (" + std::to_string(backends_.size()) + ")");
        } else {
            playBackendBtn_->setText(bLabel);
        }
    }
    if (playStatusPill_ != nullptr) {
        if (epic) {
            if (!allInstalled_) {
                playStatusPill_->set("Préparation requise", vk::kAmber);
            } else if (!epicLogged) {
                playStatusPill_->set("Compte Epic requis", vk::kAmber);
            } else {
                playStatusPill_->set("Prêt à jouer (Epic)", vk::kTeal);
            }
        } else {
            playStatusPill_->set(allInstalled_ ? "Prêt à jouer" : "Patchs requis",
                                 allInstalled_ ? vk::kTeal : vk::kAmber);
        }
    }
    if (playStatusSub_ != nullptr) {
        if (epic) {
            if (!allInstalled_) {
                playStatusSub_->setText("Prépare le mode Epic : patchs Fortnite, sans redirection");
            } else if (!epicLogged) {
                playStatusSub_->setText("Connecte ton compte Epic Games pour jouer en ligne");
            } else if (status_.cmdline) {
                playStatusSub_->setText("Serveur officiel Epic · " + epicName);
            } else {
                playStatusSub_->setText("Serveur officiel Epic · jeton renouvelé au lancement");
            }
        } else {
            playStatusSub_->setText(allInstalled_ ? "Redirection active vers " + config_.serverIp
                                                  : "Clique Installer patchs & proxy");
        }
    }
    if (playInstallBtn_ != nullptr) {
        playInstallBtn_->setText(installBusy_ ? "Préparation en cours…"
                                              : (epic ? "Préparer le mode Epic" : "Installer patchs & proxy"));
    }
    if (playAvatarImg_ != nullptr && !config_.avatar.empty() && shownPlayAvatar_ != config_.avatar) {
        shownPlayAvatar_ = config_.avatar;
        playAvatarImg_->setImageFromRes("img/avatars/" + config_.avatar);
    }
    if (playUserVal_ != nullptr) {
        playUserVal_->setText(epic ? (epicLogged ? epicName : std::string("Non connecté")) : effectiveUsername(config_));
    }
    if (playPassVal_ != nullptr) {
        playPassVal_->setText(epic ? (epicLogged ? std::string("Compte Epic") : std::string("—"))
                                   : (config_.password.empty() ? std::string("(défaut)") : std::string("••••••••")));
    }

    if (stripServersVal_ != nullptr) {
        stripServersVal_->setText(epic ? "Epic"
                                       : (backends_.empty() ? "Off" : std::to_string(backends_.size()) + " actif(s)"));
    }
    if (stripServersSub_ != nullptr) {
        stripServersSub_->setText(epic ? "Serveur officiel"
                                       : (backends_.empty() ? "Scanner dans Serveurs" : "LAN détecté"));
    }
    if (stripBackendVal_ != nullptr) {
        stripBackendVal_->setText(epic ? "Compte Epic"
                                       : (config_.backendName.empty() ? "Configuré" : config_.backendName));
    }
    if (stripBackendSub_ != nullptr) {
        stripBackendSub_->setText(epic ? (epicLogged ? epicName : std::string("Non connecté"))
                                       : (config_.serverIp + ":" + std::to_string(config_.backendPort)));
    }
    if (stripPatchesVal_ != nullptr) {
        stripPatchesVal_->setText(allInstalled_ ? "Prêts" : "Incomplets");
    }
    if (stripPatchesSub_ != nullptr) {
        if (epic) {
            stripPatchesSub_->setText(allInstalled_ ? "NSO FortPatcher · sans redirection" : "Prépare le mode Epic");
        } else {
            stripPatchesSub_->setText(allInstalled_ ? (std::to_string(status_.fortniteExpected) + " IPS + SSL + NIFM")
                                                    : "Requis avant Play");
        }
    }
    if (stripXmppVal_ != nullptr) {
        stripXmppVal_->setText(epic ? "Officiel"
                                    : (hasReport_ ? ((lastReport_.xmppOk && lastReport_.mcpOk) ? "OK" : "Partiel") : "—"));
    }
    if (stripXmppSub_ != nullptr) {
        stripXmppSub_->setText(epic ? "Epic Games"
                                    : (hasReport_ ? (lastReport_.proxyReachable ? "Proxy TLS 443 OK" : "Proxy 443 absent")
                                                  : "Non testé"));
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
                recentLogsBox_->addView(vk::makeLabel("Aucune activité récente.", 12.0f, vk::kInkMuted, true));
            } else {
                for (const auto& e : recent) {
                    std::string line = "[" + e.timestamp + "] [" + logSourceName(e.source) + "] " + e.message;
                    recentLogsBox_->addView(vk::makeLabel(line, 11.5f, vk::kInkSoft, true));
                }
            }
        }
    }
}

void AlkuoneActivity::refreshPlayOptionsPage() {
    if (optionsArgsVal_ != nullptr) {
        std::string extra = trim(config_.customArgs);
        optionsArgsVal_->setText(extra.empty() ? "Aucun" : extra);
    }
    if (optionsVersionVal_ != nullptr) {
        optionsVersionVal_->setText(selectedPatchLabel(config_));
    }
}

void AlkuoneActivity::refreshServersPage() {
    if (serversScanBtn_ != nullptr) {
        serversScanBtn_->setText(scanBusy_ ? "Scan…" : "Rechercher");
    }
    if (serversMeta_ != nullptr) {
        if (scanBusy_) {
            serversMeta_->setText("Recherche des serveurs locaux (" + std::to_string(scanPercent_) + " %)…");
        } else if (!backends_.empty()) {
            serversMeta_->setText("Battle Royale · " + std::to_string(backends_.size()) + " serveur(s) détecté(s)");
        } else if (scanDone_) {
            serversMeta_->setText("Aucun serveur trouvé sur le réseau local");
        } else {
            serversMeta_->setText("Battle Royale · serveurs locaux & matchmaking");
        }
    }
    if (serversEmpty_ == nullptr || serversList_ == nullptr || scanBusy_ || !serversDirty_) {
        return;
    }
    serversDirty_ = false;
    if (backends_.empty()) {
        serversEmpty_->setVisibility(a::Visibility::VISIBLE);
        serversList_->setVisibility(a::Visibility::GONE);
        serversList_->clearViews(true);
    } else {
        serversEmpty_->setVisibility(a::Visibility::GONE);
        serversList_->setVisibility(a::Visibility::VISIBLE);
        serversList_->clearViews(true);
        const size_t limit = backends_.size() > 4 ? 4 : backends_.size();
        for (size_t i = 0; i < limit; ++i) {
            serversList_->addView(makeServerCard(backends_[i], false));
        }
    }
}

void AlkuoneActivity::refreshBackendPage() {
    if (backendCurrentTitle_ != nullptr) {
        backendCurrentTitle_->setText(config_.backendName.empty() ? "Backend actif" : config_.backendName);
    }
    if (backendCurrentSub_ != nullptr) {
        backendCurrentSub_->setText(config_.serverIp + ":" + std::to_string(config_.backendPort) +
                                    " · WS/XMPP :" + std::to_string(config_.wsPort));
    }
    if (backendPillHttp_ != nullptr) {
        backendPillHttp_->set(hasReport_ ? (lastReport_.backendReachable ? "HTTP OK" : "HTTP KO") : "HTTP ?",
                              hasReport_ ? (lastReport_.backendReachable ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendPillTls_ != nullptr) {
        backendPillTls_->set(hasReport_ ? (lastReport_.proxyReachable ? "TLS 443 OK" : "TLS KO") : "TLS 443 ?",
                             hasReport_ ? (lastReport_.proxyReachable ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendPillMcp_ != nullptr) {
        backendPillMcp_->set(hasReport_ ? (lastReport_.mcpOk ? "MCP OK" : "MCP ?") : "MCP ?",
                             hasReport_ ? (lastReport_.mcpOk ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendPillXmpp_ != nullptr) {
        backendPillXmpp_->set(hasReport_ ? (lastReport_.xmppOk ? "XMPP OK" : "XMPP KO") : "XMPP ?",
                              hasReport_ ? (lastReport_.xmppOk ? vk::kTeal : vk::kAmber) : vk::kInkMuted);
    }
    if (backendScanBtn_ != nullptr) {
        backendScanBtn_->setText(scanBusy_ ? "Scan en cours…" : "Scanner le réseau");
    }
    if (backendTestBtn_ != nullptr) {
        backendTestBtn_->setText(testBusy_ ? "Test…" : "Tester connexion");
    }
    if (backendProgressCard_ != nullptr) {
        backendProgressCard_->setVisibility(scanBusy_ ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (scanBusy_) {
            if (backendProgressLabel_ != nullptr) {
                backendProgressLabel_->setText("Recherche de tous les backends & serveurs de jeu · " +
                                               std::to_string(scanPercent_) + " %");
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
        logFilterVal_->setText(f.empty() ? "Filtrer les lignes…" : "Filtre : " + f);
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
        logLinesBox_->addView(vk::makeLabel("Aucune ligne correspondante.", 12.5f, vk::kInkMuted, true));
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
        cfgMode_->setText(isEpicMode(config_) ? "Serveur Epic officiel" : "Serveur privé local");
    }
    if (cfgVersion_ != nullptr) {
        cfgVersion_->setText(selectedPatchLabel(config_));
    }
    if (cfgEpic_ != nullptr) {
        cfgEpic_->setText(epicAuth_.valid() ? (epicAuth_.displayName.empty() ? std::string("Connecté") : epicAuth_.displayName)
                                            : std::string("Non connecté"));
    }
    if (cfgLang_ != nullptr) {
        cfgLang_->setText(config_.language == "en" ? "English" : "Français");
    }
    if (cfgIp_ != nullptr) {
        cfgIp_->setText(config_.serverIp + (isValidIPv4(config_.serverIp) ? "" : " (invalide)"));
    }
    if (cfgUser_ != nullptr) {
        cfgUser_->setText(effectiveUsername(config_));
    }
    if (cfgPass_ != nullptr) {
        cfgPass_->setText(config_.password.empty() ? "(défaut)" : "••••••••");
    }
    if (cfgRepo_ != nullptr) {
        cfgRepo_->setText(trim(config_.otaRepo).empty() ? "Désactivé" : trim(config_.otaRepo));
    }
}

void AlkuoneActivity::refreshPatchesPage() {
    const bool epic = isEpicMode(config_);
    if (patchPill_[0] != nullptr) {
        patchPill_[0]->set(status_.fortnite ? "Installés" : "Absents", status_.fortnite ? vk::kTeal : vk::kAmber);
    }
    if (patchPill_[1] != nullptr) {
        if (epic) {
            patchPill_[1]->set(status_.ca ? "Présent" : "Retiré", status_.ca ? vk::kAmber : vk::kTeal);
        } else {
            patchPill_[1]->set(status_.ca ? "Installé" : "Absent", status_.ca ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchPill_[2] != nullptr) {
        if (epic) {
            patchPill_[2]->set(status_.nifm ? "Présent" : "Retiré", status_.nifm ? vk::kAmber : vk::kTeal);
        } else {
            patchPill_[2]->set(status_.nifm ? "Installé" : "Absent", status_.nifm ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchPill_[3] != nullptr) {
        if (epic) {
            patchPill_[3]->set(status_.hosts ? "Active" : "Retirée", status_.hosts ? vk::kAmber : vk::kTeal);
        } else {
            patchPill_[3]->set(status_.hosts ? "Active" : "Inactive", status_.hosts ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchPill_[4] != nullptr) {
        if (epic) {
            patchPill_[4]->set(status_.cmdline ? "Épic" : "Au lancement", status_.cmdline ? vk::kTeal : vk::kInkMuted);
        } else {
            patchPill_[4]->set(status_.cmdline ? "Configurée" : "Absente", status_.cmdline ? vk::kTeal : vk::kAmber);
        }
    }
    if (patchFortniteDetail_ != nullptr) {
        patchFortniteDetail_->setText("Fichiers IPS officiels FortPatcher-NX · " + selectedPatchLabel(config_));
    }
    if (hostsDetail_ != nullptr) {
        hostsDetail_->setText(epic ? "Retirée : Fortnite joint les serveurs officiels"
                                   : "Redirige *.epicgames.com vers " + config_.serverIp);
    }
    if (cmdDetail_ != nullptr) {
        cmdDetail_->setText(epic ? "UECommandLine.txt · AUTH_TYPE=exchangecode (compte Epic)"
                                 : "UECommandLine.txt · compte " + effectiveUsername(config_));
    }
    if (installBtn_ != nullptr) {
        installBtn_->setText(installBusy_ ? "Installation en cours…"
                                          : (epic ? "Préparer le mode Epic" : "Installer patchs & proxy"));
    }
    if (installInfo_ != nullptr) {
        if (installBusy_) {
            installInfo_->setText("Ne quitte pas Alkuone pendant l'installation.");
            installInfo_->setTextColor(vk::kIce);
        } else if (allInstalled_) {
            installInfo_->setText(epic ? "Mode Epic prêt : patchs Fortnite installés, redirections retirées."
                                       : "Tous les patchs sont installés.");
            installInfo_->setTextColor(vk::kInkMuted);
        } else {
            installInfo_->setText(epic ? "Appuie sur Préparer le mode Epic pour retirer les redirections locales."
                                       : "Des patchs manquent : appuie sur Installer patchs & proxy.");
            installInfo_->setTextColor(vk::kInkMuted);
        }
    }
}

void AlkuoneActivity::refreshEpicPage() {
    const bool valid = epicAuth_.valid();
    if (epicStatusPill_ != nullptr) {
        if (epicBusy_) {
            epicStatusPill_->set(epicDeviceCode_.empty() ? "Connexion…" : "En attente", vk::kIce);
        } else if (valid) {
            epicStatusPill_->set("Connecté", vk::kTeal);
        } else {
            epicStatusPill_->set("Non connecté", vk::kAmber);
        }
    }
    if (epicAccount_ != nullptr) {
        if (valid) {
            epicAccount_->setText("Connecté : " + (epicAuth_.displayName.empty() ? std::string("Epic") : epicAuth_.displayName));
        } else {
            epicAccount_->setText(epicBusy_ ? "Connexion en cours…" : "Aucun compte connecté");
        }
    }
    if (epicUrl_ != nullptr) {
        if (!epicUrlText_.empty()) {
            epicUrl_->setText(epicUrlText_);
        } else if (valid) {
            epicUrl_->setText("Compte déjà connecté — relance la connexion pour changer de compte.");
        } else {
            epicUrl_->setText("—");
        }
    }
    if (epicCode_ != nullptr) {
        epicCode_->setText(epicUserCode_.empty() ? "" : ("Code à valider : " + epicUserCode_));
    }
    if (epicHint_ != nullptr) {
        if (!epicError_.empty()) {
            epicHint_->setText("Erreur : " + epicError_);
            epicHint_->setTextColor(vk::kCoral);
        } else if (epicBusy_ && !epicDeviceCode_.empty()) {
            epicHint_->setText("En attente de validation sur epicgames.com… La page se met à jour automatiquement.");
            epicHint_->setTextColor(vk::kIce);
        } else {
            epicHint_->setText("Connecte ton compte Epic depuis un téléphone ou un PC : Alkuone te donne un lien et un code à valider.");
            epicHint_->setTextColor(vk::kInkSoft);
        }
    }
    if (epicLoginBtn_ != nullptr) {
        epicLoginBtn_->setVisibility(epicBusy_ ? a::Visibility::GONE : a::Visibility::VISIBLE);
        epicLoginBtn_->setText(valid ? "Reconnecter un compte Epic" : "Se connecter à Epic");
    }
    if (epicLogoutBtn_ != nullptr) {
        epicLogoutBtn_->setVisibility((!epicBusy_ && valid) ? a::Visibility::VISIBLE : a::Visibility::GONE);
    }
}

void AlkuoneActivity::refreshVersionsPage() {
    if (versionsCurrent_ != nullptr) {
        versionsCurrent_->setText("Version active : " + selectedPatchLabel(config_) + " · " +
                                  std::to_string(availablePatchVersions().size()) + " versions FortPatcher-NX");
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
        otaRepoLine_->setText(configured ? "Dépôt OTA : " + trim(config_.otaRepo)
                                         : "Aucun dépôt OTA configuré — renseigne owner/repo ci-dessous.");
    }

    std::string latest = "Dernière version : non vérifiée";
    std::string pill   = "Non vérifiée";
    NVGcolor color     = vk::kInkMuted;
    if (otaInstalled_) {
        latest = "Version " + otaInstalledVersion_ + " installée — redémarre Alkuone.";
        pill   = "Installée";
        color  = vk::kTeal;
    } else if (otaBusy_ && otaInstalling_) {
        latest = "Téléchargement de la mise à jour…";
        pill   = "En cours";
        color  = vk::kIce;
    } else if (otaBusy_) {
        latest = "Vérification de la dernière version…";
        pill   = "Vérification";
        color  = vk::kIce;
    } else if (!configured) {
        latest = "Dernière version : OTA désactivée";
        pill   = "Désactivée";
    } else if (!otaChecked_) {
        latest = "Dernière version : non vérifiée";
    } else if (!ota_.reachable) {
        latest = "Dernière version : vérification impossible";
        pill   = "Hors ligne";
        color  = vk::kAmber;
    } else if (ota_.newer) {
        latest = "Dernière version : " + ota_.remoteVersion;
        pill   = "Mise à jour dispo";
        color  = vk::kIris;
    } else {
        latest = "Dernière version : " + ota_.remoteVersion;
        pill   = "À jour";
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
                std::snprintf(buf, sizeof(buf), "Téléchargement de Alkuone %s · %d %%",
                              ota_.remoteVersion.c_str(), otaPercent_);
                otaProgressLabel_->setText(buf);
            }
            if (otaBar_ != nullptr) {
                otaBar_->set(static_cast<float>(otaPercent_) / 100.0f);
            }
        }
    }

    if (otaCheckBtn_ != nullptr) {
        const bool showCheck = !otaBusy_ && !otaInstalled_;
        otaCheckBtn_->setVisibility(showCheck ? a::Visibility::VISIBLE : a::Visibility::GONE);
        otaCheckBtn_->setText(otaChecked_ ? "Revérifier les mises à jour" : "Vérifier les mises à jour");
    }
    if (otaInstallBtn_ != nullptr) {
        const bool showInstall = !otaBusy_ && !otaInstalled_ && otaChecked_ && configured && ota_.reachable && ota_.newer;
        otaInstallBtn_->setVisibility(showInstall ? a::Visibility::VISIBLE : a::Visibility::GONE);
        if (ota_.newer) {
            otaInstallBtn_->setText("Installer Alkuone " + ota_.remoteVersion);
        }
    }
    if (otaRestartBtn_ != nullptr) {
        otaRestartBtn_->setVisibility(otaInstalled_ ? a::Visibility::VISIBLE : a::Visibility::GONE);
    }
}

// ---------------------------------------------------------------------------
// Settings helpers
// ---------------------------------------------------------------------------

void AlkuoneActivity::saveConfig() {
    if (!config_.save()) {
        addLog(LogSource::LAUNCHER, "Erreur sauvegarde config.ini");
        cu::error("Configuration", "Enregistrement impossible dans sdmc:/switch/Alkuone/config.ini.");
        return;
    }
    syncInstalled();
    addLog(LogSource::LAUNCHER, "Configuration enregistrée");
    refreshAll();
    cu::notify("Configuration enregistrée", cu::Toast::Done);
}

void AlkuoneActivity::setPlayMode(const std::string& mode) {
    if (mode != "local" && mode != "epic") {
        return;
    }
    if (toLower(trim(config_.playMode)) == mode) {
        return;
    }
    config_.playMode = mode;
    addLog(LogSource::LAUNCHER, mode == "epic" ? "Mode de jeu : serveur Epic officiel"
                                                 : "Mode de jeu : serveur prive local");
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
            cu::error("Mode Epic", joinLines(out.log));
            return;
        }
    } else {
        // Back to local: if local patches were already present, point them to the current server.
        syncInstalled();
    }
    saveConfig();
    if (mode == "epic" && needReboot) {
        cu::notice("globe", cu::Check::Warn, "Serveur Epic officiel activé",
                   "Redirections locales retirées (hosts, SSL CA, NIFM).\nRedémarre la console pour que Fortnite joigne les serveurs officiels Epic.");
    } else {
        cu::notify(mode == "epic" ? "Serveur Epic officiel active" : "Serveur prive local active", cu::Toast::Done);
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
    std::string err;
    if (hadHosts && !isEpicMode(config_) && !installHosts(config_.serverIp, err)) {
        addLog(LogSource::PATCHES, "Erreur MAJ hosts : " + err);
        cu::error("Redirection", "Mise à jour des hosts impossible :\n" + err);
    }
    if (hadCmd && !isEpicMode(config_) && !installCommandLine(config_, err)) {
        addLog(LogSource::PATCHES, "Erreur MAJ UECommandLine : " + err);
        cu::error("Ligne de commande", "Mise à jour de UECommandLine.txt impossible :\n" + err);
    }
}

void AlkuoneActivity::editServerIp() {
    auto alive = root_->aliveToken();
    cu::prompt_text("Adresse IPv4 du backend", config_.serverIp, 15, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        value = trim(value);
        if (!isValidIPv4(value)) {
            cu::error("Adresse invalide", "Entre une adresse IPv4 valide, par exemple 192.168.1.50.");
            return;
        }
        config_.serverIp = value;
        hasReport_       = false;
        addLog(LogSource::BACKEND, "IP serveur modifiée : " + value);
        saveConfig();
    });
}

void AlkuoneActivity::editUsername(bool onboarding) {
    auto alive = root_->aliveToken();
    cu::prompt_text("Nom du compte Reboot", config_.username, 32, [this, alive, onboarding](std::string value) {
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
            addLog(LogSource::LAUNCHER, "Compte modifié : " + value);
            saveConfig();
        }
    });
}

void AlkuoneActivity::editPassword(bool onboarding) {
    auto alive = root_->aliveToken();
    cu::prompt_text("Mot de passe (vide = défaut)", config_.password, 64, [this, alive, onboarding](std::string value) {
        if (alive.expired()) {
            return;
        }
        config_.password = value;
        if (onboarding) {
            refreshOnboarding();
        } else {
            addLog(LogSource::LAUNCHER, "Mot de passe mis à jour");
            saveConfig();
        }
    });
}

void AlkuoneActivity::editCustomArgs() {
    auto alive = root_->aliveToken();
    cu::prompt_text("Arguments UE supplémentaires", config_.customArgs, 128, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        config_.customArgs = trim(value);
        addLog(LogSource::PATCHES, "Arguments UE modifiés");
        saveConfig();
    });
}

void AlkuoneActivity::editOtaRepo() {
    auto alive = root_->aliveToken();
    cu::prompt_text("Dépôt GitHub OTA (owner/repo)", config_.otaRepo, 80, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        value = trim(value);
        if (!isValidOtaRepo(value)) {
            cu::error("Dépôt invalide", "Entre owner/repo, par exemple static270/Alkuone.");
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
    cu::prompt_text("Filtrer les logs", logTextFilter_, 40, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        logTextFilter_ = trim(value);
        refreshLogsPage();
    });
}

void AlkuoneActivity::toggleAutoUpdate() {
    config_.autoUpdateCheck = !config_.autoUpdateCheck;
    saveConfig();
}

void AlkuoneActivity::cycleLanguage() {
    config_.language = (config_.language == "en") ? "fr" : "en";
    saveConfig();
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
    cu::prompt_text("Recherche rapide", searchQuery_, 40, [this, alive, returnPage](std::string value) {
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
            testBackendConnection(config_.serverIp, config_.backendPort, config_.wsPort);
            focusLanding(PAGE_BACKEND);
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
                cu::notify("Compte Epic déjà connecté", cu::Toast::Done);
            }
            break;
        case PAGE_PROFILE:
            editUsername(false);
            break;
        default:
            break;
    }
}

void AlkuoneActivity::cycleSection(int delta) {
    int base = PAGE_PLAY;
    if (page_ == PAGE_PLAY || page_ == PAGE_PLAY_OPTIONS || page_ == PAGE_EPIC || page_ == PAGE_VERSIONS) {
        base = PAGE_PLAY;
    } else if (page_ == PAGE_SETTINGS || page_ == PAGE_PATCHES || page_ == PAGE_OTA) {
        base = PAGE_SETTINGS;
    } else if (page_ >= 0 && page_ < kNavCount && page_ != PAGE_SEARCH) {
        base = page_;
    }
    int next = (base + delta) % kNavCount;
    if (next < 0) {
        next += kNavCount;
    }
    if (next == page_) {
        return;
    }
    showPage(next);
    focusLanding(next);
}

void AlkuoneActivity::focusLanding(int page) {
    a::View* target = nullptr;
    int navIdx = -1;
    if (page < kNavCount) {
        navIdx = page;
    } else if (page == PAGE_PLAY_OPTIONS || page == PAGE_EPIC || page == PAGE_VERSIONS) {
        navIdx = PAGE_PLAY;
    } else if (page == PAGE_PATCHES || page == PAGE_OTA) {
        navIdx = PAGE_SETTINGS;
    }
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
        default:
            break;
    }
    if (target != nullptr && target->getVisibility() != a::Visibility::VISIBLE) {
        target = nullptr;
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
    const char* hint = "A : choisir   B : retour";
    switch (page_) {
        case PAGE_PLAY:
            hint = "X : options   B : retour";
            break;
        case PAGE_SERVERS:
            hint = "X : rechercher   B : retour";
            break;
        case PAGE_BACKEND:
            hint = "X : scanner   B : retour";
            break;
        case PAGE_LOGS:
            hint = "X : filtre   B : retour";
            break;
        case PAGE_SETTINGS:
            hint = "X : rechercher   B : retour";
            break;
        case PAGE_PLAY_OPTIONS:
            hint = "X : version   B : retour";
            break;
        case PAGE_PATCHES:
            hint = "X : installer   B : retour";
            break;
        case PAGE_OTA:
            hint = "X : vérifier MAJ   B : retour";
            break;
        case PAGE_PROFILE:
            hint = "X : nom   B : retour";
            break;
        case PAGE_EPIC:
            hint = "X : se connecter   B : retour";
            break;
        case PAGE_SEARCH:
            hint = "A : ouvrir   X : modifier   B : retour";
            break;
        default:
            break;
    }
    hintActionLabel_->setText(hint);
}

void AlkuoneActivity::refreshScanProgress() {
    if (serversScanBtn_ != nullptr) {
        serversScanBtn_->setText("Scan…");
    }
    if (serversMeta_ != nullptr) {
        serversMeta_->setText("Recherche des serveurs locaux (" + std::to_string(scanPercent_) + " %)…");
    }
    if (backendScanBtn_ != nullptr) {
        backendScanBtn_->setText("Scan en cours…");
    }
    if (backendProgressCard_ != nullptr) {
        backendProgressCard_->setVisibility(a::Visibility::VISIBLE);
    }
    if (backendProgressLabel_ != nullptr) {
        backendProgressLabel_->setText("Recherche de tous les backends & serveurs de jeu · " +
                                       std::to_string(scanPercent_) + " %");
    }
    if (backendBar_ != nullptr) {
        backendBar_->set(static_cast<float>(scanPercent_) / 100.0f);
    }
}

// ---------------------------------------------------------------------------
// Actions: Scan / Select / Test / Install / Restore / Launch / OTA
// ---------------------------------------------------------------------------

void AlkuoneActivity::startScanBackends() {
    if (scanBusy_) {
        return;
    }
    if (!netConnected()) {
        addLog(LogSource::BACKEND, "Scan annulé : Switch hors ligne");
        cu::error("Réseau requis", "Connecte la Switch au Wi-Fi du même réseau que le PC puis réessaie.");
        return;
    }
    scanBusy_    = true;
    scanPercent_ = 0;
    addLog(LogSource::BACKEND, "Scan LAN démarré (tous backends et serveurs de jeu)");
    refreshServersPage();
    refreshBackendPage();

    const std::string hint = config_.serverIp;
    const int preferredPort = config_.backendPort;
    auto alive = root_->aliveToken();
    a::async([this, alive, hint, preferredPort]() {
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
            addLog(LogSource::BACKEND, "Scan terminé : " + std::to_string(found.size()) + " serveur(s) trouvé(s)");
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
                    config_.save();
                    syncInstalled();
                    autoNote = " · selection auto : " + best->name + " " + best->ip + ":" +
                               std::to_string(config_.backendPort);
                    addLog(LogSource::BACKEND, "Backend auto-selectionne : " + best->name + " (" + best->ip +
                                                    ":" + std::to_string(config_.backendPort) + ")");
                }
            }
            refreshAll();
            if (found.empty()) {
                cu::notify("Aucun backend ni serveur de jeu trouvé", cu::Toast::Refused);
            } else if (!autoNote.empty()) {
                cu::notify(std::to_string(found.size()) + " serveur(s) détecté(s) — " + config_.backendName + " sélectionné",
                           cu::Toast::Done);
            } else {
                cu::notify(std::to_string(found.size()) + " serveur(s) détecté(s)", cu::Toast::Done);
            }
        });
    });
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
    if (!config_.save()) {
        cu::error("Configuration", "Impossible de sauvegarder le backend sélectionné.");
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
    hasReport_                   = true;
    addLog(LogSource::BACKEND, "Backend sélectionné : " + info.name + " (" + info.ip + ":" +
                                   std::to_string(config_.backendPort) + ")");
    serversDirty_ = true;
    backendResultsDirty_ = true;
    refreshAll();
    cu::notify(info.name + " sélectionné (" + info.ip + ":" + std::to_string(config_.backendPort) + ")",
               cu::Toast::Done);
}

void AlkuoneActivity::testBackendConnection(const std::string& ip, int httpPort, int wsPort) {
    if (testBusy_) {
        return;
    }
    testBusy_ = true;
    addLog(LogSource::BACKEND, "Test XMPP/MCP/TLS vers " + ip);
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
        addLog(LogSource::PATCHES, "Preparation mode Epic (patchs Fortnite, sans redirection locale)");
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
                    addLog(LogSource::BACKEND, "Epic : " + err);
                }
                refreshAll();
                if (!out.ok) {
                    cu::error("Échec de la préparation", joinLines(out.log));
                    return;
                }
                std::string rebootNote = needReboot
                                             ? "\nRedémarre la console pour décharger les redirections locales."
                                             : "";
                if (code.empty()) {
                    cu::notice("globe", cu::Check::Warn, "Mode Epic préparé",
                               "Redirections locales retirées et patchs Fortnite installés." + rebootNote +
                                   "\nConnecte ton compte Epic pour jouer sur les serveurs officiels.");
                    showPage(PAGE_EPIC);
                } else if (needReboot) {
                    cu::notice("globe", cu::Check::Warn, "Mode Epic préparé",
                               "Patchs Fortnite installés et redirections retirées." + rebootNote);
                } else {
                    cu::notice("check", cu::Check::Ok, "Mode Epic prêt",
                               "Fortnite se connectera aux serveurs officiels Epic.");
                }
            });
        });
        return;
    }

    addLog(LogSource::PATCHES, "Installation des patchs FortPatcher-NX, SSL CA, NIFM, hosts & UECommandLine");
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
                std::string msg = "Patchs Fortnite, SSL CA, NIFM, hosts et UECommandLine installés.\n"
                                  "Redémarre la console pour activer les patchs.";
                if (!rep.lines.empty()) {
                    msg += "\n\n" + joinLines(rep.lines);
                }
                cu::notice("check", cu::Check::Ok, "Patchs & proxy configurés", msg);
            } else {
                cu::error("Échec de l'installation", joinLines(out.log));
            }
        });
    });
}

void AlkuoneActivity::startRestore() {
    auto alive = root_->aliveToken();
    cu::confirm_danger(
        "Cette action retire les patchs Alkuone (Fortnite, SSL, NIFM), la redirection hosts et restaure "
        "UECommandLine.txt d'origine.\n\nAucune donnée de jeu n'est touchée.",
        "Réinitialiser", [this, alive]() {
            if (alive.expired()) {
                return;
            }
            std::vector<std::string> log = restoreAll();
            for (const auto& l : log) {
                addLog(LogSource::PATCHES, l);
            }
            refreshAll();
            cu::notice("restore", cu::Check::Ok, "Fichiers d'origine restaurés",
                       joinLines(log) + "\nRedémarre la console pour retirer les patchs du chargement.");
        });
}

void AlkuoneActivity::launchFortniteNow() {
    addLog(LogSource::LAUNCHER, "Lancement de Fortnite (010025400AECE000)");
    refreshAll();

    if (launchBtn_ != nullptr) {
        launchBtn_->setText("Lancement…");
    }
    a::Application::requestRedraw();

    auto alive = root_->aliveToken();
    a::delay(450, [this, alive]() {
        if (alive.expired()) {
            return;
        }
        if (launchBtn_ != nullptr) {
            launchBtn_->setText("JOUER");
        }
        Result rc = launchFortnite();
        if (R_FAILED(rc)) {
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "appletRequestLaunchApplication a échoué (0x%08X).\n"
                          "Essaie en mode mémoire complète : maintiens R en lançant hbmenu.",
                          static_cast<unsigned>(rc));
            addLog(LogSource::LAUNCHER, buf);
            cu::error("Erreur de lancement", buf);
        }
    });
}

void AlkuoneActivity::startLaunch() {
    if (installBusy_) {
        return;
    }

    if (isEpicMode(config_)) {
        // Official Epic servers: get a fresh exchange code from the device auth, write
        // UECommandLine.txt (AUTH_TYPE=exchangecode) and launch Fortnite.
        if (!epicAuth_.valid()) {
            cu::error("Lancement impossible",
                      "Aucun compte Epic connecté.\nOuvre Compte Epic et connecte-toi pour jouer sur les serveurs officiels.");
            showPage(PAGE_EPIC);
            return;
        }
        installBusy_ = true;
        addLog(LogSource::LAUNCHER, "Lancement mode Epic : demande du code d'échange");
        const bool needReboot = status_.ca || status_.nifm || status_.hosts;
        refreshAll();
        const Config cfg = config_;
        const EpicAuth auth = epicAuth_;
        auto alive = root_->aliveToken();
        a::async([this, alive, cfg, auth, needReboot]() {
            std::string err;
            std::string code = getEpicExchangeCode(auth, err);
            InstallOutcome out;
            if (code.empty()) {
                out.log.push_back("Connexion Epic: ECHEC - " + (err.empty() ? std::string("code indisponible") : err));
            } else {
                out = installEpic(cfg, code);
            }
            a::sync([this, alive, out, needReboot]() {
                if (alive.expired()) {
                    return;
                }
                installBusy_ = false;
                for (const auto& l : out.log) {
                    addLog(LogSource::PATCHES, l);
                }
                if (!out.ok) {
                    refreshAll();
                    cu::error("Lancement impossible", joinLines(out.log));
                    return;
                }
                if (needReboot) {
                    // Atmosphère only unloads hosts / exefs patches on reboot.
                    refreshAll();
                    cu::notice("globe", cu::Check::Warn, "Redémarrage requis",
                               "Redirections locales retirées et compte Epic prêt.\nRedémarre la console, puis relance Alkuone et JOUER pour jouer sur les serveurs officiels Epic.");
                    return;
                }
                launchFortniteNow();
            });
        });
        return;
    }

    if (!isValidIPv4(config_.serverIp)) {
        cu::error("Lancement impossible", "L'adresse du serveur est invalide.\nOuvre Backend ou Paramètres.");
        return;
    }

    addLog(LogSource::LAUNCHER, "Lancement mode serveur prive local vers " + config_.serverIp + ":" +
                                     std::to_string(config_.backendPort));
    InstallOutcome out = installAll(config_);
    for (const auto& l : out.log) {
        addLog(LogSource::PATCHES, l);
    }
    if (!out.ok) {
        refreshAll();
        cu::error("Lancement impossible", joinLines(out.log));
        return;
    }
    launchFortniteNow();
}

void AlkuoneActivity::startEpicLogin() {
    if (epicBusy_) {
        return;
    }
    if (!netConnected()) {
        cu::error("Connexion Epic", "Connecte la Switch à Internet puis réessaie.");
        return;
    }
    epicBusy_ = true;
    epicError_.clear();
    epicDeviceCode_.clear();
    epicUrlText_.clear();
    epicUserCode_.clear();
    addLog(LogSource::BACKEND, "Connexion Epic : demande du code d'appareil");
    refreshAll();

    auto alive = root_->aliveToken();
    a::async([this, alive]() {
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
                epicError_ = dc.error.empty() ? std::string("connexion Epic impossible") : dc.error;
                addLog(LogSource::BACKEND, "Epic : " + epicError_);
                refreshAll();
                cu::error("Connexion Epic", epicError_);
                return;
            }
            epicDeviceCode_ = dc.deviceCode;
            epicUrlText_ = dc.verificationUri;
            epicUserCode_ = dc.userCode;
            refreshAll();
            cu::notice("globe", cu::Check::Info, "Connexion Epic Games",
                       "Ouvre ce lien sur ton téléphone ou ton PC :\n" + dc.verificationUri +
                           (dc.userCode.empty() ? "" : "\nCode : " + dc.userCode));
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
                failMsg = err.empty() ? std::string("connexion Epic impossible") : err;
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
                addLog(LogSource::BACKEND, "Compte Epic connecté : " + name);
                refreshAll();
                cu::notify("Compte Epic connecté : " + name, cu::Toast::Done);
            });
        } else {
            const std::string msg = failed ? failMsg : std::string("délai dépassé — relance la connexion");
            a::sync([this, alive, msg]() {
                if (alive.expired()) {
                    return;
                }
                epicBusy_ = false;
                epicDeviceCode_.clear();
                epicUrlText_.clear();
                epicUserCode_.clear();
                epicError_ = msg;
                addLog(LogSource::BACKEND, "Epic : " + msg);
                refreshAll();
                cu::error("Connexion Epic", msg);
            });
        }
    });
}

void AlkuoneActivity::startEpicLogout() {
    auto alive = root_->aliveToken();
    cu::confirm_danger(
        "Déconnecter le compte Epic Games ?\n\nTu devras valider un nouveau code pour rejouer sur les serveurs officiels.",
        "Déconnecter", [this, alive]() {
            if (alive.expired()) {
                return;
            }
            clearEpicAuth();
            epicAuth_ = EpicAuth{};
            epicDeviceCode_.clear();
            epicUrlText_.clear();
            epicUserCode_.clear();
            epicError_.clear();
            addLog(LogSource::BACKEND, "Compte Epic déconnecté");
            refreshAll();
            cu::notify("Compte Epic déconnecté", cu::Toast::Done);
        });
}

void AlkuoneActivity::startOtaCheck(bool manual) {
    if (otaBusy_) {
        return;
    }
    const bool configured = !trim(config_.otaRepo).empty();
    if (!configured) {
        if (manual) {
            cu::error("Mise à jour OTA",
                      "Aucun dépôt OTA configuré.\nRenseigne owner/repo dans Paramètres > Mise à jour OTA.");
        }
        refreshOtaPage();
        return;
    }
    if (manual && !netConnected()) {
        cu::error("Mise à jour OTA", "Aucune connexion internet.");
        return;
    }

    otaBusy_       = true;
    otaInstalling_ = false;
    addLog(LogSource::LAUNCHER, "Vérification OTA : " + config_.otaRepo);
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
            addLog(LogSource::LAUNCHER, res.reachable ? ("OTA : dernière version " + res.remoteVersion) : ("OTA erreur : " + res.error));
            refreshOtaPage();
            if (!manual) {
                if (res.configured && res.reachable && res.newer) {
                    addLog(LogSource::LAUNCHER, "OTA : mise a jour " + res.remoteVersion +
                                                    " disponible, installation automatique");
                    cu::notify("Nouvelle mise à jour " + res.remoteVersion + " disponible — installation…",
                               cu::Toast::Info);
                    otaAuto_ = true;
                    startOtaInstall();
                }
                return;
            }
            if (!res.configured) {
                cu::error("Mise à jour OTA", "Aucun dépôt OTA configuré.");
            } else if (!res.reachable) {
                cu::error("Vérification impossible", res.error);
            } else if (res.newer) {
                cu::notify("Alkuone " + res.remoteVersion + " est disponible", cu::Toast::Info);
            } else {
                cu::notify("Alkuone est à jour", cu::Toast::Done);
            }
        });
    });
}

void AlkuoneActivity::startOtaInstall() {
    if (otaBusy_ || !ota_.newer) {
        return;
    }
    otaBusy_       = true;
    otaInstalling_ = true;
    otaInstalled_  = false;
    otaPercent_    = 0;
    const bool autoInstall = otaAuto_;
    otaAuto_ = false;
    addLog(LogSource::LAUNCHER, "Téléchargement OTA " + ota_.remoteVersion);
    refreshOtaPage();

    const Config cfg       = config_;
    const std::string self = selfPath_;
    const std::string sha  = ota_.sha256;
    auto alive = root_->aliveToken();
    a::async([this, alive, cfg, self, sha, autoInstall]() {
        auto last = std::make_shared<int>(-1);
        std::string err;
        const bool ok = otaInstall(cfg, sha, self, err, [this, alive, last](double fraction) {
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
        a::sync([this, alive, ok, err, autoInstall]() {
            if (alive.expired()) {
                return;
            }
            otaBusy_       = false;
            otaInstalling_ = false;
            otaInstalled_  = ok;
            if (ok) {
                otaInstalledVersion_ = ota_.remoteVersion;
                addLog(LogSource::LAUNCHER, "OTA installée : " + ota_.remoteVersion);
            } else {
                addLog(LogSource::LAUNCHER, "Échec OTA : " + err);
            }
            refreshOtaPage();
            if (!ok) {
                cu::error("Échec de la mise à jour", err + "\n\nL'ancien NRO n'a pas été modifié.");
            } else {
                cu::notify("Mise à jour installée", cu::Toast::Done);
                if (autoInstall) {
                    addLog(LogSource::LAUNCHER, "OTA : redémarrage automatique");
                    restartApp();
                }
            }
        });
    });
}

void AlkuoneActivity::restartApp() {
    if (prepareNextLoad(selfPath_)) {
        a::Application::quit();
    } else {
        cu::info("Relance Alkuone depuis hbmenu pour utiliser la nouvelle version.");
    }
}

} // namespace alkuone
