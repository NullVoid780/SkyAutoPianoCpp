#pragma once

#include <QHash>
#include <QList>
#include <QPixmap>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QWidget>

class QEnterEvent;
class QMouseEvent;
class QShowEvent;
class QVariantAnimation;

namespace sky {

class ConfigService;
class HorizontalExpand;
class HttpClient;
class PlayerController;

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

class MiniPlayerWindow final : public QWidget {
    Q_OBJECT

public:
    MiniPlayerWindow(PlayerController &player, ConfigService &config);

    void setMainWindowPresence(MainWindowPresence presence);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    enum class Control { None, Previous, Play, Next, Hide };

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

    PlayerController &m_player;
    ConfigService &m_config;
    HorizontalExpand *m_expand;
    HttpClient *m_http;
    QVariantAnimation *m_progressAnimation;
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
