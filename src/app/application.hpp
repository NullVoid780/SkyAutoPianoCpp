#pragma once

#include <memory>
#include <string>

#include <QObject>
#include <QPointer>

#include "model/config.hpp"
#include "services/library/library_service.hpp"
#include "services/notifications/toast_service.hpp"

class QEvent;

namespace sky {

class ChangelogPanel;
class ConfirmDialog;
class InstrumentWatcher;
class IssueRecorder;
class LegacyMigrationCoordinator;
class SkyWindowWatcher;
class IssueReportWindow;
class RecordingBar;
class ConfigService;
class EditorWindow;
class FavoritesService;
class LibraryService;
class MainWindow;
class MiniPlayerWindow;
class PlaybackService;
class PlayerController;
class PlaylistService;
class QuickStart;
class RecentService;
class SettingsWindow;
class ShortcutService;
class StoreService;
class ThemeController;
class ThemeLibraryService;
class ToastService;
class TrayNotification;
class UpdateController;
class UiStateService;
class UpdateService;

class Application final : public QObject {
    Q_OBJECT

public:
    Application();
    ~Application() override;

    void start(bool afterCrash = false);
    void activate();
    bool relaunchRequested() const { return m_relaunch; }
    bool launchPendingInstaller();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void wire();
    void toggleTheme();
    void applyTheme(AppTheme theme);
    void openSettings();
    void openEditor(int libraryIndex);
    void updateCrashState();
    void updateSkyStatus();
    void updateShortcutGate();
    void applyRetention();
    void showPendingChangelog();
    void presentReleaseNotes(const std::string &version, const std::string &knownNotes);
    void requestRelaunch();
    void pickLegacyFolder(bool forQuickStart);
    void onLegacyRemovalClicked();
    void showQuickStart();
    void startIssueRecording();
    void finishIssueRecording();
    void saveCrashReport(const QString &id);
    void refreshCrashList();
    OrderedJson diagnostics() const;
    void applyStartupLayout();
    void updateMiniPlayerPresence(const QEvent *event = nullptr);
    void tell(const Toast &toast);

    std::unique_ptr<ConfigService> m_config;
    std::unique_ptr<UiStateService> m_uiState;
    std::unique_ptr<FavoritesService> m_favorites;
    std::unique_ptr<RecentService> m_recent;
    std::unique_ptr<PlaylistService> m_playlists;
    std::unique_ptr<LibraryService> m_library;
    std::unique_ptr<ToastService> m_toasts;
    std::unique_ptr<PlaybackService> m_playback;
    std::unique_ptr<ShortcutService> m_shortcuts;
    std::unique_ptr<StoreService> m_store;
    std::unique_ptr<UpdateService> m_updates;
    std::unique_ptr<ThemeLibraryService> m_themeLibrary;
    std::unique_ptr<ThemeController> m_themes;
    std::unique_ptr<PlayerController> m_player;
    std::unique_ptr<LegacyMigrationCoordinator> m_legacy;
    std::unique_ptr<MainWindow> m_mainWindow;
    std::unique_ptr<MiniPlayerWindow> m_miniPlayer;
    QPointer<SettingsWindow> m_settings;
    QPointer<EditorWindow> m_editor;
    TrayNotification *m_tray = nullptr;
    UpdateController *m_updateController = nullptr;
    ChangelogPanel *m_changelog = nullptr;
    bool m_relaunch = false;
    QPointer<QuickStart> m_quickStart;
    IssueRecorder *m_recorder = nullptr;
    SkyWindowWatcher *m_skyWatcher = nullptr;
    InstrumentWatcher *m_instrument = nullptr;
    bool m_skyHeld = false;
    bool m_shortcutsGated = false;
    int m_keptLogFiles = 0;
    int m_keptCrashReports = 0;
    QPointer<RecordingBar> m_recordingBar;
    QPointer<IssueReportWindow> m_reportWindow;
    QPointer<ConfirmDialog> m_removalDialog;
};

}  // namespace sky
