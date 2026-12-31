#pragma once

#include <functional>
#include <string>
#include <vector>

#include <QList>
#include <QUrl>
#include <QWidget>

#include "model/toast.hpp"
#include "services/settings/shortcut_service.hpp"
#include "ui/main_window/library_model.hpp"
#include "ui/theme_catalog.hpp"

class QLabel;
class QPushButton;
class QStackedWidget;

namespace sky {

class BulkToolbar;
class ConfigService;
class ConfirmPopup;
class DropOverlay;
class ElevationLayer;
class ExpandReveal;
class ExpandableSearch;
class FavoritesService;
class IconButton;
class LibraryService;
class LibraryView;
class NavDrawer;
class PlayerController;
class PlayerFooter;
class PlaylistDetailBar;
class PlaylistPicker;
class PlaylistService;
class PlaylistsView;
class RecentService;
class SeasonalOptInDialog;
class SeasonalOverlay;
class SheetActionsMenu;
class SkyStatusChip;
class StateCard;
class StoreService;
class StoreView;
class ToastHost;

struct MainWindowServices {
    LibraryService &library;
    FavoritesService &favorites;
    RecentService &recent;
    PlaylistService &playlists;
    StoreService &store;
    ConfigService &config;
    PlayerController &player;
};

class MainWindow final : public QWidget {
    Q_OBJECT

public:
    explicit MainWindow(MainWindowServices services, QWidget *parent = nullptr);

    void showToast(const Toast &toast);
    void confirm(const QString &message, std::function<void()> onConfirm);
    void handleShortcut(ShortcutAction action);
    void applyConfig();
    void bringToFront();
    void setSkyStatus(const QString &text, int tone, const QString &tip);
    void showSeasonalBanner(const QString &themeId, const QString &themeName);
    void hideSeasonalBanner();
    void showSeasonalOptIn();
    void showSeasonalPicker(const std::vector<ThemeDefinition> &themes);
    void setSeasonalEffectsEnabled(bool enabled);
    void celebrateSeasonal();

signals:
    void settingsRequested();
    void themeToggleRequested();
    void editorRequested(int libraryIndex);
    void shortcutsSuspended(bool suspended);
    void seasonalBannerAccepted(const QString &themeId);
    void seasonalBannerDismissed(const QString &themeId);
    void seasonalOptInDecided(bool enable);
    void seasonalPickerDecided(const QString &themeId, const std::vector<QString> &shownIds);

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class MenuContext { Sheet, Playlist };

    void buildLayout();
    void wireFooter();
    void wireNavigation();
    void setActiveTab(LibraryTab tab);
    void render();
    void refreshEmptyState();
    void refreshTarget();
    void refreshBulkToolbar();
    void setBulkMode(bool enabled);
    void openPlaylist(const std::string &playlistId);
    std::vector<int> playlistSheetIndices(const std::string &playlistId) const;
    bool showingLocalList() const;
    void onCardActivated(int libraryIndex);
    void openSheetMenu(int libraryIndex, const QRect &anchor);
    void openPlaylistMenu(const std::string &playlistId, const QRect &anchor);
    void handleMenuAction(int action);
    void addSelectionToPlaylist();
    void deleteSelection();
    void importSheets();
    bool handleDragEvent(QEvent *event);
    void importDroppedUrls(const QList<QUrl> &urls);
    void positionOverlays();
    void alignSearchWithNavToggle();
    bool textInputHasFocus() const;

    MainWindowServices m_services;

    ElevationLayer *m_elevation = nullptr;
    QWidget *m_content = nullptr;
    QWidget *m_headerBar = nullptr;
    QLabel *m_heading = nullptr;
    SkyStatusChip *m_sky = nullptr;
    ExpandableSearch *m_search = nullptr;
    QWidget *m_seasonalBanner = nullptr;
    QLabel *m_seasonalBannerText = nullptr;
    QPushButton *m_seasonalBannerTry = nullptr;
    ExpandReveal *m_seasonalBannerReveal = nullptr;
    QString m_seasonalBannerId;
    QStackedWidget *m_pages = nullptr;
    QWidget *m_localPage = nullptr;
    PlaylistDetailBar *m_detailBar = nullptr;
    ExpandReveal *m_detailReveal = nullptr;
    QPushButton *m_bulkToggle = nullptr;
    BulkToolbar *m_bulkToolbar = nullptr;
    ExpandReveal *m_bulkReveal = nullptr;
    LibraryModel *m_model = nullptr;
    StateCard *m_empty = nullptr;
    LibraryView *m_list = nullptr;
    PlaylistsView *m_playlistsView = nullptr;
    StoreView *m_storeView = nullptr;
    PlayerFooter *m_footer = nullptr;
    IconButton *m_navToggle = nullptr;
    NavDrawer *m_drawer = nullptr;
    IconButton *m_addButton = nullptr;
    IconButton *m_scrollTop = nullptr;
    SheetActionsMenu *m_menu = nullptr;
    PlaylistPicker *m_picker = nullptr;
    ConfirmPopup *m_confirm = nullptr;
    SeasonalOptInDialog *m_seasonalOptIn = nullptr;
    ToastHost *m_toasts = nullptr;
    DropOverlay *m_dropOverlay = nullptr;
    SeasonalOverlay *m_seasonal = nullptr;

    LibraryTab m_tab = LibraryTab::AllSongs;
    std::string m_activePlaylistId;
    QString m_localQuery;
    std::string m_bulkPlaylistId;
    MenuContext m_menuContext = MenuContext::Sheet;
    int m_menuLibraryIndex = -1;
    std::string m_menuPlaylistId;
    bool m_dropSession = false;
    bool m_dropAcceptable = false;
};

}  // namespace sky
