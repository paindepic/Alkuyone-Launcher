#include "screen.hpp"

#include "fsutil.hpp"
#include "launch.hpp"
#include "paths.hpp"
#include "version.hpp"

#include <switch.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <initializer_list>
#include <memory>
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
    cell->setGap(2.0f);
    cell->addView(vk::makeLabel(kicker, 10.5f, vk::kInkMuted, true));
    valueOut = vk::makeTitle("—", 16.5f, vk::kInk);
    subOut   = vk::makeLabel("", 11.0f, vk::kInkSoft, true);
    cell->addView(valueOut);
    cell->addView(subOut);
    return cell;
}

} // namespace

AlkuoneActivity::AlkuoneActivity(std::string selfPath) : selfPath_(std::move(selfPath)) {
    addLog(LogSource::LAUNCHER, "AlkuoneActivity: constructor start");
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
    addLog(LogSource::LAUNCHER, std::string("Alkuone ") + kAppVersion + " initialisé");
    addLog(LogSource::BACKEND, "Backend configuré : " + config_.serverIp + ":" + std::to_string(config_.backendPort));

    pageTitles_[PAGE_PLAY]         = "Home";
    pageTitles_[PAGE_SERVERS]      = "Serveurs";
    pageTitles_[PAGE_BACKEND]      = "Backend";
    pageTitles_[PAGE_LOGS]         = "Logs";
    pageTitles_[PAGE_INFO]         = "Info";
    pageTitles_[PAGE_SETTINGS]     = "Paramètres";
    pageTitles_[PAGE_PLAY_OPTIONS] = "Play > Options";
    pageTitles_[PAGE_PATCHES]      = "Fichiers internes";
    pageTitles_[PAGE_OTA]          = "Mise à jour OTA";
    pageTitles_[PAGE_PROFILE]      = "Profil";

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
        if (page_ == PAGE_PLAY_OPTIONS) {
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

    auto* card = new vk::GlassCard(22.0f, false, a::Axis::COLUMN, true);
    card->setWidth(620.0f);
    card->setPadding(30.0f, 34.0f, 30.0f, 34.0f);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setGap(14.0f);

    auto* head = new a::Box(a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setGap(14.0f);
    auto* logoBox = new vk::GlassCard(14.0f, false, a::Axis::ROW);
    logoBox->setWidth(54.0f);
    logoBox->setHeight(54.0f);
    logoBox->setPadding(0.0f, 0.0f, 0.0f, 0.0f);
    logoBox->setJustifyContent(a::JustifyContent::CENTER);
    auto* mark = new a::Image();
    mark->setImageFromRes("img/alkuone_mark.png");
    mark->setWidth(32.0f);
    mark->setHeight(32.0f);
    mark->setScalingType(a::ImageScalingType::FIT);
    logoBox->addView(mark);
    head->addView(logoBox);

    auto* titleCol = new a::Box(a::Axis::COLUMN);
    titleCol->setGap(3.0f);
    auto* wm = new a::Image();
    wm->setImageFromRes("img/alcyone_wordmark.png");
    wm->setWidth(144.0f);
    wm->setHeight(38.0f);
    wm->setScalingType(a::ImageScalingType::FIT);
    titleCol->addView(wm);
    titleCol->addView(vk::makeLabel("Crée ton profil Reboot pour commencer", 13.5f, vk::kInkSoft, true));
    head->addView(titleCol);
    card->addView(head);

    auto* userRow = new vk::GlassCard(14.0f, true);
    userRow->setHeight(66.0f);
    userRow->setPadding(0.0f, 18.0f, 0.0f, 16.0f);
    userRow->setGap(14.0f);
    userRow->addView(vk::makeIconTile("user", vk::kTeal, 38.0f));
    auto* ut = new a::Box(a::Axis::COLUMN);
    ut->setGrow(1.0f);
    ut->setGap(1.0f);
    ut->addView(vk::makeTitle("Nom du compte", 15.5f, vk::kInk));
    ut->addView(vk::makeLabel("Affiché dans le lanceur et envoyé au backend", 12.0f, vk::kInkMuted, true));
    userRow->addView(ut);
    onbUserVal_ = vk::makeLabel("Player", 14.5f, vk::kInk, true);
    userRow->addView(onbUserVal_);
    userRow->addView(chevron());
    userRow->registerClickAction([this](a::View*) {
        editUsername(true);
        return true;
    });
    card->addView(userRow);

    auto* passRow = new vk::GlassCard(14.0f, true);
    passRow->setHeight(66.0f);
    passRow->setPadding(0.0f, 18.0f, 0.0f, 16.0f);
    passRow->setGap(14.0f);
    passRow->addView(vk::makeIconTile("lock", vk::kIris, 38.0f));
    auto* pt = new a::Box(a::Axis::COLUMN);
    pt->setGrow(1.0f);
    pt->setGap(1.0f);
    pt->addView(vk::makeTitle("Mot de passe (optionnel)", 15.5f, vk::kInk));
    pt->addView(vk::makeLabel("Vide = compte local @projectreboot.dev", 12.0f, vk::kInkMuted, true));
    passRow->addView(pt);
    onbPassVal_ = vk::makeLabel("(défaut)", 14.5f, vk::kInk, true);
    passRow->addView(onbPassVal_);
    passRow->addView(chevron());
    passRow->registerClickAction([this](a::View*) {
        editPassword(true);
        return true;
    });
    card->addView(passRow);

    auto* submitBtn = new vk::AuroraButton("Créer mon profil et continuer", true, "check", 54.0f);
    submitBtn->setMarginTop(6.0f);
    submitBtn->registerClickAction([this](a::View*) {
        finishOnboarding();
        return true;
    });
    card->addView(submitBtn);

    card->addView(vk::makeLabel("Modifiable à tout moment dans Profil ou Paramètres.", 12.0f, vk::kInkMuted, true));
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
    auto* bar = new vk::GlassSidebar();
    bar->setWidth(278.0f);
    bar->setPadding(22.0f, 18.0f, 14.0f, 18.0f);
    bar->setDefaultFocusedIndex(3); // navBox

    auto* head = new a::Box(a::Axis::ROW);
    head->setAlignItems(a::AlignItems::CENTER);
    head->setGap(11.0f);
    head->setMarginBottom(18.0f);

    auto* logoBox = new vk::GlassCard(13.0f, false, a::Axis::ROW);
    logoBox->setWidth(44.0f);
    logoBox->setHeight(44.0f);
    logoBox->setPadding(0.0f, 0.0f, 0.0f, 0.0f);
    logoBox->setJustifyContent(a::JustifyContent::CENTER);
    auto* mark = new a::Image();
    mark->setImageFromRes("img/alkuone_mark.png");
    mark->setWidth(25.0f);
    mark->setHeight(25.0f);
    mark->setScalingType(a::ImageScalingType::FIT);
    logoBox->addView(mark);
    head->addView(logoBox);

    auto* names = new a::Box(a::Axis::COLUMN);
    names->setGap(2.0f);
    auto* wordmark = new a::Image();
    wordmark->setImageFromRes("img/alcyone_wordmark.png");
    wordmark->setWidth(110.0f);
    wordmark->setHeight(28.0f);
    wordmark->setScalingType(a::ImageScalingType::FIT);
    names->addView(wordmark);
    names->addView(vk::makeLabel("Alkuone · by static270", 11.0f, vk::kInkMuted, true));
    head->addView(names);
    bar->addView(head);

    auto* profile = new vk::GlassCard(14.0f, true);
    profile->setHeight(60.0f);
    profile->setAlignItems(a::AlignItems::CENTER);
    profile->setGap(10.0f);
    profile->setPadding(0.0f, 10.0f, 0.0f, 10.0f);
    profile->setMarginBottom(14.0f);
    profile->setAccessibilityRole(a::AccessibilityRole::BUTTON);

    auto* avatar = new a::Box(a::Axis::ROW);
    avatar->setWidth(40.0f);
    avatar->setHeight(40.0f);
    avatar->setCornerRadius(20.0f);
    avatar->setBackgroundLinearGradient(vk::kIce, vk::kIris, a::ViewBackground::HORIZONTAL_LINEAR);
    avatar->setAlignItems(a::AlignItems::CENTER);
    avatar->setJustifyContent(a::JustifyContent::CENTER);
    avatarImg_ = new a::Image();
    avatarImg_->setWidth(36.0f);
    avatarImg_->setHeight(36.0f);
    avatarImg_->setCornerRadius(18.0f);
    avatarImg_->setScalingType(a::ImageScalingType::FILL);
    avatarImg_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    avatar->addView(avatarImg_);
    profile->addView(avatar);

    auto* ptext = new a::Box(a::Axis::COLUMN);
    ptext->setGrow(1.0f);
    ptext->setGap(1.0f);
    userName_ = vk::makeTitle("Player", 15.5f, vk::kInk);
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

    auto* searchCard = new vk::GlassCard(12.0f, true);
    searchCard->setHeight(40.0f);
    searchCard->setPadding(0.0f, 12.0f, 0.0f, 12.0f);
    searchCard->setGap(9.0f);
    searchCard->setMarginBottom(14.0f);
    searchCard->setAccessibilityRole(a::AccessibilityRole::BUTTON);
    auto* sicon = new CadranIcon();
    sicon->setIcon("search");
    sicon->setColor(vk::kInkMuted);
    sicon->setWidth(15.0f);
    sicon->setHeight(15.0f);
    searchCard->addView(sicon);
    searchCard->addView(vk::makeLabel("Trouver un réglage", 13.5f, vk::kInkMuted, true));
    searchCard->registerClickAction([this](a::View*) {
        search();
        return true;
    });
    bar->addView(searchCard);

    auto* navBox = new a::Box(a::Axis::COLUMN);
    navBox->setGap(5.0f);
    static const char* kIcons[kNavCount] = { "gamepad", "search", "server", "code", "info", "settings" };
    for (int i = 0; i < kNavCount; ++i) {
        nav_[i] = new vk::NavItem(kIcons[i], pageTitles_[i], [this, i]() { showPage(i); });
        navBox->addView(nav_[i]);
    }
    bar->addView(navBox);

    bar->addView(growSpacer());

    auto* netRow = new a::Box(a::Axis::ROW);
    netRow->setAlignItems(a::AlignItems::CENTER);
    netRow->setPadding(0.0f, 4.0f, 0.0f, 4.0f);
    netRow->setMarginBottom(8.0f);
    netPill_ = new vk::StatusPill("Hors ligne", vk::kAmber);
    netRow->addView(netPill_);
    bar->addView(netRow);

    bar->addView(vk::makeLabel("A : choisir  B : retour  + : quitter", 10.5f, vk::kInkMuted, true));
    return bar;
}

// ---------------------------------------------------------------------------
// Content Stage
// ---------------------------------------------------------------------------

a::Box* AlkuoneActivity::buildContent() {
    auto* content = new a::Box(a::Axis::COLUMN);
    content->setGrow(1.0f);
    content->setPadding(26.0f, 38.0f, 20.0f, 38.0f);

    auto* top = new a::Box(a::Axis::ROW);
    top->setAlignItems(a::AlignItems::CENTER);
    top->setMarginBottom(16.0f);
    titleLabel_ = vk::makeTitle(pageTitles_[PAGE_PLAY], 30.0f, vk::kInk);
    top->addView(titleLabel_);
    top->addView(growSpacer());
    top->addView(new vk::StatusPill(std::string("v") + kAppVersion, vk::kTeal));
    content->addView(top);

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

    // Hero card
    auto* hero = new vk::GlassCard(18.0f, false, a::Axis::COLUMN, true);
    hero->setAlignItems(a::AlignItems::STRETCH);
    hero->setPadding(18.0f, 22.0f, 18.0f, 22.0f);
    hero->setGap(14.0f);

    auto* upper = new a::Box(a::Axis::ROW);
    upper->setGap(18.0f);
    upper->setAlignItems(a::AlignItems::STRETCH);

    // Left column: Title + build + PLAY ON selector
    auto* leftCol = new a::Box(a::Axis::COLUMN);
    leftCol->setGrow(1.0f);
    leftCol->setGap(8.0f);
    leftCol->addView(vk::makeLabel("ALKUONE  |  FORTNITE PRIVATE SERVER", 11.0f, vk::kTeal, true));
    leftCol->addView(vk::makeTitle("Fortnite Switch", 28.0f, vk::kInk));
    leftCol->addView(vk::makeLabel("FortPatcher-NX · 4.30 à 40.40 · 120 patchs", 12.0f, vk::kInkSoft, true));

    leftCol->addView(vk::makeLabel("PLAY ON (SÉLECTION BACKEND)", 10.5f, vk::kInkMuted, true));
    auto* pickRow = new a::Box(a::Axis::ROW);
    pickRow->setGap(8.0f);
    playBackendBtn_ = new vk::AuroraButton("Backend actif", false, "server", 40.0f);
    playBackendBtn_->setGrow(1.0f);
    playBackendBtn_->registerClickAction([this](a::View*) {
        cycleBackend();
        return true;
    });
    pickRow->addView(playBackendBtn_);

    auto* scanMini = new vk::AuroraButton("", false, "search", 40.0f);
    scanMini->setWidth(44.0f);
    scanMini->registerClickAction([this](a::View*) {
        showPage(PAGE_BACKEND);
        startScanBackends();
        return true;
    });
    pickRow->addView(scanMini);
    leftCol->addView(pickRow);
    upper->addView(leftCol);

    // Right column: Status + PLAY button + Patch/Proxy button
    auto* rightCard = new vk::GlassCard(14.0f, false, a::Axis::COLUMN);
    rightCard->setWidth(300.0f);
    rightCard->setAlignItems(a::AlignItems::STRETCH);
    rightCard->setPadding(16.0f, 18.0f, 16.0f, 18.0f);
    rightCard->setGap(10.0f);

    playStatusPill_ = new vk::StatusPill("À installer", vk::kAmber);
    rightCard->addView(playStatusPill_);
    playStatusSub_ = vk::makeLabel("Installe les patchs avant de lancer", 12.0f, vk::kInkSoft, true);
    rightCard->addView(playStatusSub_);

    launchBtn_ = new vk::AuroraButton("PLAY", true, "gamepad", 52.0f);
    launchBtn_->registerClickAction([this](a::View*) {
        startLaunch();
        return true;
    });
    rightCard->addView(launchBtn_);

    playInstallBtn_ = new vk::AuroraButton("Installer patchs & proxy", false, "shield", 38.0f);
    playInstallBtn_->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    rightCard->addView(playInstallBtn_);
    upper->addView(rightCard);
    hero->addView(upper);

    // Bottom account bar inside hero card
    auto* acct = new vk::GlassCard(12.0f, false, a::Axis::ROW);
    acct->setHeight(54.0f);
    acct->setPadding(0.0f, 14.0f, 0.0f, 12.0f);
    acct->setGap(12.0f);
    playAvatarImg_ = new a::Image();
    playAvatarImg_->setWidth(34.0f);
    playAvatarImg_->setHeight(34.0f);
    playAvatarImg_->setCornerRadius(17.0f);
    playAvatarImg_->setScalingType(a::ImageScalingType::FILL);
    playAvatarImg_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    acct->addView(playAvatarImg_);

    auto* userCol = new a::Box(a::Axis::COLUMN);
    userCol->setGrow(1.0f);
    userCol->addView(vk::makeLabel("PLAYING AS", 9.5f, vk::kInkMuted, true));
    playUserVal_ = vk::makeTitle(effectiveUsername(config_), 14.5f, vk::kInk);
    userCol->addView(playUserVal_);
    acct->addView(userCol);

    auto* passCol = new a::Box(a::Axis::COLUMN);
    passCol->setGrow(1.0f);
    passCol->addView(vk::makeLabel("PASSWORD", 9.5f, vk::kInkMuted, true));
    playPassVal_ = vk::makeLabel("(défaut)", 13.5f, vk::kInkSoft, true);
    passCol->addView(playPassVal_);
    acct->addView(passCol);

    auto* optsBtn = new vk::AuroraButton("Options", false, "settings", 34.0f);
    optsBtn->setWidth(118.0f);
    optsBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PLAY_OPTIONS);
        return true;
    });
    acct->addView(optsBtn);

    auto* profBtn = new vk::AuroraButton("Profil", false, "user", 34.0f);
    profBtn->setWidth(104.0f);
    profBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_PROFILE);
        return true;
    });
    acct->addView(profBtn);

    hero->addView(acct);
    page->addView(hero);

    // 4-column status strip card
    auto* strip = new vk::GlassCard(14.0f, false, a::Axis::ROW);
    strip->setPadding(14.0f, 20.0f, 14.0f, 20.0f);
    strip->setGap(16.0f);
    strip->addView(makeStripCell("SERVEURS", stripServersVal_, stripServersSub_));
    strip->addView(makeStripCell("BACKEND", stripBackendVal_, stripBackendSub_));
    strip->addView(makeStripCell("PATCHS", stripPatchesVal_, stripPatchesSub_));
    strip->addView(makeStripCell("XMPP / MCP", stripXmppVal_, stripXmppSub_));
    page->addView(strip);

    // Recent Activity mini console card
    auto* recentHead = new a::Box(a::Axis::ROW);
    recentHead->setAlignItems(a::AlignItems::CENTER);
    recentHead->setMarginTop(2.0f);
    recentHead->addView(vk::makeLabel("ACTIVITÉ RÉCENTE", 11.5f, vk::kInkMuted, true));
    recentHead->addView(growSpacer());
    auto* allLogsBtn = new vk::AuroraButton("Tous les logs", false, "code", 30.0f);
    allLogsBtn->setWidth(148.0f);
    allLogsBtn->registerClickAction([this](a::View*) {
        showPage(PAGE_LOGS);
        return true;
    });
    recentHead->addView(allLogsBtn);
    page->addView(recentHead);

    recentLogsBox_ = new vk::GlassCard(14.0f, false, a::Axis::COLUMN);
    recentLogsBox_->setAlignItems(a::AlignItems::STRETCH);
    recentLogsBox_->setPadding(12.0f, 16.0f, 12.0f, 16.0f);
    recentLogsBox_->setGap(4.0f);
    recentLogsBox_->setMinHeight(104.0f);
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

    auto* row = new vk::GlassCard(16.0f, true);
    row->setMinHeight(86.0f);
    row->setPadding(16.0f, 22.0f, 16.0f, 20.0f);
    row->setGap(16.0f);
    row->addView(vk::makeIconTile("settings", vk::kIce, 42.0f));
    auto* texts = new a::Box(a::Axis::COLUMN);
    texts->setGrow(1.0f);
    texts->setGap(3.0f);
    texts->addView(vk::makeTitle("Arguments de lancement personnalisés", 16.5f, vk::kInk));
    texts->addView(vk::makeLabel("Arguments supplémentaires passés à UECommandLine.txt", 12.5f, vk::kInkSoft, true));
    row->addView(texts);
    optionsArgsVal_ = vk::makeLabel("Aucun", 13.5f, vk::kInkMuted, true);
    row->addView(optionsArgsVal_);
    row->addView(chevron());
    row->registerClickAction([this](a::View*) {
        editCustomArgs();
        return true;
    });
    page->addView(row);

    auto* resetCard = new vk::GlassCard(16.0f, false);
    resetCard->setHeight(82.0f);
    resetCard->setPadding(0.0f, 22.0f, 0.0f, 20.0f);
    resetCard->setGap(16.0f);
    resetCard->setMarginTop(10.0f);
    resetCard->addView(vk::makeIconTile("restore", vk::kAmber, 42.0f));
    auto* rt = new a::Box(a::Axis::COLUMN);
    rt->setGrow(1.0f);
    rt->addView(vk::makeTitle("Réinitialiser les patchs", 16.5f, vk::kInk));
    rt->addView(vk::makeLabel("Restaure les fichiers d'origine de la console", 12.5f, vk::kInkSoft, true));
    resetCard->addView(rt);
    auto* resetBtn = new vk::AuroraButton("Réinitialiser", false, "restore", 38.0f);
    resetBtn->setWidth(158.0f);
    resetBtn->registerClickAction([this](a::View*) {
        startRestore();
        return true;
    });
    resetCard->addView(resetBtn);
    page->addView(resetCard);

    page->addView(growSpacer());
    auto* backBtn = new vk::AuroraButton("Retour à Home", false, "chevron-left", 44.0f);
    backBtn->setWidth(180.0f);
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
    auto* card = new vk::GlassCard(14.0f, false, a::Axis::COLUMN);
    card->setAlignItems(a::AlignItems::STRETCH);
    card->setPadding(16.0f, 20.0f, 16.0f, 22.0f);
    card->setGap(9.0f);
    const NVGcolor accent = statusColorForBackend(info);
    card->setAccentStrip(accent, true);

    auto* top = new a::Box(a::Axis::ROW);
    top->setAlignItems(a::AlignItems::CENTER);
    top->setGap(10.0f);
    std::string heading = info.name + (forBackendPage ? " accessible" : "");
    top->addView(vk::makeTitle(heading, 19.0f, vk::kInk));

    std::string launcherTag = "Reboot";
    if (info.kind == "corev2") {
        launcherTag = "CoreV2";
    } else if (info.kind == "retilted") {
        launcherTag = "Retilted";
    } else if (info.kind == "neonite") {
        launcherTag = "Neonite";
    }
    top->addView(new vk::StatusPill(launcherTag, vk::kIce));
    top->addView(growSpacer());
    top->addView(new vk::StatusPill(info.statusText, accent));
    card->addView(top);

    card->addView(vk::makeLabel(info.detail, 13.0f, vk::kInkSoft, true));

    auto* actions = new a::Box(a::Axis::ROW);
    actions->setGap(10.0f);
    actions->setMarginTop(4.0f);
    auto* useBtn = new vk::AuroraButton(forBackendPage ? "Sélectionner" : "Utiliser", true, "check", 38.0f);
    useBtn->setWidth(156.0f);
    useBtn->registerClickAction([this, info](a::View*) {
        selectBackend(info);
        return true;
    });
    actions->addView(useBtn);

    auto* testBtn = new vk::AuroraButton("Tester XMPP/MCP", false, "bolt", 38.0f);
    testBtn->setWidth(182.0f);
    testBtn->registerClickAction([this, info](a::View*) {
        testBackendConnection(info.ip, info.httpPort > 0 ? info.httpPort : 3551, info.wsPort > 0 ? info.wsPort : 80);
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
    serversMeta_ = vk::makeLabel("Battle Royale · serveurs locaux & matchmaking", 13.5f, vk::kInkSoft, true);
    topRow->addView(serversMeta_);
    topRow->addView(growSpacer());
    serversScanBtn_ = new vk::AuroraButton("Rechercher", false, "refresh", 38.0f);
    serversScanBtn_->setWidth(150.0f);
    serversScanBtn_->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    topRow->addView(serversScanBtn_);
    page->addView(topRow);

    serversEmpty_ = new vk::GlassCard(18.0f, false, a::Axis::COLUMN);
    serversEmpty_->setGrow(1.0f);
    serversEmpty_->setAlignItems(a::AlignItems::CENTER);
    serversEmpty_->setJustifyContent(a::JustifyContent::CENTER);
    serversEmpty_->setPadding(30.0f, 30.0f, 30.0f, 30.0f);
    serversEmpty_->setGap(10.0f);
    serversEmpty_->addView(vk::makeTitle("Aucun serveur disponible", 26.0f, vk::kInk));
    serversEmpty_->addView(vk::makeLabel("Héberge un serveur (CoreV2, Reboot, Retilted, Neonite) puis scanne.",
                                         13.5f, vk::kInkSoft, true));
    auto* emptyBtn = new vk::AuroraButton("Scanner le réseau local", true, "search", 46.0f);
    emptyBtn->setMarginTop(10.0f);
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

    auto* cur = new vk::GlassCard(16.0f, false, a::Axis::COLUMN, true);
    cur->setAlignItems(a::AlignItems::STRETCH);
    cur->setPadding(16.0f, 20.0f, 16.0f, 20.0f);
    cur->setGap(10.0f);

    auto* curTop = new a::Box(a::Axis::ROW);
    curTop->setAlignItems(a::AlignItems::CENTER);
    auto* curText = new a::Box(a::Axis::COLUMN);
    curText->setGrow(1.0f);
    curText->setGap(2.0f);
    backendCurrentTitle_ = vk::makeTitle("Backend actif", 19.0f, vk::kInk);
    backendCurrentSub_   = vk::makeLabel("127.0.0.1:3551", 13.0f, vk::kInkSoft, true);
    curText->addView(backendCurrentTitle_);
    curText->addView(backendCurrentSub_);
    curTop->addView(curText);

    backendTestBtn_ = new vk::AuroraButton("Tester connexion", false, "bolt", 38.0f);
    backendTestBtn_->setWidth(174.0f);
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
    backendScanBtn_ = new vk::AuroraButton("Scanner le réseau", true, "search", 44.0f);
    backendScanBtn_->setGrow(1.0f);
    backendScanBtn_->registerClickAction([this](a::View*) {
        startScanBackends();
        return true;
    });
    bar->addView(backendScanBtn_);

    auto* proxyPatchBtn = new vk::AuroraButton("Installer patchs & proxy", false, "shield", 44.0f);
    proxyPatchBtn->setGrow(1.0f);
    proxyPatchBtn->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    bar->addView(proxyPatchBtn);
    page->addView(bar);

    backendProgressCard_ = new vk::GlassCard(14.0f, false, a::Axis::COLUMN);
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
        logTabBtn_[i] = new vk::AuroraButton(kLabels[i], i == 0, nullptr, 36.0f);
        logTabBtn_[i]->setWidth(116.0f);
        logTabBtn_[i]->registerClickAction([this, f](a::View*) {
            logSourceFilter_ = f;
            refreshLogsPage();
            return true;
        });
        tabs->addView(logTabBtn_[i]);
    }
    tabs->addView(growSpacer());
    auto* clearBtn = new vk::AuroraButton("Effacer", false, "restore", 36.0f);
    clearBtn->setWidth(122.0f);
    clearBtn->registerClickAction([this](a::View*) {
        clearLogs();
        addLog(LogSource::LAUNCHER, "Logs effacés");
        refreshAll();
        return true;
    });
    tabs->addView(clearBtn);
    page->addView(tabs);

    // Filter input card
    auto* filterCard = new vk::GlassCard(12.0f, true);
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

    // Scrollable terminal log card
    auto* termCard = new vk::GlassCard(14.0f, false, a::Axis::COLUMN, true);
    termCard->setGrow(1.0f);
    termCard->setAlignItems(a::AlignItems::STRETCH);
    termCard->setPadding(12.0f, 16.0f, 12.0f, 16.0f);

    auto* scroll = new a::ScrollingFrame();
    scroll->setGrow(1.0f);
    logLinesBox_ = new a::Box(a::Axis::COLUMN);
    logLinesBox_->setGap(4.0f);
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

    auto* top = new vk::GlassCard(16.0f, false, a::Axis::ROW, true);
    top->setPadding(20.0f, 22.0f, 20.0f, 20.0f);
    top->setGap(16.0f);
    auto* logoBox = new vk::GlassCard(16.0f, false, a::Axis::ROW);
    logoBox->setWidth(68.0f);
    logoBox->setHeight(68.0f);
    logoBox->setPadding(0.0f, 0.0f, 0.0f, 0.0f);
    logoBox->setJustifyContent(a::JustifyContent::CENTER);
    auto* mark = new a::Image();
    mark->setImageFromRes("img/alkuone_mark.png");
    mark->setWidth(40.0f);
    mark->setHeight(40.0f);
    mark->setScalingType(a::ImageScalingType::FIT);
    logoBox->addView(mark);
    top->addView(logoBox);

    auto* texts = new a::Box(a::Axis::COLUMN);
    texts->setGrow(1.0f);
    texts->setGap(4.0f);
    auto* infoWordmark = new a::Image();
    infoWordmark->setImageFromRes("img/alcyone_wordmark.png");
    infoWordmark->setWidth(164.0f);
    infoWordmark->setHeight(44.0f);
    infoWordmark->setScalingType(a::ImageScalingType::FIT);
    texts->addView(infoWordmark);
    texts->addView(vk::makeTitle("Alkuone · by static270", 15.5f, vk::kTeal));
    texts->addView(vk::makeLabel(std::string("Reboot Launcher sur Nintendo Switch · version ") + kAppVersion, 12.5f,
                                 vk::kInkSoft, true));
    top->addView(texts);
    top->addView(new vk::StatusPill("GPLv3", vk::kIris));
    page->addView(top);

    auto* body = new vk::GlassCard(16.0f, false, a::Axis::COLUMN);
    body->setAlignItems(a::AlignItems::STRETCH);
    body->setPadding(18.0f, 22.0f, 18.0f, 22.0f);
    body->setGap(10.0f);
    body->setMarginTop(12.0f);
    auto para = [&](const std::string& text) {
        auto* l = vk::makeLabel(text, 13.5f, vk::kInkSoft);
        l->setLineHeight(1.35f);
        body->addView(l);
    };
    para("Alkuone prépare Fortnite Switch pour un backend Reboot local (CoreV2, Retilted, Neonite, LawinServer) : "
         "patchs NSO FortPatcher-NX (120 fichiers IPS), bypass SSL CA, patch NIFM, redirection hosts Atmosphère et UECommandLine.txt.");
    para("La connexion Switch -> proxy TLS 443 -> HTTP / MCP / XMPP Matchmaking peut être vérifiée depuis l'onglet Backend.");
    para("Interface : Aurore · Cadran (GPLv3). Patchs : FortPatcher-NX (MIT), exefs_patches. Référence : FortniteSwitchLatestLauncher.");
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
        auto* card = new vk::GlassCard(16.0f, true);
        card->setMinHeight(60.0f);
        card->setPadding(8.0f, 18.0f, 8.0f, 16.0f);
        card->setGap(14.0f);
        card->setMarginTop(7.0f);
        card->addView(vk::makeIconTile(icon, accent, 34.0f));
        auto* texts = new a::Box(a::Axis::COLUMN);
        texts->setGrow(1.0f);
        texts->setGap(1.0f);
        texts->addView(vk::makeTitle(title, 15.0f, vk::kInk));
        texts->addView(vk::makeLabel(subtitle, 11.5f, vk::kInkSoft, true));
        card->addView(texts);
        if (trailingText != nullptr) {
            auto* lbl = vk::makeLabel(trailingText, 13.0f, vk::kInk, true);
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

    makeRow("globe", vk::kIce, "Langue", "Choisis la langue utilisée dans le lanceur", cfgLang_, "Français", true,
            [this]() { cycleLanguage(); });
    makeRow("eye", vk::kIris, "Thème", "Système visuel du lanceur", dummyTheme, "Nuit boréale", false,
            []() { cu::notify("Thème Nuit boréale (verre givré)", cu::Toast::Info); });
    makeRow("package", vk::kTeal, "Fichiers internes", "Patchs FortPatcher-NX, SSL, NIFM, hosts et proxy", dummyFiles,
            nullptr, true, [this]() { showPage(PAGE_PATCHES); });
    makeRow("folder", vk::kAmber, "Dossier d'installation", "sdmc:/switch/Alkuone/config.ini", dummyDir,
            "Patchs & proxy", true, [this]() { startInstall(true); });
    makeRow("server", vk::kTeal, "Adresse du serveur", "IPv4 du backend Reboot", cfgIp_, "", true,
            [this]() { editServerIp(); });
    makeRow("user", vk::kIce, "Profil Reboot", "Avatar, nom du compte et fond de lobby", cfgUser_, "", true,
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
    auto* intro = vk::makeLabel("Patchs Atmosphère & proxy pour connecter Fortnite au backend Reboot.", 13.5f,
                                vk::kInkSoft, true);
    intro->setMarginBottom(6.0f);
    page->addView(intro);

    struct RowDef {
        const char* icon;
        NVGcolor accent;
        const char* title;
        const char* detail;
    };
    const RowDef rows[5] = {
        { "download", vk::kTeal, "Patchs Fortnite (NSO)", "Fichiers IPS officiels FortPatcher-NX · 120 versions" },
        { "shield", vk::kIce, "Bypass SSL CA", "Sysmodule ssl · accepte le certificat du proxy 443" },
        { "bolt", vk::kAmber, "Patch NIFM", "Désactive le test de connexion de la console" },
        { "globe", vk::kIris, "Redirection hosts", "Redirige *.epicgames.com vers le serveur" },
        { "code", vk::kTeal, "Ligne de commande", "UECommandLine.txt · compte Reboot" },
    };
    for (int i = 0; i < 5; ++i) {
        auto* row = new vk::GlassCard(14.0f, false);
        row->setHeight(60.0f);
        row->setPadding(0.0f, 18.0f, 0.0f, 16.0f);
        row->setGap(14.0f);
        row->setMarginTop(7.0f);
        row->addView(vk::makeIconTile(rows[i].icon, rows[i].accent, 34.0f));
        auto* texts = new a::Box(a::Axis::COLUMN);
        texts->setGrow(1.0f);
        texts->setGap(1.0f);
        texts->addView(vk::makeTitle(rows[i].title, 15.0f, vk::kInk));
        a::Label* detail = vk::makeLabel(rows[i].detail, 12.0f, vk::kInkSoft, true);
        texts->addView(detail);
        if (i == 3) {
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

    installBtn_ = new vk::AuroraButton("Installer patchs & proxy", true, "shield", 54.0f);
    installBtn_->registerClickAction([this](a::View*) {
        startInstall(true);
        return true;
    });
    page->addView(installBtn_);

    auto* note = vk::makeLabel("Redémarre la console après l'installation. Lance pc/reboot-lan-proxy.py sur le PC.",
                               12.0f, vk::kInkMuted, true);
    note->setMarginTop(8.0f);
    page->addView(note);
    return page;
}

a::Box* AlkuoneActivity::buildOtaPage() {
    auto* page = new a::Box(a::Axis::COLUMN);

    auto* card = new vk::GlassCard(16.0f, false);
    card->setPadding(18.0f, 22.0f, 18.0f, 20.0f);
    card->setGap(16.0f);
    card->addView(vk::makeIconTile("upload", vk::kTeal, 48.0f));
    auto* texts = new a::Box(a::Axis::COLUMN);
    texts->setGrow(1.0f);
    texts->setGap(3.0f);
    otaCurrent_ = vk::makeTitle(std::string("Alkuone ") + kAppVersion, 24.0f, vk::kInk);
    otaLatest_  = vk::makeLabel("Dernière version : non vérifiée", 13.5f, vk::kInkSoft, true);
    texts->addView(otaCurrent_);
    texts->addView(otaLatest_);
    card->addView(texts);
    otaStatusPill_ = new vk::StatusPill("Non vérifiée", vk::kInkMuted);
    card->addView(otaStatusPill_);
    page->addView(card);

    otaRepoLine_ = vk::makeLabel("", 12.5f, vk::kInkMuted, true);
    otaRepoLine_->setMarginTop(10.0f);
    otaRepoLine_->setMarginLeft(4.0f);
    page->addView(otaRepoLine_);

    auto* repoRow = new vk::GlassCard(14.0f, true);
    repoRow->setHeight(62.0f);
    repoRow->setPadding(0.0f, 18.0f, 0.0f, 16.0f);
    repoRow->setGap(12.0f);
    repoRow->setMarginTop(10.0f);
    repoRow->addView(vk::makeIconTile("upload", vk::kIce, 34.0f));
    auto* rt = new a::Box(a::Axis::COLUMN);
    rt->setGrow(1.0f);
    rt->addView(vk::makeTitle("Dépôt OTA GitHub", 15.0f, vk::kInk));
    rt->addView(vk::makeLabel("Format owner/repo", 12.0f, vk::kInkMuted, true));
    repoRow->addView(rt);
    repoRow->addView(chevron());
    repoRow->registerClickAction([this](a::View*) {
        editOtaRepo();
        return true;
    });
    page->addView(repoRow);

    otaProgressCard_ = new vk::GlassCard(16.0f, false, a::Axis::COLUMN);
    otaProgressCard_->setAlignItems(a::AlignItems::STRETCH);
    otaProgressCard_->setPadding(16.0f, 20.0f, 16.0f, 20.0f);
    otaProgressCard_->setGap(10.0f);
    otaProgressCard_->setMarginTop(14.0f);
    otaProgressLabel_ = vk::makeLabel("Téléchargement…", 13.5f, vk::kInkSoft, true);
    otaProgressCard_->addView(otaProgressLabel_);
    otaBar_ = new ck::Bar();
    otaBar_->setHeight(10.0f);
    otaProgressCard_->addView(otaBar_);
    otaProgressCard_->setVisibility(a::Visibility::GONE);
    page->addView(otaProgressCard_);

    page->addView(growSpacer());

    otaInstallBtn_ = new vk::AuroraButton("Installer la mise à jour", true, "download", 54.0f);
    otaInstallBtn_->registerClickAction([this](a::View*) {
        startOtaInstall();
        return true;
    });
    otaInstallBtn_->setVisibility(a::Visibility::GONE);
    page->addView(otaInstallBtn_);

    otaRestartBtn_ = new vk::AuroraButton("Redémarrer Alkuone", true, "refresh", 54.0f);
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

    auto* head = new vk::GlassCard(16.0f, false, a::Axis::ROW, true);
    head->setPadding(16.0f, 20.0f, 16.0f, 20.0f);
    head->setGap(16.0f);

    auto* avFrame = new a::Box(a::Axis::ROW);
    avFrame->setWidth(72.0f);
    avFrame->setHeight(72.0f);
    avFrame->setCornerRadius(36.0f);
    avFrame->setBackgroundLinearGradient(vk::kTeal, vk::kIris, a::ViewBackground::HORIZONTAL_LINEAR);
    avFrame->setAlignItems(a::AlignItems::CENTER);
    avFrame->setJustifyContent(a::JustifyContent::CENTER);
    profileAvatarImg_ = new a::Image();
    profileAvatarImg_->setWidth(66.0f);
    profileAvatarImg_->setHeight(66.0f);
    profileAvatarImg_->setCornerRadius(33.0f);
    profileAvatarImg_->setScalingType(a::ImageScalingType::FILL);
    profileAvatarImg_->setImageFromRes(std::string("img/avatars/") + config_.avatar);
    avFrame->addView(profileAvatarImg_);
    head->addView(avFrame);

    auto* ht = new a::Box(a::Axis::COLUMN);
    ht->setGrow(1.0f);
    ht->setGap(3.0f);
    profileName_ = vk::makeTitle(effectiveUsername(config_), 22.0f, vk::kInk);
    profileMail_ = vk::makeLabel("player@projectreboot.dev", 13.0f, vk::kInkSoft, true);
    ht->addView(profileName_);
    ht->addView(profileMail_);
    head->addView(ht);

    auto* editUserBtn = new vk::AuroraButton("Nom", false, "user", 38.0f);
    editUserBtn->setWidth(112.0f);
    editUserBtn->registerClickAction([this](a::View*) {
        editUsername(false);
        return true;
    });
    head->addView(editUserBtn);

    auto* editPassBtn = new vk::AuroraButton("Mot de passe", false, "lock", 38.0f);
    editPassBtn->setWidth(156.0f);
    editPassBtn->registerClickAction([this](a::View*) {
        editPassword(false);
        return true;
    });
    head->addView(editPassBtn);
    page->addView(head);

    auto* avLabel = vk::makeTitle("Avatars (23)", 16.0f, vk::kInk);
    avLabel->setMarginTop(14.0f);
    avLabel->setMarginBottom(6.0f);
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
            auto* tile = new vk::GlassCard(12.0f, true);
            tile->setWidth(76.0f);
            tile->setHeight(76.0f);
            tile->setPadding(4.0f, 4.0f, 4.0f, 4.0f);
            tile->setJustifyContent(a::JustifyContent::CENTER);
            auto* img = new a::Image();
            img->setWidth(66.0f);
            img->setHeight(66.0f);
            img->setCornerRadius(10.0f);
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
    lobbyHead->addView(vk::makeTitle("Fond de lobby", 16.0f, vk::kInk));
    lobbyHead->addView(growSpacer());
    profileLobbyVal_ = vk::makeLabel(config_.lobby, 12.5f, vk::kTeal, true);
    lobbyHead->addView(profileLobbyVal_);
    page->addView(lobbyHead);

    auto* lobbyRow = new a::Box(a::Axis::ROW);
    lobbyRow->setGap(8.0f);
    static const char* kLobbies[] = {
        "alcyone", "classic", "season2", "season4", "season5", "season6", "winterfest",
    };
    for (const char* id : kLobbies) {
        std::string full  = std::string(id) + ".jpg";
        std::string thumb = std::string("img/lobby/") + id + "-thumb.jpg";
        auto* card = new vk::GlassCard(10.0f, true);
        card->setWidth(98.0f);
        card->setHeight(64.0f);
        card->setPadding(3.0f, 3.0f, 3.0f, 3.0f);
        card->setJustifyContent(a::JustifyContent::CENTER);
        auto* img = new a::Image();
        img->setWidth(92.0f);
        img->setHeight(58.0f);
        img->setCornerRadius(8.0f);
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

void AlkuoneActivity::selectAvatar(const std::string& filename) {
    config_.avatar = filename;
    addLog(LogSource::LAUNCHER, "Avatar sélectionné : " + filename);
    saveConfig();
}

void AlkuoneActivity::selectLobby(const std::string& filename) {
    config_.lobby = filename;
    addLog(LogSource::LAUNCHER, "Fond de lobby sélectionné : " + filename);
    saveConfig();
}

// ---------------------------------------------------------------------------
// Navigation & Refresh
// ---------------------------------------------------------------------------

void AlkuoneActivity::showPage(int page) {
    if (page < 0 || page >= kPageCount) {
        return;
    }
    addLog(LogSource::LAUNCHER, "showPage: " + pageTitles_[page]);
    page_ = page;
    for (int i = 0; i < kPageCount; ++i) {
        if (pageBox_[i] != nullptr) {
            pageBox_[i]->setVisibility(i == page ? a::Visibility::VISIBLE : a::Visibility::GONE);
        }
    }
    int navIdx = page < kNavCount ? page : (page == PAGE_PLAY_OPTIONS ? PAGE_PLAY : PAGE_SETTINGS);
    for (int i = 0; i < kNavCount; ++i) {
        if (nav_[i] != nullptr) {
            nav_[i]->setSelected(i == navIdx);
        }
    }
    if (titleLabel_ != nullptr) {
        titleLabel_->setText(pageTitles_[page]);
    }
    refreshAll();
    addLog(LogSource::LAUNCHER, "showPage done: " + pageTitles_[page]);
}

void AlkuoneActivity::refreshAll() {
    status_       = checkStatus(config_);
    allInstalled_ = status_.fortnite && status_.ca && status_.nifm && status_.hosts && status_.cmdline;
    addLog(LogSource::LAUNCHER, std::string("Patch status: fortnite=") + (status_.fortnite ? "yes" : "no") +
                                     " ca=" + (status_.ca ? "yes" : "no") +
                                     " nifm=" + (status_.nifm ? "yes" : "no") +
                                     " hosts=" + (status_.hosts ? "yes" : "no") +
                                     " cmdline=" + (status_.cmdline ? "yes" : "no"));
    traceLog("refreshAll: onboarding");
    refreshOnboarding();
    traceLog("refreshAll: profile");
    refreshProfile();
    traceLog("refreshAll: network");
    refreshNetwork();
    traceLog("refreshAll: play page");
    refreshPlayPage();
    traceLog("refreshAll: play options");
    refreshPlayOptionsPage();
    traceLog("refreshAll: servers page");
    refreshServersPage();
    traceLog("refreshAll: backend page");
    refreshBackendPage();
    traceLog("refreshAll: logs page");
    refreshLogsPage();
    traceLog("refreshAll: settings page");
    refreshSettingsPage();
    traceLog("refreshAll: patches page");
    refreshPatchesPage();
    traceLog("refreshAll: ota page");
    refreshOtaPage();
    traceLog("refreshAll: profile page");
    refreshProfilePage();
    traceLog("refreshAll: done");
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
    if (avatarImg_ != nullptr && !config_.avatar.empty()) {
        traceLog("refreshProfile: loading avatar " + config_.avatar);
        avatarImg_->setImageFromRes("img/avatars/" + config_.avatar);
        traceLog("refreshProfile: avatar loaded");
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
    if (profileAvatarImg_ != nullptr && !config_.avatar.empty()) {
        profileAvatarImg_->setImageFromRes("img/avatars/" + config_.avatar);
    }
    if (profileLobbyVal_ != nullptr) {
        profileLobbyVal_->setText(config_.lobby);
    }
}

void AlkuoneActivity::refreshNetwork() {
    traceLog("refreshNetwork: querying nifm");
    const bool online = netConnected();
    traceLog(online ? "refreshNetwork: online" : "refreshNetwork: offline");
    if (netPill_ != nullptr) {
        netPill_->set(online ? "Réseau OK" : "Hors ligne", online ? vk::kTeal : vk::kAmber);
    }
}

void AlkuoneActivity::refreshPlayPage() {
    traceLog("refreshPlayPage: start");
    const std::string bLabel = config_.backendName.empty() ? config_.serverIp : (config_.backendName + " · " + config_.serverIp);
    if (playBackendBtn_ != nullptr) {
        if (backends_.size() > 1) {
            playBackendBtn_->setText(bLabel + " (" + std::to_string(backends_.size()) + ")");
        } else {
            playBackendBtn_->setText(bLabel);
        }
    }
    if (playStatusPill_ != nullptr) {
        playStatusPill_->set(allInstalled_ ? "Prêt à jouer" : "Patchs requis",
                             allInstalled_ ? vk::kTeal : vk::kAmber);
    }
    if (playStatusSub_ != nullptr) {
        playStatusSub_->setText(allInstalled_ ? "Redirection active vers " + config_.serverIp
                                              : "Clique Installer patchs & proxy");
    }
    if (playInstallBtn_ != nullptr) {
        playInstallBtn_->setText(installBusy_ ? "Installation en cours…" : "Installer patchs & proxy");
    }
    if (playAvatarImg_ != nullptr && !config_.avatar.empty()) {
        playAvatarImg_->setImageFromRes("img/avatars/" + config_.avatar);
    }
    if (playUserVal_ != nullptr) {
        playUserVal_->setText(effectiveUsername(config_));
    }
    if (playPassVal_ != nullptr) {
        playPassVal_->setText(config_.password.empty() ? "(défaut)" : "••••••••");
    }

    if (stripServersVal_ != nullptr) {
        stripServersVal_->setText(backends_.empty() ? "Off" : std::to_string(backends_.size()) + " actif(s)");
    }
    if (stripServersSub_ != nullptr) {
        stripServersSub_->setText(backends_.empty() ? "Scanner dans Serveurs" : "LAN détecté");
    }
    if (stripBackendVal_ != nullptr) {
        stripBackendVal_->setText(config_.backendName.empty() ? "Configuré" : config_.backendName);
    }
    if (stripBackendSub_ != nullptr) {
        stripBackendSub_->setText(config_.serverIp + ":" + std::to_string(config_.backendPort));
    }
    if (stripPatchesVal_ != nullptr) {
        stripPatchesVal_->setText(allInstalled_ ? "Installés" : "Incomplets");
    }
    if (stripPatchesSub_ != nullptr) {
        stripPatchesSub_->setText(allInstalled_ ? "120 IPS + SSL + NIFM" : "Requis avant Play");
    }
    if (stripXmppVal_ != nullptr) {
        stripXmppVal_->setText(hasReport_ ? ((lastReport_.xmppOk && lastReport_.mcpOk) ? "OK" : "Partiel") : "—");
    }
    if (stripXmppSub_ != nullptr) {
        stripXmppSub_->setText(hasReport_ ? (lastReport_.proxyReachable ? "Proxy TLS 443 OK" : "Proxy 443 absent") : "Non testé");
    }

    if (recentLogsBox_ != nullptr) {
        traceLog("refreshPlayPage: clearing recent logs box");
        recentLogsBox_->clearViews(true);
        traceLog("refreshPlayPage: recent logs box cleared");
        auto recent = getRecentLogs(4);
        if (recent.empty()) {
            recentLogsBox_->addView(vk::makeLabel("Aucune activité récente.", 12.0f, vk::kInkMuted, true));
        } else {
            for (const auto& e : recent) {
                std::string line = "[" + e.timestamp + "] [" + logSourceName(e.source) + "] " + e.message;
                recentLogsBox_->addView(vk::makeLabel(line, 11.5f, vk::kInkSoft, true));
            }
        }
        traceLog("refreshPlayPage: done");
    }
}

void AlkuoneActivity::refreshPlayOptionsPage() {
    if (optionsArgsVal_ != nullptr) {
        std::string extra = trim(config_.customArgs);
        optionsArgsVal_->setText(extra.empty() ? "Aucun" : extra);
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
    if (serversEmpty_ == nullptr || serversList_ == nullptr) {
        return;
    }
    if (backends_.empty()) {
        serversEmpty_->setVisibility(a::Visibility::VISIBLE);
        serversList_->setVisibility(a::Visibility::GONE);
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
                backendProgressLabel_->setText("Recherche Retilted / CoreV2 / Neonite / Reboot · " +
                                               std::to_string(scanPercent_) + " %");
            }
            if (backendBar_ != nullptr) {
                backendBar_->set(static_cast<float>(scanPercent_) / 100.0f);
            }
        }
    }
    if (backendResultsList_ != nullptr) {
        backendResultsList_->clearViews(true);
        const size_t limit = backends_.size() > 3 ? 3 : backends_.size();
        for (size_t i = 0; i < limit; ++i) {
            backendResultsList_->addView(makeServerCard(backends_[i], true));
        }
    }
}

void AlkuoneActivity::refreshLogsPage() {
    if (logFilterVal_ != nullptr) {
        std::string f = trim(logTextFilter_);
        logFilterVal_->setText(f.empty() ? "Filtrer les lignes…" : "Filtre : " + f);
    }
    if (logLinesBox_ == nullptr) {
        return;
    }
    traceLog("refreshLogsPage: clearing log lines box");
    logLinesBox_->clearViews(true);
    traceLog("refreshLogsPage: log lines box cleared");
    auto entries = getLogs(logSourceFilter_, logTextFilter_);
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
    if (patchPill_[0] != nullptr) {
        patchPill_[0]->set(status_.fortnite ? "Installés" : "Absents", status_.fortnite ? vk::kTeal : vk::kAmber);
    }
    if (patchPill_[1] != nullptr) {
        patchPill_[1]->set(status_.ca ? "Installé" : "Absent", status_.ca ? vk::kTeal : vk::kAmber);
    }
    if (patchPill_[2] != nullptr) {
        patchPill_[2]->set(status_.nifm ? "Installé" : "Absent", status_.nifm ? vk::kTeal : vk::kAmber);
    }
    if (patchPill_[3] != nullptr) {
        patchPill_[3]->set(status_.hosts ? "Active" : "Inactive", status_.hosts ? vk::kTeal : vk::kAmber);
    }
    if (patchPill_[4] != nullptr) {
        patchPill_[4]->set(status_.cmdline ? "Configurée" : "Absente", status_.cmdline ? vk::kTeal : vk::kAmber);
    }
    if (hostsDetail_ != nullptr) {
        hostsDetail_->setText("Redirige *.epicgames.com vers " + config_.serverIp);
    }
    if (cmdDetail_ != nullptr) {
        cmdDetail_->setText("UECommandLine.txt · compte " + effectiveUsername(config_));
    }
    if (installBtn_ != nullptr) {
        installBtn_->setText(installBusy_ ? "Installation en cours…" : "Installer patchs & proxy");
    }
    if (installInfo_ != nullptr) {
        if (installBusy_) {
            installInfo_->setText("Ne quitte pas Alkuone pendant l'installation.");
            installInfo_->setTextColor(vk::kIce);
        } else if (allInstalled_) {
            installInfo_->setText("Tous les patchs sont installés.");
            installInfo_->setTextColor(vk::kInkMuted);
        } else {
            installInfo_->setText("Des patchs manquent : appuie sur Installer patchs & proxy.");
            installInfo_->setTextColor(vk::kInkMuted);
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
    bool hadCmd = readFile(kUeCommandLinePath, cmdText) && cmdText.find("-AUTH_TYPE=epic") != std::string::npos;
    std::string err;
    if (hadHosts && !installHosts(config_.serverIp, err)) {
        addLog(LogSource::PATCHES, "Erreur MAJ hosts : " + err);
        cu::error("Redirection", "Mise à jour des hosts impossible :\n" + err);
    }
    if (hadCmd && !installCommandLine(config_, err)) {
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
    auto alive = root_->aliveToken();
    cu::prompt_text("Trouver un réglage", "", 32, [this, alive](std::string value) {
        if (alive.expired()) {
            return;
        }
        const std::string q = toLower(trim(value));
        if (q.empty()) {
            return;
        }
        auto has = [&q](std::initializer_list<const char*> words) {
            for (const char* w : words) {
                if (q.find(w) != std::string::npos) {
                    return true;
                }
            }
            return false;
        };
        if (has({ "log", "activ", "console", "journal" })) {
            showPage(PAGE_LOGS);
        } else if (has({ "backend", "retilted", "corev2", "neonite", "lawin", "xmpp", "mcp" })) {
            showPage(PAGE_BACKEND);
        } else if (has({ "profil", "profile", "avatar", "lobby" })) {
            showPage(PAGE_PROFILE);
        } else if (has({ "serveur", "server", "browser", "match" })) {
            showPage(PAGE_SERVERS);
        } else if (has({ "param", "setting", "lang", "theme", "ip", "compte", "password" })) {
            showPage(PAGE_SETTINGS);
        } else if (has({ "option", "arg" })) {
            showPage(PAGE_PLAY_OPTIONS);
        } else if (has({ "patch", "proxy", "ssl", "nifm", "interne" })) {
            showPage(PAGE_PATCHES);
        } else if (has({ "ota", "maj", "update" })) {
            showPage(PAGE_OTA);
        } else if (has({ "info", "static270", "credit", "licence" })) {
            showPage(PAGE_INFO);
        } else if (has({ "play", "home", "jouer", "fortnite", "lancer" })) {
            showPage(PAGE_PLAY);
        } else {
            cu::notify("Aucun réglage trouvé pour « " + trim(value) + " »", cu::Toast::Refused);
        }
    });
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
    addLog(LogSource::BACKEND, "Scan LAN démarré (Retilted / CoreV2 / Neonite / Reboot)");
    refreshServersPage();
    refreshBackendPage();

    const std::string hint = config_.serverIp;
    auto alive = root_->aliveToken();
    a::async([this, alive, hint]() {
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
                refreshServersPage();
                refreshBackendPage();
            });
        });
        a::sync([this, alive, found]() {
            if (alive.expired()) {
                return;
            }
            scanBusy_ = false;
            scanDone_ = true;
            backends_ = found;
            addLog(LogSource::BACKEND, "Scan terminé : " + std::to_string(found.size()) + " backend(s) trouvé(s)");
            for (const auto& b : found) {
                addLog(LogSource::BACKEND, b.name + " · " + b.detail);
            }
            refreshAll();
            if (found.empty()) {
                cu::notify("Aucun backend trouvé sur le réseau local", cu::Toast::Refused);
            } else {
                cu::notify(std::to_string(found.size()) + " backend(s) accessible(s)", cu::Toast::Done);
            }
        });
    });
}

void AlkuoneActivity::selectBackend(const BackendInfo& info) {
    config_.serverIp    = info.ip;
    config_.backendName = info.name;
    config_.backendPort = info.httpPort > 0 ? info.httpPort : 3551;
    config_.wsPort      = info.wsPort > 0 ? info.wsPort : 80;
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
    lastReport_.backendName      = info.name;
    hasReport_                   = true;
    addLog(LogSource::BACKEND, "Backend sélectionné : " + info.name + " (" + info.ip + ")");
    refreshAll();
    cu::notify(info.name + " sélectionné (" + info.ip + ")", cu::Toast::Done);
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

void AlkuoneActivity::startLaunch() {
    if (installBusy_) {
        return;
    }
    if (!isValidIPv4(config_.serverIp)) {
        cu::error("Lancement impossible", "L'adresse du serveur est invalide.\nOuvre Backend ou Paramètres.");
        return;
    }

    InstallOutcome out = installAll(config_);
    for (const auto& l : out.log) {
        addLog(LogSource::PATCHES, l);
    }
    if (!out.ok) {
        refreshAll();
        cu::error("Lancement impossible", joinLines(out.log));
        return;
    }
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
            launchBtn_->setText("PLAY");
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
