#pragma once

// Alkuone's main screen: unified frosted-glass UI (Aurore / Cadran) with
// Core-style Home (Play, backend selector, 4-column status strip, Recent
// Activity), Serveurs, Backend scanner, Logs console, Info (by static270),
// Paramètres, Play > Options, Fichiers internes / Patchs, OTA, and Profil.

#include "backend.hpp"
#include "config.hpp"
#include "logger.hpp"
#include "ota.hpp"
#include "patches.hpp"
#include "views.hpp"

#include <aurore.hpp>
#include <string>
#include <vector>

namespace alkuone {

class AlkuoneActivity : public aurore::Activity {
  public:
    explicit AlkuoneActivity(std::string selfPath);
    aurore::View* createContentView() override { return root_; }
    void willAppear(bool resetState = false) override;

  private:
    static constexpr int kNavCount  = 6;
    static constexpr int kPageCount = 10;
    enum Page {
        PAGE_PLAY = 0,
        PAGE_SERVERS,
        PAGE_BACKEND,
        PAGE_LOGS,
        PAGE_INFO,
        PAGE_SETTINGS,
        PAGE_PLAY_OPTIONS,
        PAGE_PATCHES,
        PAGE_OTA,
        PAGE_PROFILE,
    };

    aurore::Box* buildMainLayout();
    aurore::Box* buildOnboarding();
    aurore::Box* buildSidebar();
    aurore::Box* buildContent();

    aurore::Box* buildPlayPage();
    aurore::Box* buildServersPage();
    aurore::Box* buildBackendPage();
    aurore::Box* buildLogsPage();
    aurore::Box* buildInfoPage();
    aurore::Box* buildSettingsPage();
    aurore::Box* buildPlayOptionsPage();
    aurore::Box* buildPatchesPage();
    aurore::Box* buildOtaPage();
    aurore::Box* buildProfilePage();

    aurore::Box* makeServerCard(const BackendInfo& info, bool forBackendPage);
    void selectAvatar(const std::string& filename);
    void selectLobby(const std::string& filename);
    void cycleBackend();

    void showPage(int page);
    void finishOnboarding();
    void refreshAll();
    void refreshOnboarding();
    void refreshProfile();
    void refreshNetwork();
    void refreshPlayPage();
    void refreshServersPage();
    void refreshBackendPage();
    void refreshLogsPage();
    void refreshSettingsPage();
    void refreshPlayOptionsPage();
    void refreshPatchesPage();
    void refreshOtaPage();
    void refreshProfilePage();

    void search();
    void editServerIp();
    void editUsername(bool onboarding = false);
    void editPassword(bool onboarding = false);
    void editCustomArgs();
    void editOtaRepo();
    void editLogFilter();
    void toggleAutoUpdate();
    void cycleLanguage();
    void syncInstalled();
    void saveConfig();

    void startScanBackends();
    void selectBackend(const BackendInfo& info);
    void testBackendConnection(const std::string& ip, int httpPort, int wsPort);
    void startInstall(bool verifyAfter = false);
    void startRestore();
    void startLaunch();
    void startOtaCheck(bool manual);
    void startOtaInstall();
    void restartApp();

    std::string selfPath_;
    Config config_;
    PatchStatus status_;
    bool allInstalled_ = false;

    std::vector<BackendInfo> backends_;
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
    bool otaAuto_ = false; // automatic startup update in progress
    std::string otaInstalledVersion_;
    bool installBusy_ = false;
    bool bootChecked_ = false;
    int page_ = PAGE_PLAY;

    vk::Shell* root_ = nullptr;
    aurore::Box* mainLayout_ = nullptr;
    aurore::Box* onboardingBox_ = nullptr;
    aurore::Box* pageBox_[kPageCount] = {};
    std::string pageTitles_[kPageCount];
    vk::NavItem* nav_[kNavCount] = {};
    aurore::Label* titleLabel_ = nullptr;

    // Onboarding
    aurore::Label* onbUserVal_ = nullptr;
    aurore::Label* onbPassVal_ = nullptr;

    // Sidebar
    aurore::Label* userName_ = nullptr;
    aurore::Label* userMail_ = nullptr;
    aurore::Image* avatarImg_ = nullptr;
    vk::StatusPill* netPill_ = nullptr;

    // Home / Play page (Core-style hero + status strip + recent activity)
    vk::StatusPill* playStatusPill_ = nullptr;
    aurore::Label* playStatusSub_ = nullptr;
    vk::AuroraButton* playBackendBtn_ = nullptr;
    aurore::Image* playAvatarImg_ = nullptr;
    aurore::Label* playUserVal_ = nullptr;
    aurore::Label* playPassVal_ = nullptr;
    vk::AuroraButton* playInstallBtn_ = nullptr;
    vk::AuroraButton* launchBtn_ = nullptr;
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

    // Servers page (CoreV2-style browser)
    aurore::Box* serversList_ = nullptr;
    aurore::Box* serversEmpty_ = nullptr;
    aurore::Label* serversMeta_ = nullptr;
    vk::AuroraButton* serversScanBtn_ = nullptr;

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

    // Logs page
    vk::AuroraButton* logTabBtn_[4] = {};
    aurore::Label* logFilterVal_ = nullptr;
    aurore::Box* logLinesBox_ = nullptr;

    // Profile page
    aurore::Image* profileAvatarImg_ = nullptr;
    aurore::Label* profileName_ = nullptr;
    aurore::Label* profileMail_ = nullptr;
    aurore::Label* profileLobbyVal_ = nullptr;

    // Settings page
    aurore::Label* cfgLang_ = nullptr;
    aurore::Label* cfgIp_ = nullptr;
    aurore::Label* cfgUser_ = nullptr;
    aurore::Label* cfgPass_ = nullptr;
    aurore::Label* cfgRepo_ = nullptr;

    // Patches / Internal files page
    vk::StatusPill* patchPill_[5] = {};
    aurore::Label* hostsDetail_ = nullptr;
    aurore::Label* cmdDetail_ = nullptr;
    vk::AuroraButton* installBtn_ = nullptr;
    aurore::Label* installInfo_ = nullptr;

    // OTA page
    aurore::Label* otaCurrent_ = nullptr;
    vk::StatusPill* otaStatusPill_ = nullptr;
    aurore::Label* otaLatest_ = nullptr;
    aurore::Label* otaRepoLine_ = nullptr;
    aurore::Box* otaProgressCard_ = nullptr;
    cadran::kit::Bar* otaBar_ = nullptr;
    aurore::Label* otaProgressLabel_ = nullptr;
    vk::AuroraButton* otaCheckBtn_ = nullptr;
    vk::AuroraButton* otaInstallBtn_ = nullptr;
    vk::AuroraButton* otaRestartBtn_ = nullptr;
};

} // namespace alkuone
