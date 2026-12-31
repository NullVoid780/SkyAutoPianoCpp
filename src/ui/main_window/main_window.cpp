#include "ui/main_window/main_window.hpp"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <set>

#include "core/string_utils.hpp"
#include "core/translator.hpp"
#include "core/version.hpp"
#include "platform/file_dialog.hpp"
#include "platform/window_attributes.hpp"
#include "services/library/favorites_service.hpp"
#include "services/library/library_service.hpp"
#include "services/library/playlist_service.hpp"
#include "services/library/recent_service.hpp"
#include "services/settings/config_service.hpp"
#include "ui/animation/expand_reveal.hpp"
#include "ui/controllers/player_controller.hpp"
#include "ui/core/easing.hpp"
#include "ui/core/elevation_layer.hpp"
#include "ui/main_window/add_sheet_button.hpp"
#include "ui/main_window/bulk_toolbar.hpp"
#include "ui/main_window/drop_overlay.hpp"
#include "ui/main_window/expandable_search.hpp"
#include "ui/main_window/library_view.hpp"
#include "ui/main_window/nav_drawer.hpp"
#include "ui/main_window/nav_toggle.hpp"
#include "ui/main_window/player_footer.hpp"
#include "ui/main_window/playlist_detail_bar.hpp"
#include "ui/main_window/playlist_picker.hpp"
#include "ui/main_window/playlists_view.hpp"
#include "ui/main_window/scroll_top_button.hpp"
#include "ui/main_window/sheet_actions_menu.hpp"
#include "ui/main_window/sheet_drop.hpp"
#include "ui/main_window/sky_status_chip.hpp"
#include "ui/main_window/store_view.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/confirm_popup.hpp"
#include "ui/widgets/icon_button.hpp"
#include "ui/main_window/seasonal_opt_in_dialog.hpp"
#include "ui/widgets/seasonal_overlay.hpp"
#include "ui/widgets/state_card.hpp"
#include "ui/widgets/toast_host.hpp"

namespace sky {

namespace {

constexpr int kHeaderGap = 8;
constexpr int kSidePadding = 20;
constexpr int kHeaderBarHeight = 42;
constexpr int kHeaderSpacing = 10;
constexpr int kNavClearanceGap = 12;
constexpr int kSearchExpandedMaxWidth = 320;
constexpr int kBulkToolbarGap = 8;
constexpr int kNavToggleInset = 14;
constexpr int kAddRight = 20;
constexpr int kAddBottom = 5;
constexpr int kScrollTopRight = 20;
constexpr int kScrollTopBottom = 170;

constexpr const char *kLocalPlaceholder = trNoop("Search the music sheet or author name...");
constexpr const char *kStorePlaceholder = trNoop("Search title, artist, or transcriber...");

bool acceptAsCopy(QDropEvent *event) {
    if (!(event->possibleActions() & Qt::CopyAction)) {
        event->ignore();
        return false;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    return true;
}

QPushButton *makeBulkToggle(QWidget *parent) {
    auto *button = new QPushButton(tr("Multi-select"), parent);
    button->setObjectName(QStringLiteral("NeutralButton"));
    button->setCheckable(true);
    button->setFixedHeight(38);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

class SeasonalBannerCard final : public QWidget {
public:
    explicit SeasonalBannerCard(QWidget *parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("SeasonalBanner"));
        setFixedHeight(40);
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const Theme &t = currentTheme();
        QPainter painter(this);
        preparePainter(painter);
        const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QPainterPath path = roundedPath(frame, 10.0);
        painter.fillPath(path, t.cardFill);
        painter.setPen(QPen(t.neutralBorder, 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
        painter.setPen(Qt::NoPen);
        painter.setBrush(t.hoverColor);
        painter.drawEllipse(QPointF(16.0, height() * 0.5), 4.0, 4.0);
    }
};

}  // namespace

MainWindow::MainWindow(MainWindowServices services, QWidget *parent)
    : QWidget(parent), m_services(services) {
    setObjectName(QStringLiteral("MainWindow"));
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::ClickFocus);
    setWindowTitle(tr("Sky Auto Piano (Version: %1)").arg(QLatin1String(kAppVersion)));
    setWindowIcon(QIcon(QStringLiteral(":/icon/Icon9.ico")));
    resize(750, 600);
    setMinimumSize(700, 200);

    buildLayout();
    wireFooter();
    wireNavigation();
    applyConfig();
    refreshTarget();
    render();

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] {
        applyThemeTitleBar(this);
        refreshBulkToolbar();
        update();
    });
    applyThemeTitleBar(this);

    (void)winId();
    if (QWindow *native = windowHandle()) {
        native->installEventFilter(this);
    }
}

void MainWindow::buildLayout() {
    m_elevation = new ElevationLayer(this);

    m_content = new QWidget(this);
    m_content->setObjectName(QStringLiteral("LibraryArea"));
    auto *column = new QVBoxLayout(m_content);
    column->setContentsMargins(0, kNavToggleInset, 0,
                               PlayerFooter::kHeight - PlayerFooter::kOverhang);
    column->setSpacing(0);

    m_headerBar = new QWidget(m_content);
    m_headerBar->setMinimumHeight(kHeaderBarHeight);
    auto *header = new QHBoxLayout(m_headerBar);
    header->setContentsMargins(kNavToggleInset + 42 + kNavClearanceGap, 0, kSidePadding, 0);
    header->setSpacing(kHeaderSpacing);
    m_heading = new QLabel(m_headerBar);
    m_heading->setObjectName(QStringLiteral("LibraryHeading"));
    m_sky = new SkyStatusChip(m_headerBar);
    m_search = new ExpandableSearch(m_headerBar);
    m_bulkToggle = makeBulkToggle(m_headerBar);
    header->addWidget(m_heading);
    header->addWidget(m_sky);
    header->addStretch(1);
    header->addWidget(m_search);
    header->addWidget(m_bulkToggle);
    column->addWidget(m_headerBar);
    column->addSpacing(kHeaderGap);

    auto *bannerHost = new QWidget(m_content);
    auto *bannerOuter = new QHBoxLayout(bannerHost);
    bannerOuter->setContentsMargins(kSidePadding, 0, kSidePadding, 6);
    bannerOuter->setSpacing(0);
    m_seasonalBanner = new SeasonalBannerCard(bannerHost);
    auto *bannerRow = new QHBoxLayout(m_seasonalBanner);
    bannerRow->setContentsMargins(28, 0, 8, 0);
    bannerRow->setSpacing(8);
    m_seasonalBannerText = new QLabel(m_seasonalBanner);
    m_seasonalBannerTry = new QPushButton(tr("Try it"), m_seasonalBanner);
    m_seasonalBannerTry->setCursor(Qt::PointingHandCursor);
    m_seasonalBannerTry->setFixedHeight(26);
    auto *bannerClose = new IconButton(
        QStringLiteral("x-lg"), 12, QSize(26, 26),
        IconButtonStyle{[] { return currentTheme().fontColor; },
                        [] { return currentTheme().hoverColor; },
                        {},
                        {},
                        6,
                        0,
                        kHoverMs},
        m_seasonalBanner);
    bannerClose->setToolTip(tr("Dismiss"));
    bannerClose->setAccessibleName(tr("Dismiss"));
    bannerRow->addWidget(m_seasonalBannerText, 1);
    bannerRow->addWidget(m_seasonalBannerTry);
    bannerRow->addWidget(bannerClose);
    bannerOuter->addWidget(m_seasonalBanner);
    m_seasonalBannerReveal = new ExpandReveal(bannerHost, kHeaderExpandMs, m_content);
    column->addWidget(m_seasonalBannerReveal);

    auto styleBanner = [this] {
        const Theme &t = currentTheme();
        const QColor accent = t.hoverColor;
        const qreal luma = 0.299 * accent.redF() + 0.587 * accent.greenF() + 0.114 * accent.blueF();
        const QColor onAccent = luma > 0.62 ? QColor("#111827") : QColor("#ffffff");
        m_seasonalBannerText->setStyleSheet(
            QStringLiteral("color: %1; font-size: 13px; background: transparent;")
                .arg(t.fontColor.name()));
        m_seasonalBannerTry->setStyleSheet(
            QStringLiteral("QPushButton { background: %1; color: %2; border: none;"
                           " border-radius: 7px; padding: 0 12px; font-size: 12px;"
                           " font-weight: 600; }"
                           " QPushButton:hover { background: %3; }")
                .arg(accent.name(), onAccent.name(), accent.lighter(112).name()));
    };
    styleBanner();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, styleBanner);
    connect(m_seasonalBannerTry, &QPushButton::clicked, this, [this] {
        const QString id = m_seasonalBannerId;
        hideSeasonalBanner();
        if (!id.isEmpty()) {
            emit seasonalBannerAccepted(id);
        }
    });
    connect(bannerClose, &QAbstractButton::clicked, this, [this] {
        const QString id = m_seasonalBannerId;
        hideSeasonalBanner();
        if (!id.isEmpty()) {
            emit seasonalBannerDismissed(id);
        }
    });

    m_pages = new QStackedWidget(m_content);
    column->addWidget(m_pages, 1);

    m_localPage = new QWidget(m_pages);
    auto *local = new QVBoxLayout(m_localPage);
    local->setContentsMargins(0, 0, 0, 0);
    local->setSpacing(0);

    m_detailBar = new PlaylistDetailBar(m_localPage);
    m_detailReveal = new ExpandReveal(m_detailBar, kHeaderExpandMs, m_localPage);
    local->addWidget(m_detailReveal);

    auto *toolbarHost = new QWidget(m_localPage);
    auto *toolbarRow = new QHBoxLayout(toolbarHost);
    toolbarRow->setContentsMargins(kSidePadding, 0, kSidePadding, kBulkToolbarGap);
    m_bulkToolbar = new BulkToolbar(toolbarHost);
    toolbarRow->addWidget(m_bulkToolbar);
    m_bulkReveal = new ExpandReveal(toolbarHost, kHeaderExpandMs, m_localPage);
    local->addWidget(m_bulkReveal);

    m_model = new LibraryModel(m_services.library, m_services.favorites, m_services.recent, this);
    m_empty = new StateCard(m_localPage);
    m_empty->setContent(tr("No sheets found."),
                        tr("Import a local sheet with the plus button, or switch tabs."));
    m_list = new LibraryView(m_model, m_localPage);
    local->addWidget(m_empty);
    local->addWidget(m_list, 1);
    local->addStretch(0);
    m_pages->addWidget(m_localPage);

    m_playlistsView = new PlaylistsView(m_services.playlists, m_services.library, m_pages);
    m_pages->addWidget(m_playlistsView);
    m_storeView = new StoreView(m_services.store, m_services.library, m_services.player, m_pages);
    m_pages->addWidget(m_storeView);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(m_content);

    m_footer = new PlayerFooter(this);
    m_addButton = createAddSheetButton(this);
    m_scrollTop = createScrollTopButton(this);
    m_navToggle = createNavToggle(this);
    m_drawer = new NavDrawer(this);
    m_drawer->setToggle(m_navToggle);
    m_menu = new SheetActionsMenu(this);
    m_picker = new PlaylistPicker(m_services.playlists, m_services.library, this);
    m_confirm = new ConfirmPopup(this);
    m_toasts = new ToastHost(this);
    m_dropOverlay = new DropOverlay(this);
    m_seasonal = new SeasonalOverlay(this);

    m_elevation->track(m_search, 10, [this] {
        if (!m_search->hasSearchFocus()) {
            return std::vector<ShadowSpec>{};
        }
        return std::vector<ShadowSpec>{ShadowSpec{5, {0, 0}, currentTheme().hoverColor}};
    });
    m_elevation->track(m_footer, 0,
                       [] { return std::vector<ShadowSpec>{currentTheme().shadowFooter}; });
    m_elevation->track(m_scrollTop, 8,
                       [] { return std::vector<ShadowSpec>{currentTheme().shadowControl}; });
    m_elevation->track(m_bulkToolbar, 14,
                       [] { return std::vector<ShadowSpec>{currentTheme().shadowBulk}; });
    m_elevation->track(m_bulkToggle, 10, [this] {
        return m_bulkToggle->isEnabled() ? std::vector<ShadowSpec>{currentTheme().shadowControl}
                                         : std::vector<ShadowSpec>{};
    });

    auto *findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [this] { m_search->expand(true); });

    connect(m_search, &ExpandableSearch::textChanged, this, [this](const QString &text) {
        if (m_tab == LibraryTab::Store) {
            m_storeView->setQuery(text);
        } else {
            m_localQuery = text;
            m_model->setSearchTerm(text);
        }
    });
    connect(m_model, &QAbstractItemModel::modelReset, this, &MainWindow::refreshEmptyState);
    connect(m_model, &LibraryModel::selectionChanged, this, &MainWindow::refreshBulkToolbar);
    connect(m_list, &LibraryView::cardActivated, this, &MainWindow::onCardActivated);
    connect(m_list, &LibraryView::actionMenuRequested, this, &MainWindow::openSheetMenu);
    connect(m_list, &LibraryView::scrolled, this, [this](int offset) {
        m_scrollTop->setVisible(offset >= kScrollTopThreshold && showingLocalList());
        m_menu->hide();
    });
    connect(m_scrollTop, &QAbstractButton::clicked, m_list, &LibraryView::scrollToTopSmoothly);
    connect(m_addButton, &QAbstractButton::clicked, this, &MainWindow::importSheets);
    connect(m_menu, &SheetActionsMenu::triggered, this,
            [this](SheetAction action) { handleMenuAction(static_cast<int>(action)); });
    connect(m_menu, &SheetActionsMenu::closed, this, [this] {
        m_list->setOpenMenuRow(-1);
        m_playlistsView->setOpenMenuRow(-1);
    });

    connect(m_bulkToggle, &QPushButton::clicked, this,
            [this] { setBulkMode(!m_model->bulkMode()); });
    connect(m_bulkToolbar, &BulkToolbar::doneRequested, this, [this] { setBulkMode(false); });
    connect(m_bulkToolbar, &BulkToolbar::playlistChosen, this,
            [this](const std::string &id) { m_bulkPlaylistId = id; });
    connect(m_bulkToolbar, &BulkToolbar::selectAllRequested, this, [this] {
        const std::vector<std::string> visible = m_model->visibleKeys();
        std::set<std::string> selected = m_model->selected();
        const bool all = !visible.empty() &&
                         std::all_of(visible.begin(), visible.end(), [&](const std::string &key) {
                             return selected.contains(key);
                         });
        for (const std::string &key : visible) {
            if (all) {
                selected.erase(key);
            } else {
                selected.insert(key);
            }
        }
        m_model->setSelected(selected);
    });
    connect(m_bulkToolbar, &BulkToolbar::addToPlaylistRequested, this,
            &MainWindow::addSelectionToPlaylist);
    connect(m_bulkToolbar, &BulkToolbar::deleteRequested, this, &MainWindow::deleteSelection);

    connect(m_detailBar, &PlaylistDetailBar::backRequested, this, [this] {
        m_activePlaylistId.clear();
        render();
    });
    connect(m_playlistsView, &PlaylistsView::createRequested, m_picker,
            &PlaylistPicker::openForNew);
    connect(m_playlistsView, &PlaylistsView::playlistOpened, this, &MainWindow::openPlaylist);
    connect(m_playlistsView, &PlaylistsView::actionMenuRequested, this,
            &MainWindow::openPlaylistMenu);
    connect(m_picker, &PlaylistPicker::toastRequested, this, &MainWindow::showToast);
    connect(m_picker, &Overlay::opened, this, [this] { emit shortcutsSuspended(true); });
    connect(m_picker, &Overlay::closed, this, [this] { emit shortcutsSuspended(false); });
    connect(m_storeView, &StoreView::toastRequested, this, &MainWindow::showToast);
    connect(&m_services.playlists, &PlaylistService::changed, this, [this] {
        if (m_tab == LibraryTab::Playlists && !m_activePlaylistId.empty()) {
            render();
        }
        refreshBulkToolbar();
    });
    connect(&m_services.library, &LibraryService::changed, this, [this] {
        if (m_tab == LibraryTab::Playlists && !m_activePlaylistId.empty()) {
            render();
        }
    });

    m_services.player.setVisibleIndicesProvider(
        [this] { return showingLocalList() ? m_model->visibleIndices() : std::vector<int>{}; });
    m_services.player.setVisibleListTitleProvider([this] {
        if (!showingLocalList()) {
            return QString();
        }
        if (m_tab == LibraryTab::Playlists) {
            if (const Playlist *playlist = m_services.playlists.find(m_activePlaylistId)) {
                return toQString(playlist->name);
            }
            return QString();
        }
        return LibraryModel::tabTitle(m_tab);
    });
    connect(&m_services.player, &PlayerController::targetChanged, this, &MainWindow::refreshTarget);
    connect(&m_services.player, &PlayerController::positionChanged, m_footer,
            &PlayerFooter::setPosition);
    connect(&m_services.player, &PlayerController::playingChanged, m_footer,
            &PlayerFooter::setPlaying);
    connect(&m_services.player, &PlayerController::loopModeChanged, m_footer,
            &PlayerFooter::setLoopMode);
    connect(&m_services.config, &ConfigService::changed, this, &MainWindow::applyConfig);
}

void MainWindow::wireNavigation() {
    connect(m_navToggle, &QAbstractButton::clicked, this,
            [this] { m_drawer->setOpen(!m_drawer->isOpen()); });
    connect(m_drawer, &NavDrawer::tabChosen, this, [this](LibraryTab tab) {
        setActiveTab(tab);
        setFocus();
    });
    connect(m_drawer, &NavDrawer::openChanged, this, [this](bool open) {
        const QString label = open ? tr("Close navigation") : tr("Open navigation");
        m_navToggle->setToolTip(label);
        m_navToggle->setAccessibleName(label);
    });
}

void MainWindow::wireFooter() {
    PlayerController &player = m_services.player;
    connect(m_footer, &PlayerFooter::settingsRequested, this, &MainWindow::settingsRequested);
    connect(m_footer, &PlayerFooter::themeToggleRequested, this, &MainWindow::themeToggleRequested);
    connect(m_footer, &PlayerFooter::previousRequested, &player, &PlayerController::previous);
    connect(m_footer, &PlayerFooter::playRequested, &player, &PlayerController::togglePlay);
    connect(m_footer, &PlayerFooter::nextRequested, &player, &PlayerController::next);
    connect(m_footer, &PlayerFooter::seekRequested, &player, &PlayerController::seek);
    connect(m_footer, &PlayerFooter::loopCycleRequested, &player, &PlayerController::cycleLoopMode);
    connect(m_footer, &PlayerFooter::longPressToggled, this, [this](bool enabled) {
        OrderedJson partial = OrderedJson::object();
        partial["longPressMode"] = enabled;
        m_services.config.updatePanel(partial);
    });
    connect(m_footer, &PlayerFooter::speedCommitted, this, [this](double speed) {
        OrderedJson partial = OrderedJson::object();
        partial["speed"] = jsonNumber(speed);
        m_services.config.updatePanel(partial);
    });
    connect(m_footer, &PlayerFooter::delayChanged, this, [this](int seconds) {
        OrderedJson partial = OrderedJson::object();
        partial["delayNext"] = seconds;
        m_services.config.updatePanel(partial);
    });
}

void MainWindow::setActiveTab(LibraryTab tab) {
    if (m_tab == LibraryTab::Store) {
        m_storeView->setQuery(m_search->text());
    } else {
        m_localQuery = m_search->text();
    }
    if (m_tab != tab && m_model->bulkMode()) {
        setBulkMode(false);
    }
    m_tab = tab;
    m_drawer->setActiveTab(tab);
    const bool store = tab == LibraryTab::Store;
    m_addButton->setVisible(!store);
    const QString nextQuery = store ? m_storeView->query() : m_localQuery;
    {
        const QSignalBlocker blocker(m_search);
        m_search->setPlaceholderText(tr(store ? kStorePlaceholder : kLocalPlaceholder));
        m_search->setText(nextQuery);
    }
    if (!nextQuery.isEmpty()) {
        m_search->expand(false);
    } else if (m_search->isExpanded() && !m_search->hasSearchFocus()) {
        m_search->collapse(isVisible());
    }
    if (store) {
        m_storeView->activate();
    } else {
        m_model->setSearchTerm(m_localQuery);
    }
    render();
}

bool MainWindow::showingLocalList() const {
    return m_pages->currentWidget() == m_localPage;
}

std::vector<int> MainWindow::playlistSheetIndices(const std::string &playlistId) const {
    std::vector<int> indices;
    if (const Playlist *playlist = m_services.playlists.find(playlistId)) {
        for (const std::string &key : playlist->sheetKeys) {
            const int index = m_services.library.indexOfPayload(key);
            if (index >= 0) {
                indices.push_back(index);
            }
        }
    }
    return indices;
}

void MainWindow::openPlaylist(const std::string &playlistId) {
    if (!m_services.playlists.find(playlistId)) {
        return;
    }
    m_activePlaylistId = playlistId;
    render();
}

void MainWindow::render() {
    const bool animated = isVisible();
    if (m_tab == LibraryTab::Store) {
        m_heading->setText(tr("Store"));
        m_detailReveal->setExpanded(false, animated);
        m_pages->setCurrentWidget(m_storeView);
    } else if (m_tab == LibraryTab::Playlists &&
               m_services.playlists.find(m_activePlaylistId) == nullptr) {
        m_activePlaylistId.clear();
        m_heading->setText(LibraryModel::tabTitle(LibraryTab::Playlists));
        m_detailReveal->setExpanded(false, animated);
        m_pages->setCurrentWidget(m_playlistsView);
    } else {
        const bool detail = m_tab == LibraryTab::Playlists;
        m_heading->setText(LibraryModel::tabTitle(m_tab));
        m_detailReveal->setExpanded(detail, animated);
        if (detail) {
            const Playlist *playlist = m_services.playlists.find(m_activePlaylistId);
            const std::vector<int> indices = playlistSheetIndices(m_activePlaylistId);
            m_detailBar->setPlaylist(toQString(playlist->name), static_cast<int>(indices.size()));
            m_model->setTab(LibraryTab::Playlists);
            m_model->setRestriction(indices, true);
        } else {
            m_model->setTab(m_tab);
            m_model->setRestriction({}, false);
        }
        m_pages->setCurrentWidget(m_localPage);
    }
    const bool localList = showingLocalList();
    m_bulkToggle->setVisible(localList);
    m_scrollTop->setVisible(localList &&
                            m_list->verticalScrollBar()->value() >= kScrollTopThreshold);
    refreshEmptyState();
    refreshBulkToolbar();
    alignSearchWithNavToggle();
}

void MainWindow::refreshEmptyState() {
    const bool empty = m_model->rowCount() == 0;
    m_empty->setVisible(empty);
    m_list->setVisible(!empty);
}

void MainWindow::refreshBulkToolbar() {
    const bool bulk = m_model->bulkMode();
    m_bulkReveal->setExpanded(bulk && showingLocalList(), isVisible());
    const QString label = bulk ? tr("Exit multi-select") : tr("Multi-select");
    const QSignalBlocker blocker(m_bulkToggle);
    m_bulkToggle->setText(label);
    m_bulkToggle->setChecked(bulk);
    if (!bulk) {
        return;
    }
    const std::vector<std::string> visible = m_model->visibleKeys();
    const std::set<std::string> &selected = m_model->selected();
    const bool all = !visible.empty() &&
                     std::all_of(visible.begin(), visible.end(),
                                 [&](const std::string &key) { return selected.contains(key); });
    m_bulkToolbar->setPlaylists(m_services.playlists.playlists(), m_bulkPlaylistId);
    m_bulkToolbar->setState(static_cast<int>(selected.size()), all, !visible.empty());
}

void MainWindow::setBulkMode(bool enabled) {
    if (enabled) {
        const auto &playlists = m_services.playlists.playlists();
        if (!m_services.playlists.find(m_bulkPlaylistId)) {
            m_bulkPlaylistId = playlists.empty() ? std::string() : playlists.front().id;
        }
    } else {
        m_bulkPlaylistId.clear();
    }
    m_menu->hide();
    m_model->setBulkMode(enabled);
    refreshBulkToolbar();
}

void MainWindow::onCardActivated(int libraryIndex) {
    const SheetEntry *entry = m_services.library.entry(libraryIndex);
    if (!entry) {
        return;
    }
    if (m_model->bulkMode()) {
        m_model->toggleSelected(entry->payloadFile());
        return;
    }
    m_services.player.selectLocal(libraryIndex, true);
}

void MainWindow::addSelectionToPlaylist() {
    const Playlist *playlist = m_services.playlists.find(m_bulkPlaylistId);
    if (!playlist) {
        showToast(Toast{
            ToastType::Warning, {}, trUtf8("Create or select a playlist first."), kDefaultToastMs});
        return;
    }
    std::vector<std::string> keys;
    for (const SheetEntry &entry : m_services.library.entries()) {
        if (m_model->selected().contains(entry.payloadFile())) {
            keys.push_back(entry.payloadFile());
        }
    }
    if (keys.empty()) {
        return;
    }
    const std::string name = playlist->name;
    auto added = m_services.playlists.addSheets(m_bulkPlaylistId, keys);
    if (!added) {
        showToast(Toast{ToastType::Warning, {}, added.error().userMessage, kDefaultToastMs});
        return;
    }
    showToast(Toast{added.value() > 0 ? ToastType::Success : ToastType::Warning,
                    {},
                    PlaylistService::bulkAddMessage(added.value(), name),
                    kDefaultToastMs});
}

void MainWindow::deleteSelection() {
    const std::set<std::string> selected = m_model->selected();
    if (selected.empty()) {
        return;
    }
    m_confirm->ask(toQString(LibraryService::deleteConfirmation(selected.size())),
                   [this, selected] {
                       const DeleteSummary summary = m_services.library.deleteSheets(selected);
                       showToast(LibraryService::deleteToast(summary));
                       if (summary.indexCommitted && !summary.deletedKeys.empty()) {
                           setBulkMode(false);
                       }
                   });
}

void MainWindow::setSkyStatus(const QString &text, int tone, const QString &tip) {
    m_sky->setStatus(text, static_cast<SkyStatusChip::Tone>(tone), tip);
    alignSearchWithNavToggle();
}

void MainWindow::showSeasonalBanner(const QString &themeId, const QString &themeName) {
    m_seasonalBannerId = themeId;
    if (m_seasonalBannerReveal) {
        m_seasonalBannerReveal->setExpanded(false);
    }
    const QString message =
        tr("The %1 seasonal theme is available. Would you like to enable it?\n\n"
           "Your previous theme will be restored automatically when the season ends.")
            .arg(themeName);
    m_confirm->askWithLabels(
        message, tr("Enable"), tr("Not now"),
        [this, themeId] {
            m_seasonalBannerId.clear();
            emit seasonalBannerAccepted(themeId);
        },
        [this, themeId] {
            m_seasonalBannerId.clear();
            emit seasonalBannerDismissed(themeId);
        });
}

void MainWindow::hideSeasonalBanner() {
    m_seasonalBannerId.clear();
    if (m_seasonalBannerReveal) {
        m_seasonalBannerReveal->setExpanded(false);
    }
}

void MainWindow::showSeasonalOptIn() {
    if (!m_seasonalOptIn) {
        m_seasonalOptIn = new SeasonalOptInDialog(this);
        connect(m_seasonalOptIn, &SeasonalOptInDialog::decided, this,
                &MainWindow::seasonalOptInDecided);
        connect(m_seasonalOptIn, &SeasonalOptInDialog::themeChosen, this,
                &MainWindow::seasonalPickerDecided);
    }
    m_seasonalOptIn->present();
}

void MainWindow::showSeasonalPicker(const std::vector<ThemeDefinition> &themes) {
    if (themes.empty()) {
        return;
    }
    if (!m_seasonalOptIn) {
        m_seasonalOptIn = new SeasonalOptInDialog(this);
        connect(m_seasonalOptIn, &SeasonalOptInDialog::decided, this,
                &MainWindow::seasonalOptInDecided);
        connect(m_seasonalOptIn, &SeasonalOptInDialog::themeChosen, this,
                &MainWindow::seasonalPickerDecided);
    }
    m_seasonalOptIn->presentPicker(themes);
}

void MainWindow::setSeasonalEffectsEnabled(bool enabled) {
    if (m_seasonal) {
        m_seasonal->setEffectsEnabled(enabled);
    }
}

void MainWindow::celebrateSeasonal() {
    if (m_seasonal) {
        m_seasonal->celebrate();
    }
}

void MainWindow::openSheetMenu(int libraryIndex, const QRect &anchor) {
    const SheetEntry *entry = m_services.library.entry(libraryIndex);
    if (!entry) {
        return;
    }
    m_menuContext = MenuContext::Sheet;
    m_menuLibraryIndex = libraryIndex;
    const bool favorite = m_services.favorites.isFavorite(entry->name());
    std::vector<SheetActionEntry> entries{
        {SheetAction::Favorite, favorite ? tr("Unfavorite") : tr("Favorite"),
         QStringLiteral("heart"), true, false, favorite},
        {SheetAction::Edit, tr("Edit"), QStringLiteral("sheet-editor")},
        {SheetAction::AddToPlaylist, tr("Add to playlist"), QStringLiteral("collection-plus")},
    };
    if (m_tab == LibraryTab::Playlists && !m_activePlaylistId.empty()) {
        const Playlist *playlist = m_services.playlists.find(m_activePlaylistId);
        const auto &keys = playlist->sheetKeys;
        const auto position = std::find(keys.begin(), keys.end(), entry->payloadFile());
        if (position != keys.end()) {
            entries.push_back({SheetAction::MoveUp, tr("Move up"), QStringLiteral("arrow-up-short"),
                               position != keys.begin()});
            entries.push_back({SheetAction::MoveDown, tr("Move down"),
                               QStringLiteral("arrow-down-short"), position + 1 != keys.end()});
        }
        entries.push_back({SheetAction::RemoveFromPlaylist, tr("Remove from playlist"),
                           QStringLiteral("dash-circle")});
    }
    entries.push_back({SheetAction::Delete, tr("Delete"), QStringLiteral("trash3"), true, true});
    m_menu->setEntries(std::move(entries));
    m_menu->popupBeside(anchor, QRect(mapToGlobal(QPoint(0, 0)), size()));
}

void MainWindow::openPlaylistMenu(const std::string &playlistId, const QRect &anchor) {
    m_menuContext = MenuContext::Playlist;
    m_menuPlaylistId = playlistId;
    m_menu->setEntries({
        {SheetAction::Rename, tr("Rename"), QStringLiteral("pencil")},
        {SheetAction::Delete, tr("Delete"), QStringLiteral("trash3"), true, true},
    });
    m_menu->popupBeside(anchor, QRect(mapToGlobal(QPoint(0, 0)), size()));
}

void MainWindow::handleMenuAction(int rawAction) {
    const auto action = static_cast<SheetAction>(rawAction);
    if (m_menuContext == MenuContext::Playlist) {
        const std::string id = m_menuPlaylistId;
        if (action == SheetAction::Rename) {
            m_picker->openForRename(id);
        } else if (action == SheetAction::Delete) {
            m_confirm->ask(tr("Delete this playlist? Sheets will remain in your library."),
                           [this, id] {
                               m_services.playlists.remove(id);
                               if (m_activePlaylistId == id) {
                                   m_activePlaylistId.clear();
                               }
                               render();
                           });
        }
        return;
    }

    const SheetEntry *entry = m_services.library.entry(m_menuLibraryIndex);
    if (!entry) {
        return;
    }
    const std::string key = entry->payloadFile();
    switch (action) {
    case SheetAction::Favorite:
        m_services.favorites.toggle(entry->name());
        break;
    case SheetAction::Edit:
        emit editorRequested(m_menuLibraryIndex);
        break;
    case SheetAction::AddToPlaylist:
        m_picker->openForSheet(m_menuLibraryIndex);
        break;
    case SheetAction::MoveUp:
        m_services.playlists.moveSheet(m_activePlaylistId, key, -1);
        break;
    case SheetAction::MoveDown:
        m_services.playlists.moveSheet(m_activePlaylistId, key, 1);
        break;
    case SheetAction::RemoveFromPlaylist:
        if (auto removed = m_services.playlists.removeSheet(m_activePlaylistId, key); !removed) {
            showToast(Toast{ToastType::Error, {}, removed.error().userMessage, kDefaultToastMs});
        }
        break;
    case SheetAction::Delete: {
        const DeleteSummary summary = m_services.library.deleteSheet(m_menuLibraryIndex);
        if (!summary.ok()) {
            showToast(LibraryService::deleteToast(summary));
        }
        break;
    }
    default:
        break;
    }
}

void MainWindow::applyConfig() {
    const Config config = m_services.config.value();
    m_footer->setShortcutLabels(toQString(config.shortcut.pre), toQString(config.shortcut.play),
                                toQString(config.shortcut.next));
    if (!m_footer->isEditingSpeed()) {
        m_footer->setSpeed(config.panel.speed);
    }
    m_footer->setLongPress(config.panel.longPressMode);
    const double delay = std::isfinite(config.panel.delayNext) ? config.panel.delayNext : 1.0;
    m_footer->setDelaySeconds(static_cast<int>(std::clamp(delay, 0.0, 5.0)));
}

void MainWindow::refreshTarget() {
    const PlaybackTarget &target = m_services.player.target();
    if (target.kind == PlaybackTarget::Kind::None) {
        m_footer->showEmpty();
        return;
    }
    m_footer->showTarget(toQString(target.name), target.hasHoldNotes, target.totalSeconds);
}

void MainWindow::importSheets() {
    const std::vector<std::filesystem::path> files = chooseSheetFiles(this);
    if (!files.empty()) {
        m_services.library.importFiles(files);
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (watched == windowHandle() && handleDragEvent(event)) {
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

bool MainWindow::handleDragEvent(QEvent *event) {
    switch (event->type()) {
    case QEvent::DragEnter: {
        auto *drag = static_cast<QDragEnterEvent *>(event);
        const QMimeData *mime = drag->mimeData();
        m_dropSession = mime && mime->hasUrls() && containsLocalFiles(mime->urls());
        if (!m_dropSession) {
            return false;
        }
        const SheetDropPreview preview = previewSheetDrop(mime->urls());
        m_dropAcceptable = preview.acceptable();
        m_menu->hide();
        m_dropOverlay->present(
            m_dropAcceptable ? DropOverlay::Mode::Ready : DropOverlay::Mode::Rejected,
            preview.knownSheetCount(), m_dropAcceptable && preview.otherFiles > 0);
        if (!m_dropAcceptable || !acceptAsCopy(drag)) {
            drag->ignore();
        }
        return true;
    }
    case QEvent::DragMove: {
        if (!m_dropSession) {
            return false;
        }
        auto *drag = static_cast<QDragMoveEvent *>(event);
        if (!m_dropAcceptable || !acceptAsCopy(drag)) {
            drag->ignore();
        }
        return true;
    }
    case QEvent::DragLeave:
        if (!m_dropSession) {
            return false;
        }
        m_dropSession = false;
        m_dropOverlay->dismiss();
        return true;
    case QEvent::Drop: {
        if (!m_dropSession) {
            return false;
        }
        m_dropSession = false;
        auto *drop = static_cast<QDropEvent *>(event);
        if (!m_dropAcceptable || !acceptAsCopy(drop)) {
            drop->ignore();
            m_dropOverlay->dismiss();
            return true;
        }
        importDroppedUrls(drop->mimeData()->urls());
        return true;
    }
    default:
        return false;
    }
}

void MainWindow::importDroppedUrls(const QList<QUrl> &urls) {
    SheetDropCollection collected = collectSheetDrop(urls);
    if (collected.files.empty()) {
        m_dropOverlay->dismiss();
        showToast(Toast{ToastType::Warning,
                        {},
                        trUtf8("No sheet files were found in what you dropped."),
                        kDefaultToastMs});
        return;
    }
    const int count = static_cast<int>(collected.files.size());
    m_dropOverlay->confirm(count);
    if (collected.truncated) {
        showToast(Toast{ToastType::Warning,
                        {},
                        fromQString(tr("Only the first %1 sheets were imported.").arg(count)),
                        kDefaultToastMs});
    }
    m_services.library.importFiles(std::move(collected.files));
}

void MainWindow::confirm(const QString &message, std::function<void()> onConfirm) {
    m_confirm->ask(message, std::move(onConfirm));
}

void MainWindow::showToast(const Toast &toast) {
    m_toasts->show(toast);
}

bool MainWindow::textInputHasFocus() const {
    const QWidget *focus = QApplication::focusWidget();
    return qobject_cast<const QLineEdit *>(focus) ||
           qobject_cast<const QAbstractSpinBox *>(focus) ||
           qobject_cast<const QTextEdit *>(focus) || qobject_cast<const QPlainTextEdit *>(focus) ||
           qobject_cast<const QComboBox *>(focus);
}

void MainWindow::handleShortcut(ShortcutAction action) {
    if (textInputHasFocus() || m_picker->isOpen()) {
        return;
    }
    PlayerController &player = m_services.player;
    switch (action) {
    case ShortcutAction::Previous:
        player.previous();
        break;
    case ShortcutAction::PlayPause:
        player.togglePlay();
        break;
    case ShortcutAction::Next:
        player.next();
        break;
    case ShortcutAction::IncreaseSpeed:
    case ShortcutAction::DecreaseSpeed:
        m_footer->setSpeed(m_services.config.panel().speed);
        break;
    }
}

void MainWindow::bringToFront() {
    if (isMinimized()) {
        showNormal();
    }
    show();
    raise();
    activateWindow();
}

void MainWindow::alignSearchWithNavToggle() {
    const int left = kNavToggleInset + m_navToggle->width() + kNavClearanceGap;
    if (QLayout *headerLayout = m_headerBar->layout()) {
        const QMargins hm = headerLayout->contentsMargins();
        if (hm.left() != left) {
            headerLayout->setContentsMargins(left, hm.top(), hm.right(), hm.bottom());
        }
    }
    const int headerHeight = std::max(kHeaderBarHeight, m_headerBar->sizeHint().height());
    const int navTop = std::max(0, kNavToggleInset + (headerHeight - m_navToggle->height()) / 2);
    m_navToggle->move(kNavToggleInset, navTop);

    const int bulkWidth =
        m_bulkToggle->isVisible() ? (m_bulkToggle->sizeHint().width() + kHeaderSpacing) : 0;
    const int skyWidth = m_sky->sizeHint().width() + kHeaderSpacing;
    const int headingWidth = m_heading->sizeHint().width();
    const int available =
        width() - left - kSidePadding - headingWidth - skyWidth - bulkWidth - (kHeaderSpacing * 2);
    m_search->setExpandedWidth(std::clamp(available, 140, kSearchExpandedMaxWidth));
}

void MainWindow::positionOverlays() {
    m_footer->setGeometry(0, height() - PlayerFooter::kHeight + PlayerFooter::kOverhang, width(),
                          PlayerFooter::kHeight);
    m_addButton->move(width() - kAddRight - m_addButton->width(),
                      height() - kAddBottom - m_addButton->height());
    m_scrollTop->move(width() - kScrollTopRight - m_scrollTop->width(),
                      height() - kScrollTopBottom - m_scrollTop->height());
    alignSearchWithNavToggle();
    m_drawer->syncToWindow();
    m_footer->raise();
    m_scrollTop->raise();
    m_addButton->raise();
    m_drawer->raise();
    m_navToggle->raise();
    if (m_seasonal) {
        m_seasonal->syncToWindow();
        m_seasonal->raise();
    }
    m_toasts->relayout();
    m_dropOverlay->syncToWindow();
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    m_menu->hide();
    positionOverlays();
}

}  // namespace sky
