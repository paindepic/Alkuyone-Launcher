#pragma once

// Alkuone's main screen: "Graphite" UI (Aurore / Cadran) with Core-style Home
// (Play, server mode switch Epic/local, backend selector, 4-column status
// strip, Recent Activity), Serveurs, Backend scanner, Logs console, Info (by
// static270), Paramètres, Play > Options, Version Fortnite (switchable
// FortPatcher-NX patches), Fichiers internes / Patchs, OTA, Profil, Compte
// Epic (official servers device auth) and a quick-search page.
//
// Controller shortcuts: A select, B back, X context action, Y quick search,
// + quick menu, L/R previous/next section. Every screen is usable with the
// pad alone; B never leads to a dead end.

#include "artwork.hpp"
#include "backup.hpp"
#include "backend.hpp"
#include "config.hpp"
#include "epic.hpp"
#include "gallery.hpp"
#include "logger.hpp"
#include "mcp.hpp"
#include "ota.hpp"
#include "patches.hpp"
#include "profiles.hpp"
#include "selfcheck.hpp"
#include "views.hpp"

#include <aurore.hpp>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace alkuone {

class AlkuoneActivity : public aurore::Activity {
  public:
    explicit AlkuoneActivity(std::string selfPath);
    ~AlkuoneActivity() override;
    aurore::View* createContentView() override { return root_; }
    void willAppear(bool resetState = false) override;

  private:
    static constexpr int kNavCount  = 7;
    static constexpr int kPageCount = 26;
    enum Page {
        PAGE_PLAY = 0,
        PAGE_SERVERS,
        PAGE_BACKEND,
        PAGE_SHOP,
        PAGE_LOGS,
        PAGE_INFO,
        PAGE_SETTINGS,
        PAGE_PLAY_OPTIONS,
        PAGE_PATCHES,
        PAGE_OTA,
        PAGE_PROFILE,
        PAGE_EPIC,
        PAGE_VERSIONS,
        PAGE_SEARCH,
        PAGE_BACKEND_SETUP,
        PAGE_WHATS_NEW,
        PAGE_DIAGNOSTICS,
        PAGE_KEYARTS,
        PAGE_SELFCHECK,
        PAGE_REPAIR,
        PAGE_PROFILES,
        PAGE_GAMESERVER,
        PAGE_BOTPRESETS,
        PAGE_PLAYERS,
        PAGE_GALLERY,
        PAGE_BACKUP,
    };

    aurore::Box* buildMainLayout();
    aurore::Box* buildOnboarding();
    aurore::Box* buildSidebar();
    aurore::Box* buildContent();

    aurore::Box* buildPlayPage();
    aurore::Box* buildServersPage();
    aurore::Box* buildBackendPage();
    aurore::Box* buildShopPage();
    aurore::Box* buildLogsPage();
    aurore::Box* buildInfoPage();
    aurore::Box* buildSettingsPage();
    aurore::Box* buildPlayOptionsPage();
    aurore::Box* buildPatchesPage();
    aurore::Box* buildOtaPage();
    aurore::Box* buildProfilePage();
    aurore::Box* buildEpicPage();
    aurore::Box* buildVersionsPage();
    void populateVersionsPage();
    aurore::Box* buildSearchPage();
    aurore::Box* buildBackendSetupPage();
    aurore::Box* buildWhatsNewPage();
    aurore::Box* buildDiagnosticsPage();
    aurore::Box* buildKeyartPage();
    aurore::Box* buildSelfCheckPage();
    aurore::Box* buildRepairPage();
    aurore::Box* buildProfilesPage();
    aurore::Box* buildGameServerPage();
    aurore::Box* buildBotPresetsPage();
    aurore::Box* buildPlayersPage();
    aurore::Box* buildGalleryPage();
    aurore::Box* buildBackupPage();
    aurore::Box* buildWelcome();
    aurore::Box* buildWizard();
    void buildUi();
    void registerRootActions();
    void rebuildUi();
    void finishWelcome();
    void applyDisplayPrefs(bool trace = false);
    void cycleTheme();
    void cycleTextSize();

    aurore::Box* makeServerCard(const BackendInfo& info, bool forBackendPage);
    aurore::Box* makeSlotCard(int index);
    aurore::Box* makeGameServerCard(const GameServerInfo& gs);
    void scheduleSlotChecks();
    void selectAvatar(const std::string& filename);
    void selectLobby(const std::string& filename);
    void cycleBackend();

    void showPage(int page);
    void refreshActivePage();
    void refreshScanProgress();
    void updateNavVisibility();
    void refreshOnboardingChoice();
    void finishOnboarding();
    void refreshAll();
    void refreshOnboarding();
    void refreshProfile();
    void refreshNetwork();
    void refreshPlayPage();
    void refreshServersPage();
    void refreshBackendPage();
    void refreshSlotsList();
    void refreshShopPage();
    void refreshLogsPage();
    void refreshSettingsPage();
    void refreshPlayOptionsPage();
    void refreshPatchesPage();
    void refreshOtaPage();
    void refreshProfilePage();
    void refreshEpicPage();
    void refreshVersionsPage();
    void refreshSearchPage();
    void refreshBackendSetupPage();
    void refreshDiagnosticsPage();
    void refreshKeyartPage();
    void refreshSelfCheckPage();
    void refreshRepairPage();
    void refreshProfilesPage();
    void refreshGameServerPage();
    void refreshBotPresetsPage();
    void refreshPlayersPage();
    void refreshGalleryPage();
    void refreshBackupPage();
    void startBackupExport();
    void confirmRestoreBackup(const backup::BackupInfo& info);
    void restoreBackupNow(const backup::BackupInfo& info);
    void reloadAfterRestore();
    std::string backupContentsText(const backup::BackupInfo& info) const;
    void refreshWizard();
    void openSelfCheck();
    void openRepair();
    void runSelfCheck();
    void repairAll();
    void resetConfiguration();
    void resetConfigNow();
    void clearAllCaches();
    void clearCachesNow();
    void openWizard();
    void finishWizard(bool useBackend);
    void startWizardTest();
    void loadCaches();
    void saveShopCache();

    // Player profiles (v0.9.0)
    void loadProfilesAtStartup();
    void syncActiveProfileFromConfig();
    void applyProfileToConfig(const PlayerProfile& profile);
    void openProfiles();
    void openProfileSwitcher();
    void switchProfile(const std::string& id);
    void createProfileFlow();
    void deleteProfileFlow(const std::string& id);
    void bumpActiveProfileLaunch();

    // Local game server control (v0.9.0)
    void startGameServerStatus(bool userRequested);
    void startGameServerAction(const std::string& action);
    void changeLocalServerPort();

    // Bot difficulty presets (v0.9.0)
    void startBotsFetch(bool announce);
    void startBotsApply(const std::string& id);

    // Players online (v1.1.0)
    void startPlayersFetch(bool announce);

    // Screenshot gallery (v1.1.0)
    void startCaptureScreenshot();
    void selectScreenshot(const std::string& name);
    void deleteScreenshot(const std::string& name);

    // Local API on the LAN (v1.1.0)
    void toggleLocalApi();
    void showLocalApiInfo();
    void publishLocalApiState();
    std::string localApiAddressText() const;
    std::string pageTimesText() const;
    void exportDiagnostics();
    void clearKeyartCache();
    void toggleAutoSelectFastest();
    void startSlotBatchCheck(bool pickFastest);
    void startBackendSetupTest();
    void useDetectedBackend();
    bool setupTarget(std::string& host, int& port) const;
    void openWhatsNew();

    // Quick search, quick menu (+) & controller navigation.
    void search();
    void openQuickSearch();
    void openQuickMenu();
    void runQuickAction(int action);
    void contextAction();
    void cycleSection(int delta);
    void focusLanding(int page);
    void updateHints();
    NVGcolor sectionAccent(int page) const;
    int navPageForIndex(int index) const;
    int navIndexForPage(int page) const;
    bool isLocalOnlyPage(int page) const;
    void editServerIp();
    void editUsername(bool onboarding = false);
    void editPassword(bool onboarding = false);
    void editCustomArgs();
    void editOtaRepo();
    void editLogFilter();
    void syncInstalled();
    void saveConfig();
    void setPlayMode(const std::string& mode);

    void startScanBackends();
    void selectBackend(const BackendInfo& info);
    void mergeScanIntoSlots();
    void activateSlot(int index);
    void setDefaultSlot(int index);
    void addSlotFlow();
    void deleteSlot(int index);
    void startSlotCheck(int index, bool announce = false);
    void startMcpProbe(bool announce);
    void startGameServersFetch(bool announce);
    void startShopRefresh(bool announce);
    void startShopPurchase(const ShopItem& item);
    void testBackendConnection(const std::string& ip, int httpPort, int wsPort);
    void startInstall(bool verifyAfter = false);
    void startRestore();
    void startLaunch();
    void refreshLaunchUi();
    void cancelLaunch();
    void resetLaunchSequence();
    void failLaunchStep(const std::string& step, const std::string& hint);
    void toggleSound();
    void toggleAutoStartGameServer();
    void startEpicLogin();
    void startEpicLogout();
    void startOtaCheck(bool manual);
    void startOtaInstall();
    void restartApp();

    // v0.5.0 robustness: no network action may leave a spinner running.
    void watchdogBusy();

    // v0.5.0 visuals: shared frame clock, page transition, key art scene,
    // SD-card artwork download and reduced motion.
    void tickFrame();
    void applyPageAnim();
    void updateKeyartScene();
    int focusedSeasonIndex();
    bool anyBusy() const;
    void startArtworkDownload(bool userRequested = false);
    void toggleReduceMotion();

    std::string selfPath_;
    Config config_;
    PatchStatus status_;
    bool allInstalled_ = false;
    EpicAuth epicAuth_;

    std::vector<BackendInfo> backends_;
    std::vector<SlotHealth> slotHealth_;
    std::vector<bool> slotChecking_;
    bool mcpBusy_ = false;
    bool mcpAutoTried_ = false;
    bool mcpOnline_ = false;
    int mcpLatencyMs_ = 0;
    int mcpToolsCount_ = -1;
    std::string mcpVersion_;
    std::string mcpToolsSummary_;
    std::string mcpError_;
    std::vector<GameServerInfo> gameServers_;
    bool gameServersBusy_ = false;
    bool gameServersFetched_ = false;
    bool gameServersFromCache_ = false;
    std::string gameServersCacheText_;
    std::string gameServersError_;
    std::string gameServersSig_;
    std::vector<ShopItem> shopItems_;
    bool shopBusy_ = false;
    bool shopLoaded_ = false;
    bool shopPurchaseBusy_ = false;
    std::string shopError_;
    std::string shopNotice_;
    bool shopFromCache_ = false; // data comes from the SD cache, not from a live refresh
    bool shopOfflineCache_ = false;
    std::string shopCacheText_;
    int shopBalance_ = -1;
    bool shopLockerKnown_ = false;
    std::vector<std::string> shopLocker_;
    std::string shopSig_;
    std::string slotsSig_;
    bool slotBatchBusy_ = false;
    bool scanBusy_ = false;
    bool scanDone_ = false;
    int scanPercent_ = 0;
    bool testBusy_ = false;
    ConnectionReport lastReport_;
    bool hasReport_ = false;

    int logSourceFilter_ = -1; // -1 = all, 0..2 = LogSource
    std::string logTextFilter_;

    OtaCheck ota_;
    bool otaChecked_ = false;
    bool otaBusy_ = false;
    bool otaInstalling_ = false;
    int otaPercent_ = 0;
    bool otaInstalled_ = false;
    std::string otaInstalledVersion_;
    bool installBusy_ = false;
    // One-button Play sequence (v1.0.0)
    bool launchRunning_ = false;
    std::string launchStepName_;
    float launchProgress_ = 0.0f;
    std::string launchErrorStep_;
    std::string launchErrorHint_;
    std::shared_ptr<std::atomic<bool>> launchCancel_;
    vk::Panel* launchProgCard_ = nullptr;
    cadran::kit::Bar* launchBar_ = nullptr;
    aurore::Label* launchStepLabel_ = nullptr;
    vk::AuroraButton* launchCancelBtn_ = nullptr;
    vk::Panel* launchErrorCard_ = nullptr;
    aurore::Label* launchErrorLabel_ = nullptr;
    // Quick resume: last used profile card on Home (v1.0.0)
    vk::Panel* recentProfileCard_ = nullptr;
    vk::RoundedImage* recentProfileAvatar_ = nullptr;
    aurore::Label* recentProfileName_ = nullptr;
    aurore::Label* recentProfileMeta_ = nullptr;
    vk::AuroraButton* recentProfileBtn_ = nullptr;
    std::string recentProfileId_;
    std::string recentShownAvatar_;
    // Profile password session (RAM only, never written to the SD card)
    std::string profileSessionId_;
    std::string profileSessionPassword_;
    bool bootChecked_ = false;
    int page_ = PAGE_PLAY;

    // Quick search & navigation state
    int searchReturnPage_ = PAGE_PLAY;
    std::string searchQuery_;
    aurore::View* searchField_ = nullptr;
    aurore::Label* searchQueryLabel_ = nullptr;
    aurore::Label* searchCountLabel_ = nullptr;
    aurore::Box* searchResultsBox_ = nullptr;
    aurore::View* firstSearchRow_ = nullptr;

    // Rebuild / reload guards: navigation only refreshes what changed.
    bool serversDirty_ = true;
    bool backendResultsDirty_ = true;
    std::string recentLogsSig_ = "\x01";
    std::string logsSig_ = "\x01";
    std::string shownSidebarAvatar_;
    std::string shownPlayAvatar_;
    std::string shownProfileAvatar_;

    // Epic account (official servers)
    bool epicBusy_ = false;
    std::string epicDeviceCode_;
    std::string epicUrlText_;
    std::string epicUserCode_;
    std::string epicError_;

    vk::Shell* root_ = nullptr;
    aurore::Box* mainLayout_ = nullptr;
    aurore::Box* onboardingBox_ = nullptr;
    aurore::Box* pageBox_[kPageCount] = {};
    std::string pageTitles_[kPageCount];
    vk::NavItem* nav_[kNavCount] = {};
    aurore::Label* titleLabel_ = nullptr;
    aurore::Box* titleAccent_ = nullptr;

    // Onboarding
    aurore::Label* onbUserVal_ = nullptr;
    aurore::Label* onbPassVal_ = nullptr;
    aurore::Label* onbChoiceDesc_ = nullptr;
    vk::AuroraButton* onbLocalBtn_ = nullptr;
    vk::AuroraButton* onbEpicBtn_ = nullptr;
    vk::AuroraButton* onbSubmitBtn_ = nullptr;
    bool onbEpicChoice_ = false;

    // Sidebar
    aurore::Label* userName_ = nullptr;
    aurore::Label* userMail_ = nullptr;
    aurore::Label* hintActionLabel_ = nullptr;
    vk::RoundedImage* avatarImg_ = nullptr;
    vk::StatusPill* netPill_ = nullptr;

    // Home / Play page (Core-style hero + status strip + recent activity)
    aurore::Label* heroKicker_ = nullptr;
    aurore::Label* heroSub_ = nullptr;
    vk::AuroraButton* modeEpicBtn_ = nullptr;
    vk::AuroraButton* modeLocalBtn_ = nullptr;
    vk::StatusPill* playStatusPill_ = nullptr;
    aurore::Label* playStatusSub_ = nullptr;
    vk::AuroraButton* playBackendBtn_ = nullptr;
    vk::AuroraButton* playScanMini_ = nullptr;
    vk::Panel* playProfileChip_ = nullptr;
    vk::RoundedImage* playAvatarImg_ = nullptr;
    aurore::Label* playUserVal_ = nullptr;
    aurore::Label* playPassVal_ = nullptr;
    vk::AuroraButton* playInstallBtn_ = nullptr;
    vk::AuroraButton* launchBtn_ = nullptr;
    vk::Panel* heroPanel_ = nullptr;
    aurore::Label* heroSeasonKicker_ = nullptr;
    aurore::Label* heroSeasonTitle_ = nullptr;
    vk::Panel* playStrip_ = nullptr;
    vk::BusySpinner* spinner_ = nullptr;
    vk::StatusPill* topPill_ = nullptr;
    float pageAnim_ = 1.0f;
    bool artworkBusy_ = false;
    bool artworkPending_ = false; // resume the pass when Wi-Fi comes back
    int artworkDone_ = 0;
    int artworkTotal_ = 0;
    int artworkPercent_ = 0;
    std::chrono::steady_clock::time_point artworkRetryAt_{};
    aurore::VoidEvent::Subscription tickSub_{};
    bool tickSubscribed_ = false;
    std::chrono::steady_clock::time_point netBusySince_{};
    int lastSmallKeyartCount_ = 0;
    bool loggedPlayHero_ = false;
    aurore::Label* stripServersVal_ = nullptr;
    aurore::Label* stripServersSub_ = nullptr;
    aurore::Label* stripBackendVal_ = nullptr;
    aurore::Label* stripBackendSub_ = nullptr;
    aurore::Label* stripPatchesVal_ = nullptr;
    aurore::Label* stripPatchesSub_ = nullptr;
    aurore::Label* stripXmppVal_ = nullptr;
    aurore::Label* stripXmppSub_ = nullptr;
    aurore::Box* recentLogsBox_ = nullptr;

    // Play > Options
    aurore::Label* optionsArgsVal_ = nullptr;
    aurore::Label* optionsVersionVal_ = nullptr;

    // Servers page (CoreV2-style browser)
    aurore::Box* serversList_ = nullptr;
    aurore::Box* serversEmpty_ = nullptr;
    aurore::Label* serversMeta_ = nullptr;
    vk::AuroraButton* serversScanBtn_ = nullptr;
    aurore::Box* gameServersList_ = nullptr;
    aurore::Label* gameServersMeta_ = nullptr;
    vk::AuroraButton* gameServersRefreshBtn_ = nullptr;

    // Shop page (local account only)
    vk::Panel* shopBanner_ = nullptr;
    aurore::Label* shopBannerLabel_ = nullptr;
    aurore::Label* shopBalanceLabel_ = nullptr;
    aurore::Label* shopStatusLabel_ = nullptr;
    aurore::Label* shopLockerLabel_ = nullptr;
    aurore::Box* shopItemsBox_ = nullptr;
    vk::AuroraButton* shopRefreshBtn_ = nullptr;

    // Backend page
    aurore::Label* backendCurrentTitle_ = nullptr;
    aurore::Label* backendCurrentSub_ = nullptr;
    vk::StatusPill* backendPillHttp_ = nullptr;
    vk::StatusPill* backendPillTls_ = nullptr;
    vk::StatusPill* backendPillMcp_ = nullptr;
    vk::StatusPill* backendPillXmpp_ = nullptr;
    aurore::Box* backendProgressCard_ = nullptr;
    cadran::kit::Bar* backendBar_ = nullptr;
    aurore::Label* backendProgressLabel_ = nullptr;
    aurore::Box* backendResultsList_ = nullptr;
    vk::AuroraButton* backendScanBtn_ = nullptr;
    vk::AuroraButton* backendTestBtn_ = nullptr;
    aurore::Label* backendMcpLabel_ = nullptr;
    aurore::Box* slotsList_ = nullptr;
    vk::AuroraButton* addSlotBtn_ = nullptr;
    vk::Panel* backendDetectCard_ = nullptr;
    aurore::Label* backendDetectTitle_ = nullptr;
    aurore::Label* backendDetectDetail_ = nullptr;

    // Logs page
    vk::AuroraButton* logTabBtn_[4] = {};
    aurore::Label* logFilterVal_ = nullptr;
    aurore::Box* logLinesBox_ = nullptr;

    // Profile page
    vk::RoundedImage* profileAvatarImg_ = nullptr;
    aurore::Label* profileName_ = nullptr;
    aurore::Label* profileMail_ = nullptr;
    aurore::Label* profilePassState_ = nullptr;
    aurore::Label* profileLobbyVal_ = nullptr;

    // Settings page
    aurore::Label* cfgMode_ = nullptr;
    aurore::Label* cfgVersion_ = nullptr;
    aurore::Label* cfgEpic_ = nullptr;
    aurore::Label* cfgIp_ = nullptr;
    aurore::Label* cfgUser_ = nullptr;
    aurore::Label* cfgPass_ = nullptr;
    aurore::Label* cfgRepo_ = nullptr;
    aurore::Label* cfgMotion_ = nullptr;
    aurore::Label* cfgSound_ = nullptr;
    aurore::Label* cfgApi_ = nullptr;
    aurore::Label* cfgApiAddr_ = nullptr;
    aurore::Label* cfgFastest_ = nullptr;

    // Patches / Internal files page
    vk::StatusPill* patchPill_[5] = {};
    aurore::Label* patchFortniteDetail_ = nullptr;
    aurore::Label* hostsDetail_ = nullptr;
    aurore::Label* cmdDetail_ = nullptr;
    vk::AuroraButton* installBtn_ = nullptr;
    aurore::Label* installInfo_ = nullptr;

    // Epic account page
    vk::StatusPill* epicStatusPill_ = nullptr;
    aurore::Label* epicAccount_ = nullptr;
    aurore::Label* epicUrl_ = nullptr;
    aurore::Label* epicCode_ = nullptr;
    aurore::Label* epicHint_ = nullptr;
    aurore::Box* epicQrHolder_ = nullptr;
    aurore::Label* epicQrLabel_ = nullptr;
    std::string shownEpicQrUrl_;
    vk::AuroraButton* epicLoginBtn_ = nullptr;
    vk::AuroraButton* epicLogoutBtn_ = nullptr;

    // Backend setup page (3 steps, address, live test, one-press slot fill)
    vk::StatusPill* setupStatusPill_ = nullptr;
    aurore::Label* setupStatusLabel_ = nullptr;
    aurore::Label* setupAddressLabel_ = nullptr;
    aurore::Label* setupSwitchIpLabel_ = nullptr;
    vk::AuroraButton* setupTestBtn_ = nullptr;
    vk::AuroraButton* setupUseBtn_ = nullptr;
    bool setupTestBusy_ = false;
    bool setupOk_ = false;
    int setupLatencyMs_ = 0;
    std::string setupName_;
    std::string setupStatusText_;
    std::string setupTestedFor_;

    // What's new page (notes of the installed version)
    int whatsNewReturnPage_ = PAGE_INFO;

    // Key art manager page
    aurore::Label* keyartSummary_ = nullptr;
    aurore::Label* keyartDetail_ = nullptr;
    vk::StatusPill* keyartStatePill_ = nullptr;
    aurore::Box* keyartProgressCard_ = nullptr;
    cadran::kit::Bar* keyartBar_ = nullptr;
    aurore::Label* keyartProgressLabel_ = nullptr;
    vk::AuroraButton* keyartDownloadBtn_ = nullptr;
    vk::AuroraButton* keyartClearBtn_ = nullptr;

    // Diagnostics page
    aurore::Label* diagVersion_ = nullptr;
    aurore::Label* diagFirmware_ = nullptr;
    aurore::Label* diagStorage_ = nullptr;
    aurore::Label* diagNetwork_ = nullptr;
    aurore::Label* diagFrame_ = nullptr;
    aurore::Label* diagNetError_ = nullptr;
    aurore::Label* diagExportNote_ = nullptr;
    vk::AuroraButton* diagExportBtn_ = nullptr;
    aurore::Label* diagStartup_ = nullptr;
    aurore::Label* diagPages_ = nullptr;
    aurore::Label* diagMemory_ = nullptr;
    aurore::Label* diagCache_ = nullptr;

    // Page open timings (last and max, ms) shown on Diagnostics.
    double pageOpenMs_[kPageCount] = {};
    double pageOpenMaxMs_[kPageCount] = {};
    bool pageOpenSeen_[kPageCount] = {};

    // Self check page
    std::vector<selfcheck::CheckResult> selfCheckResults_;
    bool selfCheckBusy_ = false;
    bool selfCheckDone_ = false;
    std::string selfCheckSig_ = "\x01";
    aurore::Label* selfCheckSummary_ = nullptr;
    aurore::Box* selfCheckList_ = nullptr;
    vk::AuroraButton* selfCheckRunBtn_ = nullptr;

    // Repair page
    aurore::Label* repairStatus_ = nullptr;
    vk::AuroraButton* repairAllBtn_ = nullptr;
    std::string repairNote_ = "Nothing repaired since launch.";

    // First-run backend wizard (3 steps, shown only when no slot is saved)
    aurore::Box* wizardBox_ = nullptr;
    aurore::Box* wizardStepBox_[3] = {};
    bool wizardVisible_ = false;
    int wizardStep_ = 0;
    std::string wizardHost_;
    int wizardPort_ = 3551;
    bool wizardTestBusy_ = false;
    bool wizardTested_ = false;
    bool wizardTestOk_ = false;
    int wizardLatencyMs_ = 0;
    std::string wizardTestMsg_;
    std::string wizardFoundSig_ = "\x01";
    std::string wizardStatusText_; // backend version or error from the last test
    aurore::Label* wizardStepLabel_ = nullptr;
    aurore::Label* wizardFoundHint_ = nullptr;
    aurore::Box* wizardFoundBox_ = nullptr;
    aurore::Label* wizardAddressLabel_ = nullptr;
    vk::StatusPill* wizardTestPill_ = nullptr;
    aurore::Label* wizardTestLabel_ = nullptr;
    aurore::Label* wizardSummary_ = nullptr;
    vk::AuroraButton* wizardNextBtn_ = nullptr;
    vk::AuroraButton* wizardTestBtn_ = nullptr;

    // Player profiles (v0.9.0)
    ProfilesStore profiles_;
    bool profilesLoaded_ = false;
    vk::RoundedImage* profilesActiveAvatar_ = nullptr;
    aurore::Label* profilesActiveName_ = nullptr;
    aurore::Label* profilesActiveMeta_ = nullptr;
    aurore::Label* profilesCount_ = nullptr;
    aurore::Box* profilesList_ = nullptr;
    vk::AuroraButton* profilesNewBtn_ = nullptr;
    std::string profilesShownAvatar_;
    std::string profilesSig_ = "\x01";

    // Local game server control (v0.9.0)
    GameServerStatus gameServerStatus_;
    bool gameServerStatusBusy_ = false;
    bool gameServerActionBusy_ = false;
    bool gameServerStatusFetched_ = false;
    std::string gameServerOp_;
    std::string gameServerLastError_;
    std::string gameServerUpdatedText_;
    std::string gameServerSig_ = "\x01";
    std::chrono::steady_clock::time_point gameServerNextPoll_{};
    vk::StatusPill* gsPill_ = nullptr;
    aurore::Label* gsEndpoint_ = nullptr;
    aurore::Label* gsMessage_ = nullptr;
    aurore::Label* gsPlayers_ = nullptr;
    aurore::Label* gsPortVal_ = nullptr;
    aurore::Label* gsUpdated_ = nullptr;
    vk::AuroraButton* gsStartBtn_ = nullptr;
    vk::AuroraButton* gsStopBtn_ = nullptr;
    vk::AuroraButton* gsRestartBtn_ = nullptr;
    vk::AuroraButton* gsAutoBtn_ = nullptr;

    // Bot difficulty presets (v0.9.0)
    BotsPresets bots_;
    bool botsBusy_ = false;
    bool botsApplyingBusy_ = false;
    bool botsFetched_ = false;
    bool botsFromCache_ = false;
    std::string botsCacheText_;
    std::string botsError_;
    std::string botsNotice_;
    std::string botsSig_ = "\x01";
    vk::Panel* botsBanner_ = nullptr;
    aurore::Label* botsBannerLabel_ = nullptr;
    aurore::Label* botsSummary_ = nullptr;
    aurore::Label* botsStatus_ = nullptr;
    aurore::Box* botsList_ = nullptr;
    vk::AuroraButton* botsRefreshBtn_ = nullptr;

    // Players online page (v1.1.0)
    PlayersList players_;
    bool playersBusy_ = false;
    bool playersFetched_ = false;
    std::string playersError_;
    std::string playersSummary_;
    std::string playersSig_ = "\x01";
    aurore::Label* playersSummaryLabel_ = nullptr;
    aurore::Label* playersStatus_ = nullptr;
    aurore::Box* playersList_ = nullptr;
    vk::AuroraButton* playersRefreshBtn_ = nullptr;

    // Screenshot gallery page (v1.1.0)
    std::vector<gallery::Capture> galleryCaptures_;
    bool galleryBusy_ = false;
    bool galleryCapturing_ = false;
    std::string galleryError_;
    std::string galleryNotice_;
    std::string galleryPreviewName_;
    std::string gallerySig_ = "\x01";
    std::string galleryShownPreview_;
    aurore::Label* gallerySummary_ = nullptr;
    aurore::Label* galleryStatus_ = nullptr;
    vk::Panel* galleryPreviewCard_ = nullptr;
    vk::RoundedImage* galleryPreviewImg_ = nullptr;
    aurore::Label* galleryPreviewInfo_ = nullptr;
    vk::AuroraButton* galleryPreviewClose_ = nullptr;
    aurore::Box* galleryList_ = nullptr;
    vk::AuroraButton* galleryCaptureBtn_ = nullptr;
    vk::AuroraButton* galleryRefreshBtn_ = nullptr;

    // Local API state helpers (v1.1.0)
    std::string localApiSig_;
    std::atomic<bool> launchRunningFlag_{ false };
    std::atomic<bool> profileLockedFlag_{ false };

    // Theme and text size (v1.2.0)
    aurore::Label* cfgTheme_ = nullptr;
    aurore::Label* cfgText_ = nullptr;

    // First-run welcome page (v1.2.0)
    aurore::Box* welcomeBox_ = nullptr;
    bool welcomeVisible_ = false;
    vk::AuroraButton* welcomeContinueBtn_ = nullptr;

    // Backup and restore page (v1.2.0)
    std::vector<backup::BackupInfo> backups_;
    bool backupBusy_ = false;
    std::string backupNotice_;
    std::string backupSig_ = "\x01";
    aurore::Label* backupStatus_ = nullptr;
    aurore::Label* backupCount_ = nullptr;
    aurore::Box* backupList_ = nullptr;
    vk::AuroraButton* backupExportBtn_ = nullptr;
    vk::AuroraButton* backupRefreshBtn_ = nullptr;
    bool diagExportBusy_ = false;

    // Key art cache stats, read on a worker when the Key art page opens (v1.2.0)
    ArtworkStats keyartStats_{};
    bool keyartStatsValid_ = false;
    bool keyartStatsBusy_ = false;

    // Version picker page
    aurore::Box* versionsList_ = nullptr;
    bool versionsBuilt_ = false;
    aurore::Label* versionsCurrent_ = nullptr;
    std::vector<std::pair<std::string, vk::AuroraButton*>> versionButtons_;

    // OTA page
    aurore::Label* otaCurrent_ = nullptr;
    vk::StatusPill* otaStatusPill_ = nullptr;
    aurore::Label* otaLatest_ = nullptr;
    aurore::Label* otaRepoLine_ = nullptr;
    aurore::Box* otaNotesCard_ = nullptr;
    aurore::Label* otaNotesTitle_ = nullptr;
    aurore::Label* otaNotesLabel_ = nullptr;
    aurore::Box* otaProgressCard_ = nullptr;
    cadran::kit::Bar* otaBar_ = nullptr;
    aurore::Label* otaProgressLabel_ = nullptr;
    vk::AuroraButton* otaCheckBtn_ = nullptr;
    vk::AuroraButton* otaInstallBtn_ = nullptr;
    vk::AuroraButton* otaRestartBtn_ = nullptr;
};

} // namespace alkuone
