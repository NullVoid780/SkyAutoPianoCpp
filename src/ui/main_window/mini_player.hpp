#pragma once

#include <QHash>
#include <QList>
#include <QPixmap>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QWidget>

#include "ui/controllers/player_controller.hpp"

class QEnterEvent;
class QMouseEvent;
class QShowEvent;
class QTimer;
class QWheelEvent;
class QVariantAnimation;

namespace sky {

class ConfigService;
class HorizontalExpand;
class HttpClient;

QPoint miniPlayerDefaultPosition(const QRect &available, const QSize &size);
QPoint miniPlayerClampedPosition(QPoint wanted, const QSize &size,
                                 const QList<QRect> &availableScreens);
qreal miniPlayerProgress(int positionSeconds, int totalSeconds);
// The two ends of the straight progress segment on the pill's bottom line,
// left to right, trimmed to the given progress fraction. Corners and sides
// are excluded entirely.
QList<QPointF> miniPlayerProgressBorderPoints(const QRectF &pill, qreal fraction);
// The one cover slot inside the pill body, shared by real artwork and the
// round music-note placeholder. Its left margin is derived from the body
// height, so it always equals the top and bottom margins.
QRectF miniPlayerCoverRect(const QRectF &pill);
// Where the title and author start: exactly that same margin past the
// slot, so the icon-to-text gap matches the margins around the icon and
// swapping between artwork and the placeholder never moves text.
qreal miniPlayerTextLeft(const QRectF &pill);

// What the main window is doing, as reported by Application. The pill is a
// stand-in for the main window, so an open main window always wins.
enum class MainWindowPresence { Open, Minimized, Hidden };
bool miniPlayerShouldShow(bool enabled, bool songSelected, MainWindowPresence mainWindow);

// The playlist panel opens upward from the pill with a small gap, aligned
// to its left edge. It only flips below the pill when the available screen
// genuinely has no room above, and it always stays fully on that screen.
QRect miniPlayerQueuePanelRect(const QRect &pill, const QSize &panel, const QRect &available);
int miniPlayerQueuePanelHeight(int songCount);

// The now-playing list, in its own non-activating topmost window so picking
// a song never takes the keyboard away from Sky. No drop shadow, exactly
// like the pill it belongs to.
class MiniPlayerQueuePanel final : public QWidget {
    Q_OBJECT

public:
    explicit MiniPlayerQueuePanel();

    void showQueue(PlaybackQueue queue, const QRect &pill, const QRect &available);
    void refreshQueue(PlaybackQueue queue);
    // The state the panel is heading to, which differs from isVisible()
    // while a close animation is still fading it out. Hover, toggle and
    // the playlist button's lit state all key on this, so a click or a
    // cursor crossing mid-animation can't leave it half-open.
    bool isOpen() const { return m_open; }
    void hideQueue(bool animated);

signals:
    void songChosen(int libraryIndex);
    void pointerEntered();
    void pointerLeft();

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    QRect rowsRect() const;
    QRect rowRect(int row) const;
    QRect thumbRect() const;
    int maxScroll() const;
    int rowAt(const QPoint &point) const;
    void scrollToCurrent();
    void applyReveal(qreal reveal);
    void animateReveal(qreal target, int durationMs);

    PlaybackQueue m_queue;
    QVariantAnimation *m_revealAnimation;
    QRect m_restGeometry;
    qreal m_reveal = 0.0;
    int m_riseOffset = 0;
    bool m_open = false;
    int m_scroll = 0;
    int m_hovered = -1;
    int m_pressed = -1;
    bool m_draggingThumb = false;
    int m_thumbGrab = 0;
};

// The pill's painted controls and what a completed click on each one does.
// The mapping is a free function so a test can lock it: the playlist
// button once shipped with its click case setting only the tooltip, which
// no geometry test could ever catch.
enum class MiniPlayerControl { None, Previous, Play, Next, Queue, Hide };
enum class MiniPlayerAction { None, Previous, TogglePlay, Next, ToggleQueue, Hide };
MiniPlayerAction miniPlayerControlAction(MiniPlayerControl control, bool localTarget);
// A double-click restores the main window only from the pill body. Landing
// on a control means the user was working that control, not asking for the app.
bool miniPlayerDoubleClickRestores(MiniPlayerControl control);

class MiniPlayerWindow final : public QWidget {
    Q_OBJECT

public:
    MiniPlayerWindow(PlayerController &player, ConfigService &config);

    void setMainWindowPresence(MainWindowPresence presence);

signals:
    void restoreRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    using Control = MiniPlayerControl;

    QRectF pillRect() const;
    QRectF controlRect(Control control) const;
    Control controlAt(const QPointF &point) const;
    QList<QRect> availableScreens() const;
    void placeInitially();
    void refreshVisibility();
    void refreshTarget();
    void refreshProgress(bool animated);
    void fetchCover(const QString &url);
    void persistPosition();
    void updateToolTip();
    QRect availableForPill() const;
    void toggleQueuePanel();
    void closeQueuePanel(bool animated = true);
    void scheduleHoverCheck();

    PlayerController &m_player;
    ConfigService &m_config;
    HorizontalExpand *m_expand;
    HttpClient *m_http;
    QVariantAnimation *m_progressAnimation;
    MiniPlayerQueuePanel *m_panel;
    QTimer *m_hoverTimer;
    QHash<QString, QPixmap> m_coverCache;
    QPixmap m_cover;
    QString m_coverUrl;
    quint64 m_coverToken = 0;
    qreal m_progress = 0.0;
    Control m_hovered = Control::None;
    Control m_pressed = Control::None;
    QPoint m_dragOffset;
    QPoint m_pressGlobal;
    bool m_dragging = false;
    bool m_maybeDrag = false;
    bool m_placed = false;
    MainWindowPresence m_mainWindow = MainWindowPresence::Hidden;
};

}  // namespace sky
