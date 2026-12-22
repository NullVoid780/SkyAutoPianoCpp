#include "ui/main_window/mini_player.hpp"

#include <QCursor>
#include <QEnterEvent>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QVariantAnimation>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "core/json.hpp"
#include "core/string_utils.hpp"
#include "core/translator.hpp"
#include "platform/window_attributes.hpp"
#include "services/settings/config_service.hpp"
#include "ui/controllers/player_controller.hpp"
#include "ui/core/easing.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/inline_switch.hpp"

namespace sky {

namespace {

// Every dimension of the pill lives here so the whole widget scales as one
// piece. The third live test asked for smaller and roomier at once, so the
// interior padding went up while the pill shrank: text space gave way, the
// margins and the hit targets didn't.
constexpr int kCollapsedWidth = 168;
// Hover width and expanded-card width are the same 320 px, so expanding
// the pill is a vertical morph in place rather than a second, wider
// popup. Six 26 px controls with 4 px gaps still leave room for text.
constexpr int kExpandedWidth = 320;
constexpr int kHeight = 42;
// No drop shadow behind the pill, so the translucent window only needs
// this hair of room to keep the border stroke from clipping.
constexpr qreal kInset = 1.0;
constexpr qreal kCoverSize = 28.0;
constexpr int kCoverGlyph = 15;
constexpr qreal kTextRightPadding = 12.0;
constexpr qreal kTextControlGap = 10.0;
constexpr qreal kTitleTop = 3.0;
constexpr qreal kTitleHeight = 17.0;
constexpr qreal kAuthorTop = 20.0;
constexpr qreal kAuthorHeight = 14.0;
constexpr int kTitleFontSize = 12;
constexpr int kAuthorFontSize = 10;
constexpr qreal kControlSize = 26.0;
constexpr qreal kControlGap = 4.0;
constexpr qreal kControlRightPadding = 10.0;
constexpr qreal kControlRadius = 7.0;
constexpr int kSkipGlyph = 13;
constexpr int kPlayGlyph = 15;
constexpr int kHideGlyph = 10;
constexpr qreal kBorderWidth = 2.5;
// Extra inset past each corner tangent point, so the progress stroke's
// round caps stay inside the silhouette where the pill starts curving up.
constexpr qreal kProgressEndInset = 2.0;
constexpr int kScreenMargin = 16;
constexpr int kQueueGlyph = 13;
constexpr int kExpandGlyph = 15;
// The playlist panel matches the expanded pill's width, so the two read as
// one attached piece when it opens upward.
constexpr int kPanelGap = 8;
constexpr int kPanelHeader = 36;
constexpr int kPanelRowHeight = 38;
constexpr int kPanelMaxRows = 8;
constexpr int kPanelBottomPadding = 4;
constexpr int kPanelRowInset = 6;
constexpr int kPanelTextInset = 14;
constexpr qreal kPanelRadius = 14.0;
// The playing song keeps the same fill and text as every other row, with
// no border around it. The menu's own indicator bar marks it, and its
// text steps a few pixels to the right of the other rows:
// NavTab paints a 3 px capsule at rest, 4 px from the left edge and
// centred vertically; panel rows are a touch shorter than the menu's,
// so the bar is 16 px here.
// NavTab nudges content only on hover (6 px, fading out as the tab
// activates), so there's no selection offset to match. Four pixels is
// enough for the playing row to step forward without looking misaligned.
constexpr qreal kPlayingTextShift = 4.0;
constexpr qreal kPlayingBarWidth = 3.0;
constexpr qreal kPlayingBarHeight = 16.0;
constexpr qreal kPlayingBarInset = 4.0;
// Rows reserve room for the indicator whether or not they carry it, the
// way NavTab keeps its content at 14 px on every item. Only the playing
// row's own text moves, by kPlayingTextShift.
constexpr qreal kPanelRowContentInset = 14.0;
// The panel fades in while rising the last few pixels out of the pill,
// and reverses a touch faster. This is a button clicked repeatedly, so
// the motion stays snappy rather than showy.
constexpr int kPanelRise = 10;
constexpr int kPanelOpenMs = 190;
constexpr int kPanelCloseMs = 150;

// The icon slot's one margin, derived from the body so the left inset,
// the top and bottom insets and the gap to the text all stay equal at any
// pill height. The round auto-piano badge always sits in the slot, so
// the badge never moves anything around it.
qreal coverMargin(const QRectF &pill) {
    return (pill.height() - kCoverSize) / 2.0;
}

int clampCoordinate(int value, int low, int high) {
    return std::clamp(value, low, std::max(low, high));
}

QPainterPath bottomBorderPath(const QRectF &pill, qreal fraction) {
    QPainterPath path;
    const QList<QPointF> points = miniPlayerProgressBorderPoints(pill, fraction);
    if (points.isEmpty()) {
        return path;
    }
    path.moveTo(points.first());
    for (qsizetype i = 1; i < points.size(); ++i) {
        path.lineTo(points[i]);
    }
    return path;
}

}  // namespace

QList<QPointF> miniPlayerProgressBorderPoints(const QRectF &pill, qreal fraction) {
    // One straight segment on the bottom line, nothing else. Earlier paths
    // followed the corner curves, and even the lower half of each corner
    // still read as the progress bending upward at the ends, so the span
    // now covers only the straight portion of the bottom edge, inset a
    // touch past the corner tangent points for the round caps. Fraction
    // maps linearly to x, which makes the direction unambiguous: 0.25
    // covers the left quarter.
    const qreal radius = pill.height() / 2.0;
    const qreal startX = pill.left() + radius + kProgressEndInset;
    const qreal endSpanX = pill.right() - radius - kProgressEndInset;
    const qreal endX = startX + (endSpanX - startX) * std::clamp(fraction, 0.0, 1.0);
    return {{startX, pill.bottom()}, {endX, pill.bottom()}};
}

QRectF miniPlayerCoverRect(const QRectF &pill) {
    const qreal margin = coverMargin(pill);
    return {pill.left() + margin, pill.top() + margin, kCoverSize, kCoverSize};
}

qreal miniPlayerTextLeft(const QRectF &pill) {
    return miniPlayerCoverRect(pill).right() + coverMargin(pill);
}

QPoint miniPlayerDefaultPosition(const QRect &available, const QSize &size) {
    // First run only: bottom-left of the available geometry, which already
    // excludes the taskbar, with the same margin on both edges. Callers pass
    // the expanded size, so clamping also keeps hover expansion on screen.
    return miniPlayerClampedPosition(QPoint(available.left() + kScreenMargin,
                                            available.bottom() - size.height() + 1 - kScreenMargin),
                                     size, {available});
}

QPoint miniPlayerClampedPosition(QPoint wanted, const QSize &size,
                                 const QList<QRect> &availableScreens) {
    if (availableScreens.isEmpty()) {
        return wanted;
    }
    QRect chosen = availableScreens.first();
    qint64 bestOverlap = -1;
    qint64 bestDistance = 0;
    const QRect wantedRect(wanted, size);
    for (const QRect &screen : availableScreens) {
        const QRect overlapRect = screen.intersected(wantedRect);
        const qint64 overlap =
            overlapRect.isValid() ? qint64(overlapRect.width()) * overlapRect.height() : 0;
        const QPoint delta = screen.center() - wantedRect.center();
        const qint64 distance = qint64(delta.x()) * delta.x() + qint64(delta.y()) * delta.y();
        if (overlap > bestOverlap || (overlap == bestOverlap && distance < bestDistance)) {
            chosen = screen;
            bestOverlap = overlap;
            bestDistance = distance;
        }
    }
    return {clampCoordinate(wanted.x(), chosen.left(), chosen.right() - size.width() + 1),
            clampCoordinate(wanted.y(), chosen.top(), chosen.bottom() - size.height() + 1)};
}

qreal miniPlayerProgress(int positionSeconds, int totalSeconds) {
    if (totalSeconds <= 0) {
        return 0.0;
    }
    return std::clamp(qreal(positionSeconds) / totalSeconds, 0.0, 1.0);
}

bool miniPlayerShouldShow(bool enabled, bool songSelected, MainWindowPresence mainWindow) {
    return enabled && songSelected && mainWindow != MainWindowPresence::Open;
}

MiniPlayerAnchorSide miniPlayerAnchorSide(const QRect &pill, const QRect &available) {
    return pill.center().x() <= available.center().x() ? MiniPlayerAnchorSide::Left
                                                       : MiniPlayerAnchorSide::Right;
}

QRect miniPlayerExpandedRect(const QRect &pill, const QSize &expanded, const QRect &available,
                             MiniPlayerAnchorSide side) {
    // The anchored side edge and the bottom edge stay put. Clamping only
    // moves the result when the pill was dragged so close to an edge that
    // keeping both anchors would leave the screen.
    const int wantedX =
        side == MiniPlayerAnchorSide::Left ? pill.left() : pill.right() + 1 - expanded.width();
    const int wantedY = pill.bottom() + 1 - expanded.height();
    return {clampCoordinate(wantedX, available.left(), available.right() - expanded.width() + 1),
            clampCoordinate(wantedY, available.top(), available.bottom() - expanded.height() + 1),
            expanded.width(), expanded.height()};
}

QRect miniPlayerMorphRect(const QRect &from, const QRect &to, qreal progress) {
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    const auto lerp = [clamped](int start, int end) {
        return static_cast<int>(std::lround(start + (end - start) * clamped));
    };
    return {lerp(from.x(), to.x()), lerp(from.y(), to.y()), lerp(from.width(), to.width()),
            lerp(from.height(), to.height())};
}

MiniPlayerDragOutcome miniPlayerDragOutcome(bool expanded, bool hoverExpanded,
                                            bool passedThreshold) {
    if (!passedThreshold) {
        return {};
    }
    return {true, expanded, !expanded && hoverExpanded};
}

MiniPlayerAction miniPlayerControlAction(MiniPlayerControl control, bool localTarget) {
    switch (control) {
    case MiniPlayerControl::Previous:
        // Direct Store playback has no local list to step through.
        return localTarget ? MiniPlayerAction::Previous : MiniPlayerAction::None;
    case MiniPlayerControl::Play:
        return MiniPlayerAction::TogglePlay;
    case MiniPlayerControl::Next:
        return localTarget ? MiniPlayerAction::Next : MiniPlayerAction::None;
    case MiniPlayerControl::Queue:
        return MiniPlayerAction::ToggleQueue;
    case MiniPlayerControl::Expand:
        return MiniPlayerAction::ToggleCard;
    case MiniPlayerControl::Hide:
        return MiniPlayerAction::Hide;
    case MiniPlayerControl::None:
        return MiniPlayerAction::None;
    }
    return MiniPlayerAction::None;
}

bool miniPlayerDoubleClickRestores(MiniPlayerControl control) {
    return control == MiniPlayerControl::None;
}

QRect miniPlayerQueuePanelRect(const QRect &pill, const QSize &panel, const QRect &available) {
    // Upward is the requirement, not a preference: at the default
    // bottom-left spot the panel simply sits above the pill with a small
    // gap. Only a pill dragged somewhere with genuinely no room above
    // flips the panel below it, and either way the result is clamped fully
    // onto the available screen.
    const int above = pill.top() - kPanelGap - panel.height();
    const int below = pill.bottom() + 1 + kPanelGap;
    int y = above;
    if (above < available.top() && below + panel.height() - 1 <= available.bottom()) {
        y = below;
    }
    return {clampCoordinate(pill.left(), available.left(), available.right() - panel.width() + 1),
            clampCoordinate(y, available.top(), available.bottom() - panel.height() + 1),
            panel.width(), panel.height()};
}

int miniPlayerQueuePanelHeight(int songCount) {
    const int rows = std::clamp(songCount, 1, kPanelMaxRows);
    return kPanelHeader + rows * kPanelRowHeight + kPanelBottomPadding;
}

MiniPlayerQueuePanel::MiniPlayerQueuePanel()
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                           Qt::WindowDoesNotAcceptFocus),
      m_revealAnimation(new QVariantAnimation(this)) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
    // Same QVariantAnimation + shared easing pattern HorizontalExpand uses
    // for the pill's own expand, so the two motions feel like one system.
    connect(m_revealAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { applyReveal(value.toReal()); });
    connect(m_revealAnimation, &QVariantAnimation::finished, this, [this] {
        applyReveal(m_open ? 1.0 : 0.0);
        if (!m_open) {
            hide();
        }
    });
}

void MiniPlayerQueuePanel::applyReveal(qreal reveal) {
    m_reveal = std::clamp(reveal, 0.0, 1.0);
    if (m_restGeometry.isValid()) {
        // Shifted toward the pill while hidden, exactly at rest when open.
        const int shift = static_cast<int>(std::lround((1.0 - m_reveal) * m_riseOffset));
        setGeometry(m_restGeometry.translated(0, shift));
    }
    update();
}

void MiniPlayerQueuePanel::animateReveal(qreal target, int durationMs) {
    const qreal distance = std::abs(target - m_reveal);
    m_revealAnimation->stop();
    if (distance <= 0.001) {
        applyReveal(target);
        if (!m_open) {
            hide();
        }
        return;
    }
    // Duration scales with the distance left, so reversing mid-animation
    // picks up from the current frame instead of restarting.
    m_revealAnimation->setEasingCurve(
        easingCurve(target > m_reveal ? Easing::EaseOut : Easing::Ease));
    m_revealAnimation->setDuration(
        std::max(60, static_cast<int>(std::lround(durationMs * distance))));
    m_revealAnimation->setStartValue(m_reveal);
    m_revealAnimation->setEndValue(target);
    m_revealAnimation->start();
}

void MiniPlayerQueuePanel::hideQueue(bool animated) {
    m_open = false;
    if (!isVisible()) {
        m_revealAnimation->stop();
        applyReveal(0.0);
        return;
    }
    if (animated) {
        animateReveal(0.0, kPanelCloseMs);
        return;
    }
    // Forced closes (dragging the pill, the main window coming back) hide
    // at once: a fading panel would float where the pill no longer is.
    m_revealAnimation->stop();
    hide();
    applyReveal(0.0);
}

void MiniPlayerQueuePanel::showQueue(PlaybackQueue queue, const QRect &pill,
                                     const QRect &available) {
    m_queue = std::move(queue);
    m_hovered = -1;
    m_pressed = -1;
    m_open = true;
    const QSize panel(kExpandedWidth,
                      miniPlayerQueuePanelHeight(static_cast<int>(m_queue.songs.size())));
    m_restGeometry = miniPlayerQueuePanelRect(pill, panel, available);
    // Rise out of the pill: from below when the panel sits above it, from
    // above in the rare flipped case.
    m_riseOffset = m_restGeometry.bottom() < pill.top() ? kPanelRise : -kPanelRise;
    if (!isVisible()) {
        m_reveal = 0.0;
    }
    applyReveal(m_reveal);
    scrollToCurrent();
    setAccessibleName(m_queue.title);
    show();
    animateReveal(1.0, kPanelOpenMs);
}

void MiniPlayerQueuePanel::refreshQueue(PlaybackQueue queue) {
    m_queue = std::move(queue);
    const int height = miniPlayerQueuePanelHeight(static_cast<int>(m_queue.songs.size()));
    if (height != this->height()) {
        // Keep the edge nearest the pill where it was is overkill here; the
        // panel reopens anchored, and a mid-open size change only happens
        // when the library itself changes under it.
        m_restGeometry.setSize(QSize(kExpandedWidth, height));
        applyReveal(m_reveal);
    }
    m_scroll = std::clamp(m_scroll, 0, maxScroll());
    scrollToCurrent();
    update();
}

QRect MiniPlayerQueuePanel::rowsRect() const {
    return {0, kPanelHeader, width(), height() - kPanelHeader - kPanelBottomPadding};
}

QRect MiniPlayerQueuePanel::rowRect(int row) const {
    return {kPanelRowInset, kPanelHeader + row * kPanelRowHeight - m_scroll,
            width() - 2 * kPanelRowInset, kPanelRowHeight};
}

int MiniPlayerQueuePanel::maxScroll() const {
    return std::max(0,
                    static_cast<int>(m_queue.songs.size()) * kPanelRowHeight - rowsRect().height());
}

QRect MiniPlayerQueuePanel::thumbRect() const {
    const int range = maxScroll();
    if (range == 0) {
        return {};
    }
    const QRect rows = rowsRect();
    const int thumb = std::max(28, rows.height() * rows.height() / (rows.height() + range));
    const int y = rows.top() + (rows.height() - thumb) * m_scroll / range;
    return {width() - 7, y, 4, thumb};
}

int MiniPlayerQueuePanel::rowAt(const QPoint &point) const {
    if (!rowsRect().contains(point)) {
        return -1;
    }
    const int row = (point.y() - kPanelHeader + m_scroll) / kPanelRowHeight;
    return row >= 0 && row < static_cast<int>(m_queue.songs.size()) ? row : -1;
}

void MiniPlayerQueuePanel::scrollToCurrent() {
    for (int i = 0; i < static_cast<int>(m_queue.songs.size()); ++i) {
        if (m_queue.songs[static_cast<std::size_t>(i)].current) {
            m_scroll =
                std::clamp(i * kPanelRowHeight - rowsRect().height() / 2 + kPanelRowHeight / 2, 0,
                           maxScroll());
            return;
        }
    }
    m_scroll = std::clamp(m_scroll, 0, maxScroll());
}

void MiniPlayerQueuePanel::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    applyNonActivatingTopmost(this);
}

void MiniPlayerQueuePanel::enterEvent(QEnterEvent *event) {
    QWidget::enterEvent(event);
    emit pointerEntered();
}

void MiniPlayerQueuePanel::leaveEvent(QEvent *event) {
    QWidget::leaveEvent(event);
    m_hovered = -1;
    update();
    emit pointerLeft();
}

void MiniPlayerQueuePanel::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const QPoint point = event->position().toPoint();
    if (thumbRect().adjusted(-4, 0, 4, 0).contains(point)) {
        m_draggingThumb = true;
        m_thumbGrab = point.y() - thumbRect().top();
    } else {
        m_pressed = rowAt(point);
    }
    update();
    event->accept();
}

void MiniPlayerQueuePanel::mouseMoveEvent(QMouseEvent *event) {
    const QPoint point = event->position().toPoint();
    if (m_draggingThumb) {
        const QRect rows = rowsRect();
        const int thumb = thumbRect().height();
        const int travel = std::max(1, rows.height() - thumb);
        m_scroll = std::clamp((point.y() - m_thumbGrab - rows.top()) * maxScroll() / travel, 0,
                              maxScroll());
        update();
        return;
    }
    const int hovered = rowAt(point);
    if (hovered != m_hovered) {
        m_hovered = hovered;
        update();
    }
    setCursor(hovered >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void MiniPlayerQueuePanel::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const bool wasDragging = m_draggingThumb;
    m_draggingThumb = false;
    const int pressed = m_pressed;
    m_pressed = -1;
    update();
    if (!wasDragging && pressed >= 0 && rowAt(event->position().toPoint()) == pressed) {
        const int index = m_queue.songs[static_cast<std::size_t>(pressed)].index;
        if (index >= 0) {
            emit songChosen(index);
        }
    }
    event->accept();
}

void MiniPlayerQueuePanel::wheelEvent(QWheelEvent *event) {
    const int steps = event->angleDelta().y() / 120;
    if (steps != 0 && maxScroll() > 0) {
        m_scroll = std::clamp(m_scroll - steps * kPanelRowHeight, 0, maxScroll());
        m_hovered = rowAt(event->position().toPoint());
        update();
        event->accept();
    }
}

void MiniPlayerQueuePanel::paintEvent(QPaintEvent *) {
    const Theme &theme = currentTheme();
    QPainter painter(this);
    preparePainter(painter);
    // Painted opacity rather than window opacity: the window is already
    // translucent, so this fades the whole panel as one piece.
    painter.setOpacity(m_reveal);
    const QRectF body = QRectF(rect()).adjusted(kInset, kInset, -kInset, -kInset);
    // Same surface as the pill and, just as deliberately, no drop shadow.
    painter.fillPath(roundedPath(body, kPanelRadius), withAlpha(theme.popoverFill, 0.98));
    painter.setPen(QPen(theme.popoverBorder, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(roundedPath(body.adjusted(0.5, 0.5, -0.5, -0.5), kPanelRadius - 0.5));

    const QFont headingFont = FontLoader::font(12, QFont::DemiBold);
    const QFont titleFont = FontLoader::font(kTitleFontSize, QFont::Normal);
    const QFont authorFont = FontLoader::font(kAuthorFontSize, QFont::Normal);
    painter.setFont(headingFont);
    painter.setPen(theme.fontColor);
    const qreal headingWidth = width() - 2 * kPanelTextInset - 36;
    painter.drawText(
        QRectF(kPanelTextInset, 0, headingWidth, kPanelHeader), Qt::AlignLeft | Qt::AlignVCenter,
        QFontMetricsF(headingFont).elidedText(m_queue.title, Qt::ElideRight, headingWidth));
    painter.setFont(authorFont);
    painter.setPen(withAlpha(theme.fontColor, 0.58));
    painter.drawText(QRectF(width() - kPanelTextInset - 36, 0, 36, kPanelHeader),
                     Qt::AlignRight | Qt::AlignVCenter, QString::number(m_queue.songs.size()));
    painter.setPen(QPen(withAlpha(theme.fontColor, 0.10), 1.0));
    painter.drawLine(QPointF(kPanelTextInset, kPanelHeader - 0.5),
                     QPointF(width() - kPanelTextInset, kPanelHeader - 0.5));

    painter.save();
    painter.setClipRect(rowsRect());
    for (int i = 0; i < static_cast<int>(m_queue.songs.size()); ++i) {
        const QRect row = rowRect(i);
        if (!row.intersects(rowsRect())) {
            continue;
        }
        const PlaybackQueueSong &song = m_queue.songs[static_cast<std::size_t>(i)];
        // Hover and press feedback treat every row alike. The playing
        // song gets no fill change and no border at rest, only the
        // menu-style indicator bar below and its small text shift.
        if (i == m_pressed) {
            painter.fillPath(roundedPath(QRectF(row), 10.0), withAlpha(theme.hoverColor, 0.20));
        } else if (i == m_hovered) {
            painter.fillPath(roundedPath(QRectF(row), 10.0), theme.menuHoverFill);
        }
        if (song.current) {
            // The menu blends this bar toward white only because its
            // active tab sits on an accent fill. The panel row has no
            // fill, so the bar stays the theme accent itself.
            const QRectF bar(row.left() + kPlayingBarInset,
                             QRectF(row).center().y() - kPlayingBarHeight / 2.0, kPlayingBarWidth,
                             kPlayingBarHeight);
            paintPill(painter, bar, theme.hoverColor);
        }
        // Title and author move together. textWidth derives from left,
        // so the shifted row still elides against the same right edge.
        const qreal left =
            row.left() + kPanelRowContentInset + (song.current ? kPlayingTextShift : 0.0);
        const qreal textWidth = row.right() - 10 - left - (maxScroll() > 0 ? 6 : 0);
        const QFont &font = titleFont;
        painter.setFont(font);
        painter.setPen(theme.fontColor);
        painter.drawText(QRectF(left, row.top() + 2, textWidth, 18),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QFontMetricsF(font).elidedText(song.title, Qt::ElideRight, textWidth));
        painter.setFont(authorFont);
        painter.setPen(withAlpha(theme.fontColor, 0.68));
        painter.drawText(
            QRectF(left, row.top() + 20, textWidth, 15), Qt::AlignLeft | Qt::AlignVCenter,
            QFontMetricsF(authorFont).elidedText(song.author, Qt::ElideRight, textWidth));
    }
    painter.restore();

    if (const QRect thumb = thumbRect(); !thumb.isEmpty()) {
        painter.fillPath(roundedPath(QRectF(thumb), 2.0), theme.scrollHandle);
    }
}

MiniPlayerWindow::MiniPlayerWindow(PlayerController &player, ConfigService &config)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                           Qt::WindowDoesNotAcceptFocus),
      m_player(player), m_config(config), m_morphAnimation(new QVariantAnimation(this)),
      m_progressAnimation(new QVariantAnimation(this)), m_panel(new MiniPlayerQueuePanel()),
      m_longPressSwitch(new InlineSwitch(tr("Long-press mode: "), this)),
      m_hoverTimer(new QTimer(this)) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    resize(kCollapsedWidth, kHeight);
    setAccessibleName(tr("Floating Mini Player"));
    setWindowTitle(tr("Floating Mini Player"));

    // The long-press control is the main window's real InlineSwitch, not a
    // painted copy. It lives over the expanded row and never takes focus,
    // so using it cannot pull the keyboard away from Sky.
    m_longPressSwitch->setFocusPolicy(Qt::NoFocus);
    m_longPressSwitch->setMouseTracking(true);
    m_longPressSwitch->hide();
    connect(m_longPressSwitch, &QAbstractButton::toggled, this, [this](bool enabled) {
        OrderedJson partial = OrderedJson::object();
        partial["longPressMode"] = enabled;
        m_config.updatePanel(partial);
    });

    // One morph animation drives hover width, card height and geometry.
    // Keeping them in one place is what makes the pill itself grow toward
    // the anchored side instead of a second window appearing above it.
    connect(m_morphAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { applyMorph(value.toReal()); });
    connect(m_morphAnimation, &QVariantAnimation::finished, this, [this] {
        applyMorph(1.0);
        layoutLongPressSwitch();
        updateToolTip();
        update();
    });

    m_progressAnimation->setDuration(300);
    m_progressAnimation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_progressAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) {
                m_progress = value.toReal();
                update();
            });

    connect(&m_player, &PlayerController::targetChanged, this, [this] {
        refreshTarget();
        refreshVisibility();
        if (m_panel->isOpen()) {
            m_panel->refreshQueue(m_player.nowPlayingQueue());
        }
        refreshCard();
    });
    connect(&m_player, &PlayerController::playingChanged, this, [this] {
        updateToolTip();
        refreshCard();
        update();
    });
    connect(&m_player, &PlayerController::positionChanged, this, [this] {
        refreshProgress(true);
        refreshCard();
    });
    connect(&m_player, &PlayerController::loopModeChanged, this, [this] { refreshCard(); });
    connect(&m_config, &ConfigService::changed, this, [this] {
        refreshVisibility();
        refreshCard();
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] {
        m_longPressSwitch->update();
        update();
    });

    m_hoverTimer->setSingleShot(true);
    m_hoverTimer->setInterval(260);
    connect(m_hoverTimer, &QTimer::timeout, this, [this] {
        // The pill and playlist panel are one hover region while the panel
        // is up, with a grace period for crossing the gap between them.
        // Leaving both closes the panel and shrinks the pill back down.
        const QPoint cursor = QCursor::pos();
        if (geometry().contains(cursor) ||
            (m_panel->isOpen() && m_panel->geometry().contains(cursor)) ||
            m_expandedView.isInteracting() || m_dragging) {
            return;
        }

        closeQueuePanel();
        if (m_cardOpen) {
            closeCard();
        } else {
            setHoverExpanded(false);
        }
        update();
    });

    connect(m_panel, &MiniPlayerQueuePanel::pointerEntered, this, [this] {
        if (!m_panel->isOpen()) {
            return;  // crossing a panel that's already fading out
        }
        m_hoverTimer->stop();
        if (!m_cardOpen) {
            setHoverExpanded(true);
        }
    });
    connect(m_panel, &MiniPlayerQueuePanel::pointerLeft, this,
            &MiniPlayerWindow::scheduleHoverCheck);
    connect(m_panel, &MiniPlayerQueuePanel::songChosen, this, [this](int index) {
        closeQueuePanel();
        m_player.playQueueSong(index);
        scheduleHoverCheck();
    });

    refreshTarget();
    refreshVisibility();
}

QRectF MiniPlayerWindow::pillRect() const {
    return QRectF(rect()).adjusted(kInset, kInset, -kInset, -kInset);
}

QRectF MiniPlayerWindow::controlRect(Control control) const {
    const QRectF pill = pillRect();
    int fromRight = 0;
    switch (control) {
    case Control::Previous:
        fromRight = 5;
        break;
    case Control::Play:
        fromRight = 4;
        break;
    case Control::Next:
        fromRight = 3;
        break;
    case Control::Queue:
        fromRight = 2;
        break;
    case Control::Expand:
        fromRight = 1;
        break;
    case Control::Hide:
        fromRight = 0;
        break;
    case Control::None:
        return {};
    }

    // Hover controls live in the pill's bottom band. While the card is
    // morphing open that band is still the bottom of the window, so the
    // controls stay under the pointer instead of jumping upward.
    const qreal right =
        pill.right() - kControlRightPadding - fromRight * (kControlSize + kControlGap);
    const qreal bottomBandCenterY = pill.bottom() - kHeight / 2.0;
    return {right - kControlSize, bottomBandCenterY - kControlSize / 2.0, kControlSize,
            kControlSize};
}

MiniPlayerWindow::Control MiniPlayerWindow::controlAt(const QPointF &point) const {
    if (m_hoverProgress < 0.65 || m_cardProgress > 0.35) {
        return Control::None;
    }
    for (const Control control : {Control::Previous, Control::Play, Control::Next, Control::Queue,
                                  Control::Expand, Control::Hide}) {
        if (controlRect(control).contains(point)) {
            return control;
        }
    }
    return Control::None;
}

QList<QRect> MiniPlayerWindow::availableScreens() const {
    QList<QRect> screens;
    for (QScreen *screen : QGuiApplication::screens()) {
        screens.push_back(screen->availableGeometry());
    }
    return screens;
}

QRect MiniPlayerWindow::collapsedRect() const {
    const int x =
        m_anchorSide == MiniPlayerAnchorSide::Left ? m_anchorLeft : m_anchorRight - kCollapsedWidth;
    return {x, m_anchorBottom - kHeight, kCollapsedWidth, kHeight};
}

QRect MiniPlayerWindow::hoverRect() const {
    const QRect collapsed = collapsedRect();
    return miniPlayerExpandedRect(collapsed, QSize(kExpandedWidth, kHeight), availableForPill(),
                                  m_anchorSide);
}

QRectF MiniPlayerWindow::expandedContentRect() const {
    const QSize card = miniPlayerCardSize();

    // Content sticks to the anchored edge and the bottom while the window
    // morphs, so a right-side pill visibly grows leftward and upward.
    const qreal x = m_anchorSide == MiniPlayerAnchorSide::Left ? 0.0 : width() - card.width();
    const qreal y = height() - card.height();
    return {x, y, qreal(card.width()), qreal(card.height())};
}

void MiniPlayerWindow::setAnchorFromGeometry() {
    const QRect current = geometry();
    m_anchorSide = miniPlayerAnchorSide(current, availableForPill());
    m_anchorLeft = current.left();
    m_anchorRight = current.right() + 1;
    m_anchorBottom = current.bottom() + 1;
}

void MiniPlayerWindow::layoutLongPressSwitch() {
    const bool showSwitch = m_cardOpen && m_cardProgress > 0.65 && !m_dragging;
    m_longPressSwitch->setVisible(showSwitch);
    if (!showSwitch) {
        return;
    }

    const QRectF row = m_expandedView.longPressRect(expandedContentRect());
    const QSize hint = m_longPressSwitch->sizeHint();
    const int switchWidth = std::min<int>(static_cast<int>(row.width()), hint.width());
    const int switchHeight = hint.height();
    m_longPressSwitch->setGeometry(
        QRect(QPoint(static_cast<int>(row.center().x() - switchWidth / 2.0),
                     static_cast<int>(row.center().y() - switchHeight / 2.0)),
              QSize(switchWidth, switchHeight)));
    m_longPressSwitch->raise();
}

void MiniPlayerWindow::applyMorph(qreal progress) {
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    m_hoverProgress = m_morphFromHover + (m_morphToHover - m_morphFromHover) * clamped;
    m_cardProgress = m_morphFromCard + (m_morphToCard - m_morphFromCard) * clamped;

    if (!m_dragging) {
        setGeometry(miniPlayerMorphRect(m_morphFrom, m_morphTo, clamped));
    } else {
        // While dragging, the morph only drives the size. Position stays
        // attached to the collapsed pill's landing spot, on the anchored
        // edge, so the window visibly shrinks under the pointer.
        const QSize size = miniPlayerMorphRect(m_morphFrom, m_morphTo, clamped).size();
        const int wantedX = m_anchorSide == MiniPlayerAnchorSide::Left
                                ? m_dragPillTopLeft.x()
                                : m_dragPillTopLeft.x() + kCollapsedWidth - size.width();
        const int wantedY = m_dragPillTopLeft.y() + kHeight - size.height();
        setGeometry(wantedX, wantedY, size.width(), size.height());
    }
    layoutLongPressSwitch();
    update();
}

void MiniPlayerWindow::animateMorph(const QRect &to, qreal hoverProgress, qreal cardProgress,
                                    int durationMs) {
    m_morphAnimation->stop();
    m_morphFrom = geometry();
    m_morphTo = to;
    m_morphFromHover = m_hoverProgress;
    m_morphToHover = hoverProgress;
    m_morphFromCard = m_cardProgress;
    m_morphToCard = cardProgress;

    const qreal distance = std::max(std::abs(m_morphToHover - m_morphFromHover),
                                    std::abs(m_morphToCard - m_morphFromCard));
    if (distance <= 0.001 && m_morphFrom == m_morphTo) {
        applyMorph(1.0);
        return;
    }

    m_morphAnimation->setEasingCurve(easingCurve(
        cardProgress > m_cardProgress || hoverProgress > m_hoverProgress ? Easing::EaseOut
                                                                         : Easing::Ease));
    m_morphAnimation->setDuration(
        std::max(60, static_cast<int>(std::lround(durationMs * std::max(distance, 0.35)))));
    m_morphAnimation->setStartValue(0.0);
    m_morphAnimation->setEndValue(1.0);
    m_morphAnimation->start();
}

void MiniPlayerWindow::setHoverExpanded(bool expanded) {
    if (m_cardOpen || m_dragging) {
        return;
    }

    if (expanded) {
        // Decide the side before growing and stick with it for this
        // expansion, so a pill near the middle cannot flip mid-animation.
        setAnchorFromGeometry();
        animateMorph(hoverRect(), 1.0, 0.0, 220);
    } else {
        animateMorph(collapsedRect(), 0.0, 0.0, 190);
    }
}

void MiniPlayerWindow::placeInitially() {
    const QList<QRect> screens = availableScreens();
    if (screens.isEmpty()) {
        return;
    }

    const PanelConfig panel = m_config.panel();
    const QSize collapsedSize(kCollapsedWidth, kHeight);
    if (panel.miniPlayerX && panel.miniPlayerY) {
        // Stored position is the collapsed pill's top-left. The expanded
        // size never writes itself into the stored spot.
        move(miniPlayerClampedPosition(QPoint(*panel.miniPlayerX, *panel.miniPlayerY),
                                       collapsedSize, screens));
    } else {
        QRect primary = screens.first();
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            primary = screen->availableGeometry();
        }
        move(miniPlayerDefaultPosition(primary, collapsedSize));
    }

    resize(collapsedSize);
    setAnchorFromGeometry();
    m_placed = true;
}

void MiniPlayerWindow::setMainWindowPresence(MainWindowPresence presence) {
    if (m_mainWindow == presence) {
        return;
    }
    m_mainWindow = presence;
    refreshVisibility();
}

void MiniPlayerWindow::refreshVisibility() {
    // The one visibility decision. Toggle changes, target changes and main
    // window state changes all land here, so they cannot disagree.
    const bool shouldShow =
        miniPlayerShouldShow(m_config.panel().miniPlayer,
                             m_player.target().kind != PlaybackTarget::Kind::None, m_mainWindow);
    if (shouldShow) {
        if (!m_placed) {
            placeInitially();
        }
        if (!isVisible()) {
            show();
        }
    } else {
        closeQueuePanel(false);
        closeCard(false);
        hide();
    }
}

QRect MiniPlayerWindow::availableForPill() const {
    const QList<QRect> screens = availableScreens();
    for (const QRect &screen : screens) {
        if (screen.contains(geometry().center())) {
            return screen;
        }
    }
    return screens.isEmpty() ? geometry() : screens.first();
}

void MiniPlayerWindow::toggleQueuePanel() {
    if (m_panel->isOpen()) {
        closeQueuePanel();
        return;
    }

    PlaybackQueue queue = m_player.nowPlayingQueue();
    if (queue.songs.empty()) {
        return;
    }

    m_hoverTimer->stop();
    if (!m_cardOpen) {
        setHoverExpanded(true);
    }
    m_panel->showQueue(std::move(queue), geometry(), availableForPill());
    updateToolTip();
    update();
}

void MiniPlayerWindow::closeQueuePanel(bool animated) {
    if (m_panel->isOpen() || m_panel->isVisible()) {
        m_panel->hideQueue(animated);
        updateToolTip();
        update();
    }
}

MiniPlayerCardState MiniPlayerWindow::cardState() const {
    const PlaybackTarget &target = m_player.target();
    MiniPlayerCardState state;
    state.title = toQString(target.name);
    if (state.title.trimmed().isEmpty() || state.title == QStringLiteral("Untitled")) {
        state.title = tr("Untitled");
    }
    state.author = toQString(target.author).trimmed();
    if (state.author.isEmpty() || state.author == QStringLiteral("Unknown")) {
        state.author = tr("Unknown");
    }
    state.playing = m_player.isPlaying();
    state.localTarget = target.kind == PlaybackTarget::Kind::Local;
    state.positionSeconds = m_player.position();
    state.totalSeconds = target.totalSeconds;
    state.loopMode = m_player.loopMode();
    state.longPressMode = m_config.panel().longPressMode;
    state.speed = ConfigService::safeSpeed(m_config.panel());
    const double delay = m_config.panel().delayNext;
    state.delaySeconds = static_cast<int>(std::clamp(std::isfinite(delay) ? delay : 1.0, 0.0, 5.0));
    return state;
}

void MiniPlayerWindow::refreshCard() {
    const MiniPlayerCardState state = cardState();
    m_expandedView.setState(state);
    m_longPressSwitch->setCheckedSilently(state.longPressMode);
    if (m_cardOpen) {
        update();
    }
}

void MiniPlayerWindow::toggleCard() {
    if (m_cardOpen) {
        closeCard();
        return;
    }

    closeQueuePanel();
    m_hoverTimer->stop();
    refreshCard();

    // Anchor from the pill as it stands now. On the right half the right
    // edge stays fixed and the window grows leftward and upward; on the
    // left half it grows rightward and upward.
    setAnchorFromGeometry();
    m_cardOpen = true;
    const QRect target =
        miniPlayerExpandedRect(geometry(), miniPlayerCardSize(), availableForPill(), m_anchorSide);
    animateMorph(target, 1.0, 1.0, 190);
    updateToolTip();
    update();
}

void MiniPlayerWindow::closeCard(bool animated) {
    if (!m_cardOpen && m_cardProgress <= 0.001) {
        layoutLongPressSwitch();
        return;
    }

    m_cardOpen = false;
    m_expandedView.clearInteraction();
    layoutLongPressSwitch();

    if (!animated) {
        m_morphAnimation->stop();
        m_hoverProgress = 0.0;
        m_cardProgress = 0.0;
        setGeometry(collapsedRect());
        updateToolTip();
        update();
        return;
    }

    // Collapse toward the same anchored edge. If the cursor is still on
    // the pill, land on the hover row; otherwise shrink all the way down.
    const bool cursorInside = geometry().contains(QCursor::pos());
    if (cursorInside) {
        animateMorph(hoverRect(), 1.0, 0.0, 150);
    } else {
        animateMorph(collapsedRect(), 0.0, 0.0, 170);
    }
    updateToolTip();
    update();
}

void MiniPlayerWindow::handleExpandedAction(const MiniPlayerExpandedView::Action &action) {
    using Kind = MiniPlayerExpandedView::Action::Kind;

    switch (action.kind) {
    case Kind::Collapse:
        closeCard();
        scheduleHoverCheck();
        break;
    case Kind::ToggleQueue:
        toggleQueuePanel();
        break;
    case Kind::Previous:
        m_player.previous();
        break;
    case Kind::TogglePlay:
        m_player.togglePlay();
        break;
    case Kind::Next:
        m_player.next();
        break;
    case Kind::CycleLoop:
        m_player.cycleLoopMode();
        break;
    case Kind::Seek:
        m_player.seek(action.seconds);
        break;
    case Kind::SpeedCommitted: {
        OrderedJson partial = OrderedJson::object();
        partial["speed"] = jsonNumber(action.speed);
        m_config.updatePanel(partial);
        break;
    }
    case Kind::DelayCommitted: {
        // Same key and whole-second value the main window footer writes.
        OrderedJson partial = OrderedJson::object();
        partial["delayNext"] = action.seconds;
        m_config.updatePanel(partial);
        break;
    }
    case Kind::None:
        break;
    }
    refreshCard();
    updateToolTip();
    update();
}

void MiniPlayerWindow::scheduleHoverCheck() {
    m_hoverTimer->start();
}

void MiniPlayerWindow::refreshTarget() {
    refreshProgress(false);
    refreshCard();
    updateToolTip();
    update();
}

void MiniPlayerWindow::refreshProgress(bool animated) {
    const qreal wanted = miniPlayerProgress(m_player.position(), m_player.target().totalSeconds);
    m_progressAnimation->stop();

    // A new song or a seek backwards snaps instead of animating: easing a
    // reset from the old song's position down to zero was real right-to-left
    // motion, which read as reversed progress.
    if (!animated || wanted < m_progress || std::abs(wanted - m_progress) < 0.001) {
        m_progress = wanted;
        update();
        return;
    }

    // PlayerController reports whole seconds, exactly as the main progress
    // slider receives them. Ease only to that reported value; never predict
    // ahead, because instrument/focus pauses can hold the real position.
    m_progressAnimation->setStartValue(m_progress);
    m_progressAnimation->setEndValue(wanted);
    m_progressAnimation->start();
}

void MiniPlayerWindow::persistPosition() {
    // Persist the collapsed pill, never the expanded card. Reopening the
    // app therefore puts the pill back on the same side and spot, and the
    // expanded size cannot corrupt the stored position.
    const QPoint clamped = miniPlayerClampedPosition(
        m_dragPillTopLeft, QSize(kCollapsedWidth, kHeight), availableScreens());
    m_dragPillTopLeft = clamped;
    m_anchorLeft = clamped.x();
    m_anchorRight = clamped.x() + kCollapsedWidth;
    m_anchorBottom = clamped.y() + kHeight;
    m_anchorSide =
        miniPlayerAnchorSide(QRect(clamped, QSize(kCollapsedWidth, kHeight)), availableForPill());

    OrderedJson partial = OrderedJson::object();
    partial["miniPlayerX"] = clamped.x();
    partial["miniPlayerY"] = clamped.y();
    m_config.updatePanel(partial);
}

void MiniPlayerWindow::updateToolTip() {
    if (m_cardOpen && m_cardProgress > 0.65) {
        switch (m_expandedView.hoveredControl()) {
        case MiniPlayerExpandedView::Control::Collapse:
            setToolTip(tr("Collapse mini player"));
            return;
        case MiniPlayerExpandedView::Control::Queue:
            setToolTip(m_panel->isOpen() ? tr("Hide playlist") : tr("Show playlist"));
            return;
        case MiniPlayerExpandedView::Control::ResetSpeed:
            setToolTip(tr("Reset speed"));
            return;
        case MiniPlayerExpandedView::Control::Previous:
            setToolTip(tr("Previous song"));
            return;
        case MiniPlayerExpandedView::Control::Play:
            setToolTip(m_player.isPlaying() ? tr("Pause") : tr("Play"));
            return;
        case MiniPlayerExpandedView::Control::Next:
            setToolTip(tr("Next song"));
            return;
        default:
            break;
        }
    }

    switch (m_hovered) {
    case Control::Previous:
        setToolTip(tr("Previous song"));
        break;
    case Control::Play:
        setToolTip(m_player.isPlaying() ? tr("Pause") : tr("Play"));
        break;
    case Control::Next:
        setToolTip(tr("Next song"));
        break;
    case Control::Queue:
        setToolTip(m_panel->isOpen() ? tr("Hide playlist") : tr("Show playlist"));
        break;
    case Control::Expand:
        setToolTip(m_cardOpen ? tr("Collapse mini player") : tr("Expand mini player"));
        break;
    case Control::Hide:
        setToolTip(tr("Hide mini player"));
        break;
    case Control::None:
        setToolTip({});
        break;
    }
}

void MiniPlayerWindow::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    // Qt's flags are not enough on their own for every Windows shell path.
    // Reassert WS_EX_NOACTIVATE + topmost after the native window exists.
    applyNonActivatingTopmost(this);
}

void MiniPlayerWindow::enterEvent(QEnterEvent *event) {
    QWidget::enterEvent(event);
    m_hoverTimer->stop();
    if (!m_cardOpen && !m_dragging) {
        setHoverExpanded(true);
    }
}

void MiniPlayerWindow::leaveEvent(QEvent *event) {
    QWidget::leaveEvent(event);
    m_hovered = Control::None;
    updateToolTip();
    if (m_panel->isOpen() || m_cardOpen) {
        scheduleHoverCheck();
    } else if (!m_dragging) {
        setHoverExpanded(false);
    }
    update();
}

void MiniPlayerWindow::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }

    const QPointF point = event->position();
    m_pressGlobal = event->globalPosition().toPoint();
    m_dragging = false;

    if (m_cardOpen && m_cardProgress > 0.65 &&
        m_expandedView.mousePress(point, expandedContentRect())) {
        m_expandedPressed = true;
        m_pressed = Control::None;
        m_maybeDrag = false;
        update();
        event->accept();
        return;
    }

    m_pressed = controlAt(point);
    m_dragOffset = m_pressGlobal - pos();
    m_maybeDrag = m_pressed == Control::None;
    update();
    event->accept();
}

void MiniPlayerWindow::mouseDoubleClickEvent(QMouseEvent *event) {
    const QPointF point = event->position();
    const bool onExpandedControl =
        m_cardOpen && m_cardProgress > 0.65 &&
        m_expandedView.hoveredControl() != MiniPlayerExpandedView::Control::None;
    if (event->button() != Qt::LeftButton || onExpandedControl ||
        !miniPlayerDoubleClickRestores(controlAt(point))) {
        // Buttons stay buttons. Qt already delivered the first click of
        // the pair through press and release, so the control did its job;
        // the double-click itself adds nothing there.
        QWidget::mouseDoubleClickEvent(event);
        return;
    }

    // Qt sends this instead of a second press, and the first release
    // already cleared the drag state, so a drag can never be mid-flight
    // here. Clear it anyway before asking for the restore: the pill is
    // about to hide itself, and it must not come back thinking the mouse
    // is still holding it.
    m_dragging = false;
    m_maybeDrag = false;
    m_pressed = Control::None;
    unsetCursor();
    emit restoreRequested();
    event->accept();
}

void MiniPlayerWindow::mouseMoveEvent(QMouseEvent *event) {
    const QPoint global = event->globalPosition().toPoint();

    if (m_expandedView.isInteracting()) {
        m_expandedView.mouseMove(event->position(), expandedContentRect());
        update();
        return;
    }

    if (m_maybeDrag && (global - m_pressGlobal).manhattanLength() >= 4) {
        const MiniPlayerDragOutcome outcome =
            miniPlayerDragOutcome(m_cardOpen, m_hoverProgress > 0.65, true);
        m_dragging = true;
        m_reexpandAfterDrag = outcome.reexpandAfterDrag;
        m_hoverAfterDrag = outcome.hoverAfterDrag;
        closeQueuePanel(false);

        // Moving always shrinks the pill first. The expanded state is
        // remembered, not kept on screen, and only returns on release.
        m_cardOpen = false;
        m_expandedView.clearInteraction();
        layoutLongPressSwitch();

        const qreal grabRatio =
            width() > 0 ? std::clamp(qreal(m_pressGlobal.x() - x()) / width(), 0.0, 1.0) : 0.5;
        m_dragOffset =
            QPoint(static_cast<int>(std::lround(grabRatio * kCollapsedWidth)), kHeight / 2);
        m_dragPillTopLeft = global - m_dragOffset;

        animateMorph(QRect(m_dragPillTopLeft, QSize(kCollapsedWidth, kHeight)), 0.0, 0.0, 130);
    }

    if (m_dragging) {
        m_dragPillTopLeft = miniPlayerClampedPosition(
            global - m_dragOffset, QSize(kCollapsedWidth, kHeight), availableScreens());

        // Size comes from the shrink morph; position keeps the anchored
        // edge and bottom attached to where the collapsed pill will land.
        const int currentWidth = std::max(kCollapsedWidth, width());
        const int currentHeight = std::max(kHeight, height());
        const int wantedX = m_anchorSide == MiniPlayerAnchorSide::Left
                                ? m_dragPillTopLeft.x()
                                : m_dragPillTopLeft.x() + kCollapsedWidth - currentWidth;
        const int wantedY = m_dragPillTopLeft.y() + kHeight - currentHeight;
        setGeometry(wantedX, wantedY, currentWidth, currentHeight);
        setCursor(Qt::ClosedHandCursor);
        return;
    }

    if (m_cardOpen && m_cardProgress > 0.65) {
        m_expandedView.mouseMove(event->position(), expandedContentRect());
        const auto hovered = m_expandedView.hoveredControl();
        setCursor(hovered == MiniPlayerExpandedView::Control::None ? Qt::OpenHandCursor
                                                                   : Qt::PointingHandCursor);
        updateToolTip();
        update();
        return;
    }

    const Control hovered = controlAt(event->position());
    if (hovered != m_hovered) {
        m_hovered = hovered;
        updateToolTip();
        update();
    }
    setCursor(hovered == Control::None ? Qt::OpenHandCursor : Qt::PointingHandCursor);
}

void MiniPlayerWindow::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }

    if (m_expandedPressed || m_expandedView.isInteracting()) {
        m_expandedPressed = false;
        handleExpandedAction(m_expandedView.mouseRelease(event->position(), expandedContentRect()));
        event->accept();
        return;
    }

    const bool wasDragging = m_dragging;
    const Control released = controlAt(event->position());
    m_dragging = false;
    m_maybeDrag = false;
    unsetCursor();

    if (wasDragging) {
        persistPosition();

        if (m_reexpandAfterDrag) {
            // Release is the moment it grows again, in the direction of
            // whichever side it landed on.
            m_reexpandAfterDrag = false;
            m_hoverAfterDrag = false;
            setGeometry(collapsedRect());
            m_hoverProgress = 0.0;
            m_cardProgress = 0.0;
            toggleCard();
        } else if (m_hoverAfterDrag && rect().contains(event->position().toPoint())) {
            m_hoverAfterDrag = false;
            setGeometry(collapsedRect());
            m_hoverProgress = 0.0;
            m_cardProgress = 0.0;
            setHoverExpanded(true);
        } else {
            m_hoverAfterDrag = false;
            animateMorph(collapsedRect(), 0.0, 0.0, 130);
        }
    } else if (m_pressed != Control::None && released == m_pressed) {
        const bool local = m_player.target().kind == PlaybackTarget::Kind::Local;
        switch (miniPlayerControlAction(m_pressed, local)) {
        case MiniPlayerAction::Previous:
            m_player.previous();
            break;
        case MiniPlayerAction::TogglePlay:
            m_player.togglePlay();
            break;
        case MiniPlayerAction::Next:
            m_player.next();
            break;
        case MiniPlayerAction::ToggleQueue:
            toggleQueuePanel();
            break;
        case MiniPlayerAction::ToggleCard:
            toggleCard();
            break;
        case MiniPlayerAction::Hide: {
            OrderedJson partial = OrderedJson::object();
            partial["miniPlayer"] = false;
            m_config.updatePanel(partial);
            break;
        }
        case MiniPlayerAction::None:
            break;
        }
    }

    m_pressed = Control::None;
    update();
    event->accept();
}

void MiniPlayerWindow::paintEvent(QPaintEvent *) {
    const Theme &theme = currentTheme();
    const PlaybackTarget &target = m_player.target();
    QPainter painter(this);
    preparePainter(painter);

    const QRectF body = pillRect();
    const qreal radius = 21.0 + (16.0 - 21.0) * m_cardProgress;
    painter.fillPath(roundedPath(body, radius), withAlpha(theme.popoverFill, 0.97));
    painter.setPen(QPen(theme.popoverBorder, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(roundedPath(body.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5));

    // Expanded content fades in as the same window grows. It is anchored
    // to the bottom and to the side the pill started on, so the growth
    // direction is visible rather than a teleport to the final geometry.
    if (m_cardProgress > 0.01) {
        const qreal reveal = std::clamp((m_cardProgress - 0.20) / 0.80, 0.0, 1.0);
        m_expandedView.paint(painter, expandedContentRect(), reveal);
    }

    const qreal pillOpacity = std::clamp(1.0 - m_cardProgress / 0.45, 0.0, 1.0);
    if (pillOpacity > 0.01) {
        painter.save();
        painter.setOpacity(pillOpacity);
        painter.translate(0.0, height() - kHeight);

        const QRectF pill(1.0, 1.0, width() - 2.0, kHeight - 2.0);
        const QRectF cover = miniPlayerCoverRect(pill);
        const qreal coverRadius = kCoverSize / 2.0;
        painter.save();
        painter.setClipPath(roundedPath(cover, coverRadius));
        QLinearGradient gradient(cover.topLeft(), cover.bottomRight());
        gradient.setColorAt(0.0, blend(theme.cardFill, theme.hoverColor, 0.28));
        gradient.setColorAt(1.0, blend(theme.cardFill, theme.cardSelectedTint, 0.42));
        painter.fillRect(cover, gradient);
        painter.drawPixmap(
            QPointF(cover.center().x() - kCoverGlyph / 2.0, cover.center().y() - kCoverGlyph / 2.0),
            IconCache::pixmap(QStringLiteral("auto-piano"), kCoverGlyph, theme.hoverColor,
                              devicePixelRatioF()));
        painter.restore();
        painter.setPen(QPen(withAlpha(theme.fontColor, 0.12), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(roundedPath(cover.adjusted(0.5, 0.5, -0.5, -0.5), coverRadius - 0.5));

        const qreal textLeft = miniPlayerTextLeft(pill);
        const qreal controlsLeft = controlRect(Control::Previous).left();
        const qreal textRight =
            pill.right() - kTextRightPadding +
            (controlsLeft - kTextControlGap - (pill.right() - kTextRightPadding)) * m_hoverProgress;
        const qreal textWidth = std::max(24.0, textRight - textLeft);
        const QFont titleFont = FontLoader::font(kTitleFontSize, QFont::DemiBold);
        const QFont authorFont = FontLoader::font(kAuthorFontSize, QFont::Normal);

        painter.setFont(titleFont);
        painter.setPen(theme.fontColor);
        painter.drawText(
            QRectF(textLeft, pill.top() + kTitleTop, textWidth, kTitleHeight),
            Qt::AlignLeft | Qt::AlignVCenter,
            QFontMetricsF(titleFont).elidedText(toQString(target.name), Qt::ElideRight, textWidth));

        QString author = toQString(target.author).trimmed();
        if (author.isEmpty() || author == QStringLiteral("Unknown")) {
            author = tr("Unknown");
        }
        painter.setFont(authorFont);
        painter.setPen(withAlpha(theme.fontColor, 0.68));
        painter.drawText(QRectF(textLeft, pill.top() + kAuthorTop, textWidth, kAuthorHeight),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QFontMetricsF(authorFont).elidedText(author, Qt::ElideRight, textWidth));

        const qreal reveal = std::clamp((m_hoverProgress - 0.35) / 0.65, 0.0, 1.0);
        if (reveal > 0.0) {
            painter.save();
            painter.setOpacity(pillOpacity * reveal);
            const bool local = target.kind == PlaybackTarget::Kind::Local;
            const struct {
                Control control;
                QString icon;
                bool enabled;
                int glyph;
            } controls[] = {
                {Control::Previous, QStringLiteral("skip-start-fill"), local, kSkipGlyph},
                {Control::Play,
                 m_player.isPlaying() ? QStringLiteral("pause-fill") : QStringLiteral("play-fill"),
                 true, kPlayGlyph},
                {Control::Next, QStringLiteral("skip-end-fill"), local, kSkipGlyph},
                {Control::Queue, QStringLiteral("music-note-list"), true, kQueueGlyph},
                {Control::Expand, QStringLiteral("chevron-up"), true, kExpandGlyph},
                {Control::Hide, QStringLiteral("x-lg"), true, kHideGlyph},
            };

            for (const auto &item : controls) {
                QRectF rect = controlRect(item.control);
                rect.translate(0.0, -(height() - kHeight));
                const bool play = item.control == Control::Play;
                const bool hovered = item.control == m_hovered;
                const bool pressed = item.control == m_pressed;
                const bool active = (item.control == Control::Queue && m_panel->isOpen()) ||
                                    (item.control == Control::Expand && m_cardOpen);

                if (play || hovered || pressed || active) {
                    QColor fill = play ? theme.hoverColor : withAlpha(theme.hoverColor, 0.14);
                    if (hovered && play) {
                        fill = blend(fill, theme.fontColor, 0.10);
                    }
                    if (pressed) {
                        fill = play ? blend(theme.hoverColor, theme.fontColor, 0.22)
                                    : withAlpha(theme.hoverColor, 0.26);
                    }
                    painter.fillPath(roundedPath(rect, kControlRadius), fill);
                }

                // Arrows and the other controls use the theme foreground.
                // The expand chevron was invisible before because its SVG
                // file did not exist, not because of the tint.
                QColor ink = play ? (theme.hoverColor.lightnessF() > 0.62 ? theme.accent.black
                                                                          : theme.accent.white)
                                  : theme.fontColor;
                if (!item.enabled) {
                    ink = withAlpha(ink, 0.32);
                }
                painter.drawPixmap(
                    QPointF(rect.center().x() - item.glyph / 2.0,
                            rect.center().y() - item.glyph / 2.0),
                    IconCache::pixmap(item.icon, item.glyph, ink, devicePixelRatioF()));
            }
            painter.restore();
        }
        painter.restore();
    }

    if (m_cardProgress < 0.99) {
        // The progress is the bottom border itself while the pill is in
        // pill form. Once expanded, the seek bar inside takes over.
        const QRectF border = body.adjusted(kBorderWidth / 2.0, kBorderWidth / 2.0,
                                            -kBorderWidth / 2.0, -kBorderWidth / 2.0);
        QRectF bottomBand(border.left(), body.bottom() - kHeight + 1.0, border.width(),
                          kHeight - 2.0);
        bottomBand = bottomBand.adjusted(kBorderWidth / 2.0, kBorderWidth / 2.0,
                                         -kBorderWidth / 2.0, -kBorderWidth / 2.0);

        painter.save();
        painter.setOpacity(pillOpacity);
        QPen track(withAlpha(theme.fontColor, 0.16), kBorderWidth, Qt::SolidLine, Qt::RoundCap,
                   Qt::RoundJoin);
        painter.setPen(track);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(bottomBorderPath(bottomBand, 1.0));
        if (m_progress > 0.0) {
            QPen played(theme.hoverColor, kBorderWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            painter.setPen(played);
            painter.drawPath(bottomBorderPath(bottomBand, m_progress));
        }
        painter.restore();
    }
}

}  // namespace sky
