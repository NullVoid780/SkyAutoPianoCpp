#include "ui/main_window/mini_player_card.hpp"

#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>

#include <algorithm>
#include <cmath>

#include "core/string_utils.hpp"
#include "core/time_utils.hpp"
#include "core/translator.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

// Compact like the reference player: one 352 px column, tight rows, and
// no empty transport band. The rows are header 42, seek 24, times 14,
// transport 42, loop/long-press 32 and speed 34, with 10 px at the top,
// 12 px at the bottom and only small gaps between them.
constexpr int kCardWidth = 352;
constexpr int kCardHeight = 236;
constexpr qreal kPadding = 14.0;

constexpr qreal kHeaderTop = 10.0;
constexpr qreal kHeaderHeight = 42.0;
constexpr qreal kBadgeSize = 38.0;
constexpr qreal kBadgeGlyph = 21.0;
constexpr qreal kHeaderButtonSize = 30.0;

constexpr qreal kSeekTop = 58.0;
constexpr qreal kSeekHitHeight = 24.0;
constexpr qreal kTimeTop = 82.0;
constexpr qreal kTimeHeight = 14.0;

constexpr qreal kTransportTop = 100.0;
constexpr qreal kSkipSize = 36.0;
constexpr qreal kPlaySize = 42.0;
constexpr qreal kTransportGap = 12.0;

constexpr qreal kOptionsTop = 148.0;
constexpr qreal kOptionsHeight = 32.0;
constexpr qreal kLoopWidth = 124.0;
constexpr qreal kOptionsGap = 8.0;

constexpr qreal kSpeedTop = 186.0;
constexpr qreal kSpeedHeight = 34.0;
constexpr qreal kSpeedLabelWidth = 42.0;
constexpr qreal kSpeedValueWidth = 52.0;
constexpr qreal kResetSize = 30.0;

// The same range and step the main window's speed field uses, so the
// slider and the field always agree on what a value means.
constexpr double kMinSpeed = 0.1;
constexpr double kMaxSpeed = 5.0;

QString loopLabel(LoopMode mode) {
    switch (mode) {
    case LoopMode::All:
        return tr("Auto-next");
    case LoopMode::One:
        return tr("Repeat 1");
    case LoopMode::Shuffle:
        return tr("Shuffle");
    case LoopMode::Off:
    default:
        return tr("Off");
    }
}

QString loopIcon(LoopMode mode) {
    switch (mode) {
    case LoopMode::One:
        return QStringLiteral("loop-one");
    case LoopMode::Shuffle:
        return QStringLiteral("shuffle");
    case LoopMode::All:
    case LoopMode::Off:
    default:
        return QStringLiteral("loop");
    }
}

void paintSlider(QPainter &painter, const QRectF &hitRect, qreal fraction, const Theme &theme) {
    const qreal clamped = std::clamp(fraction, 0.0, 1.0);
    const qreal centerY = hitRect.center().y();
    const QRectF track(hitRect.left(), centerY - 2.0, hitRect.width(), 4.0);
    const QRectF played(track.left(), track.top(), track.width() * clamped, track.height());

    painter.fillPath(roundedPath(track, 2.0), withAlpha(theme.fontColor, 0.16));
    if (played.width() > 0.0) {
        painter.fillPath(roundedPath(played, 2.0), theme.hoverColor);
    }

    const QPointF handle(track.left() + track.width() * clamped, centerY);
    painter.setPen(QPen(withAlpha(theme.fontColor, 0.18), 1.0));
    painter.setBrush(theme.popoverFill);
    painter.drawEllipse(handle, 6.5, 6.5);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme.hoverColor);
    painter.drawEllipse(handle, 2.75, 2.75);
}

void paintIconButton(QPainter &painter, const QRectF &rect, const QString &icon, int glyph,
                     const QColor &ink, bool hovered, bool pressed, const Theme &theme,
                     qreal devicePixelRatio) {
    if (hovered || pressed) {
        painter.fillPath(roundedPath(rect, 8.0),
                         withAlpha(theme.hoverColor, pressed ? 0.26 : 0.14));
    }

    painter.drawPixmap(QPointF(rect.center().x() - glyph / 2.0, rect.center().y() - glyph / 2.0),
                       IconCache::pixmap(icon, glyph, ink, devicePixelRatio));
}

}  // namespace

QSize miniPlayerCardSize() {
    return {kCardWidth, kCardHeight};
}

qreal miniPlayerSeekFraction(qreal x, qreal trackLeft, qreal trackWidth) {
    if (trackWidth <= 0.0) {
        return 0.0;
    }
    return std::clamp((x - trackLeft) / trackWidth, 0.0, 1.0);
}

int miniPlayerSeekSeconds(qreal fraction, int totalSeconds) {
    if (totalSeconds <= 0) {
        return 0;
    }
    const qreal clamped = std::clamp(fraction, 0.0, 1.0);
    return static_cast<int>(std::lround(clamped * totalSeconds));
}

double miniPlayerSpeedFromFraction(qreal fraction) {
    const qreal clamped = std::clamp(fraction, 0.0, 1.0);
    const double raw = kMinSpeed + clamped * (kMaxSpeed - kMinSpeed);

    // One decimal, matching the main window's speed field.
    return std::floor(raw * 10.0 + 0.5) / 10.0;
}

qreal miniPlayerSpeedFraction(double speed) {
    const double clamped = std::clamp(std::isfinite(speed) ? speed : 1.0, kMinSpeed, kMaxSpeed);
    return (clamped - kMinSpeed) / (kMaxSpeed - kMinSpeed);
}

void MiniPlayerExpandedView::setState(MiniPlayerCardState state) {
    m_state = std::move(state);
}

void MiniPlayerExpandedView::clearInteraction() {
    m_hovered = Control::None;
    m_pressed = Control::None;
    m_drag = Drag::None;
}

QRectF MiniPlayerExpandedView::collapseRect(const QRectF &contentRect) const {
    return {contentRect.right() - kPadding - kHeaderButtonSize,
            contentRect.top() + kHeaderTop + (kHeaderHeight - kHeaderButtonSize) / 2.0,
            kHeaderButtonSize, kHeaderButtonSize};
}

QRectF MiniPlayerExpandedView::queueRect(const QRectF &contentRect) const {
    const QRectF collapse = collapseRect(contentRect);
    return {collapse.left() - 4.0 - kHeaderButtonSize, collapse.top(), kHeaderButtonSize,
            kHeaderButtonSize};
}

QRectF MiniPlayerExpandedView::seekRect(const QRectF &contentRect) const {
    return {contentRect.left() + kPadding, contentRect.top() + kSeekTop,
            contentRect.width() - 2.0 * kPadding, kSeekHitHeight};
}

QRectF MiniPlayerExpandedView::transportRect(Control control, const QRectF &contentRect) const {
    const qreal centerX = contentRect.center().x();
    const qreal centerY = contentRect.top() + kTransportTop + kPlaySize / 2.0;

    switch (control) {
    case Control::Previous:
        return {centerX - kPlaySize / 2.0 - kTransportGap - kSkipSize, centerY - kSkipSize / 2.0,
                kSkipSize, kSkipSize};
    case Control::Play:
        return {centerX - kPlaySize / 2.0, contentRect.top() + kTransportTop, kPlaySize, kPlaySize};
    case Control::Next:
        return {centerX + kPlaySize / 2.0 + kTransportGap, centerY - kSkipSize / 2.0, kSkipSize,
                kSkipSize};
    default:
        return {};
    }
}

QRectF MiniPlayerExpandedView::loopRect(const QRectF &contentRect) const {
    return {contentRect.left() + kPadding, contentRect.top() + kOptionsTop, kLoopWidth,
            kOptionsHeight};
}

QRectF MiniPlayerExpandedView::longPressRect(const QRectF &contentRect) const {
    const QRectF loop = loopRect(contentRect);
    const qreal left = loop.right() + kOptionsGap;
    return {left, contentRect.top() + kOptionsTop, contentRect.right() - kPadding - left,
            kOptionsHeight};
}

QRectF MiniPlayerExpandedView::resetSpeedRect(const QRectF &contentRect) const {
    return {contentRect.right() - kPadding - kResetSize,
            contentRect.top() + kSpeedTop + (kSpeedHeight - kResetSize) / 2.0, kResetSize,
            kResetSize};
}

QRectF MiniPlayerExpandedView::speedRect(const QRectF &contentRect) const {
    const qreal left = contentRect.left() + kPadding + kSpeedLabelWidth;
    const qreal right = resetSpeedRect(contentRect).left() - 4.0 - kSpeedValueWidth;
    return {left, contentRect.top() + kSpeedTop, right - left, kSpeedHeight};
}

MiniPlayerExpandedView::Control MiniPlayerExpandedView::controlAt(const QPointF &point,
                                                                  const QRectF &contentRect) const {
    if (collapseRect(contentRect).contains(point)) {
        return Control::Collapse;
    }
    if (queueRect(contentRect).contains(point)) {
        return Control::Queue;
    }
    for (const Control control : {Control::Previous, Control::Play, Control::Next}) {
        if (transportRect(control, contentRect).contains(point)) {
            return control;
        }
    }
    if (loopRect(contentRect).contains(point)) {
        return Control::Loop;
    }
    if (resetSpeedRect(contentRect).contains(point)) {
        return Control::ResetSpeed;
    }
    if (longPressRect(contentRect).contains(point)) {
        return Control::LongPress;
    }
    return Control::None;
}

int MiniPlayerExpandedView::displayedPosition() const {
    return m_drag == Drag::Seek ? m_scrubSeconds : m_state.positionSeconds;
}

double MiniPlayerExpandedView::displayedSpeed() const {
    return m_drag == Drag::Speed ? m_dragSpeed : m_state.speed;
}

void MiniPlayerExpandedView::updateSeekDrag(const QPointF &point, const QRectF &contentRect) {
    const QRectF track = seekRect(contentRect);
    const qreal fraction = miniPlayerSeekFraction(point.x(), track.left(), track.width());
    m_scrubSeconds = miniPlayerSeekSeconds(fraction, m_state.totalSeconds);
}

void MiniPlayerExpandedView::updateSpeedDrag(const QPointF &point, const QRectF &contentRect) {
    const QRectF track = speedRect(contentRect);
    const qreal fraction = miniPlayerSeekFraction(point.x(), track.left(), track.width());
    m_dragSpeed = miniPlayerSpeedFromFraction(fraction);
}

bool MiniPlayerExpandedView::mousePress(const QPointF &point, const QRectF &contentRect) {
    if (seekRect(contentRect).contains(point) && m_state.totalSeconds > 0) {
        // The bar follows the pointer while scrubbing and only commits on
        // release, so a drag across the song is one seek, not dozens.
        m_drag = Drag::Seek;
        updateSeekDrag(point, contentRect);
        return true;
    }
    if (speedRect(contentRect).contains(point)) {
        m_drag = Drag::Speed;
        updateSpeedDrag(point, contentRect);
        return true;
    }

    m_pressed = controlAt(point, contentRect);

    // The real InlineSwitch widget sits over the long-press row and gets
    // its own mouse events, so the painted view never claims that press.
    return m_pressed != Control::None && m_pressed != Control::LongPress;
}

void MiniPlayerExpandedView::mouseMove(const QPointF &point, const QRectF &contentRect) {
    if (m_drag == Drag::Seek) {
        updateSeekDrag(point, contentRect);
        return;
    }
    if (m_drag == Drag::Speed) {
        updateSpeedDrag(point, contentRect);
        return;
    }
    m_hovered = controlAt(point, contentRect);
}

MiniPlayerExpandedView::Action MiniPlayerExpandedView::mouseRelease(const QPointF &point,
                                                                    const QRectF &contentRect) {
    if (m_drag == Drag::Seek) {
        updateSeekDrag(point, contentRect);
        m_drag = Drag::None;
        return {Action::Kind::Seek, m_scrubSeconds, 1.0};
    }
    if (m_drag == Drag::Speed) {
        updateSpeedDrag(point, contentRect);
        m_drag = Drag::None;
        return {Action::Kind::SpeedCommitted, 0, m_dragSpeed};
    }

    const Control pressed = m_pressed;
    m_pressed = Control::None;
    if (pressed == Control::None || controlAt(point, contentRect) != pressed) {
        return {};
    }

    switch (pressed) {
    case Control::Collapse:
        return {Action::Kind::Collapse, 0, 1.0};
    case Control::Queue:
        return {Action::Kind::ToggleQueue, 0, 1.0};
    case Control::Previous:
        return m_state.localTarget ? Action{Action::Kind::Previous, 0, 1.0} : Action{};
    case Control::Play:
        return {Action::Kind::TogglePlay, 0, 1.0};
    case Control::Next:
        return m_state.localTarget ? Action{Action::Kind::Next, 0, 1.0} : Action{};
    case Control::Loop:
        return {Action::Kind::CycleLoop, 0, 1.0};
    case Control::ResetSpeed:
        return {Action::Kind::SpeedCommitted, 0, 1.0};
    case Control::LongPress:
    case Control::None:
        return {};
    }
    return {};
}

void MiniPlayerExpandedView::paint(QPainter &painter, const QRectF &contentRect,
                                   qreal reveal) const {
    const Theme &theme = currentTheme();
    const qreal devicePixelRatio = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;

    painter.save();
    painter.setOpacity(std::clamp(reveal, 0.0, 1.0));
    painter.setClipRect(contentRect);

    // Header: the same auto-piano badge as the pill, title and author,
    // then playlist and collapse. Arrows use the theme foreground at a
    // readable size; the old expand slot was empty because chevron-up.svg
    // did not exist at all.
    const QRectF badge(contentRect.left() + kPadding,
                       contentRect.top() + kHeaderTop + (kHeaderHeight - kBadgeSize) / 2.0,
                       kBadgeSize, kBadgeSize);
    painter.save();
    painter.setClipPath(roundedPath(badge, kBadgeSize / 2.0));
    QLinearGradient gradient(badge.topLeft(), badge.bottomRight());
    gradient.setColorAt(0.0, blend(theme.cardFill, theme.hoverColor, 0.28));
    gradient.setColorAt(1.0, blend(theme.cardFill, theme.cardSelectedTint, 0.42));
    painter.fillRect(badge, gradient);
    painter.drawPixmap(
        QPointF(badge.center().x() - kBadgeGlyph / 2.0, badge.center().y() - kBadgeGlyph / 2.0),
        IconCache::pixmap(QStringLiteral("auto-piano"), static_cast<int>(kBadgeGlyph),
                          theme.hoverColor, devicePixelRatio));
    painter.restore();
    painter.setPen(QPen(withAlpha(theme.fontColor, 0.12), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(roundedPath(badge.adjusted(0.5, 0.5, -0.5, -0.5), kBadgeSize / 2.0 - 0.5));

    const qreal textLeft = badge.right() + 10.0;
    const qreal textWidth = queueRect(contentRect).left() - 8.0 - textLeft;
    const QFont titleFont = FontLoader::font(14, QFont::DemiBold);
    const QFont authorFont = FontLoader::font(11, QFont::Normal);
    painter.setFont(titleFont);
    painter.setPen(theme.fontColor);
    painter.drawText(QRectF(textLeft, contentRect.top() + kHeaderTop + 1.0, textWidth, 22.0),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(titleFont).elidedText(m_state.title, Qt::ElideRight, textWidth));
    painter.setFont(authorFont);
    painter.setPen(withAlpha(theme.fontColor, 0.68));
    painter.drawText(
        QRectF(textLeft, contentRect.top() + kHeaderTop + 23.0, textWidth, 17.0),
        Qt::AlignLeft | Qt::AlignVCenter,
        QFontMetricsF(authorFont).elidedText(m_state.author, Qt::ElideRight, textWidth));

    paintIconButton(painter, queueRect(contentRect), QStringLiteral("music-note-list"), 17,
                    theme.fontColor, m_hovered == Control::Queue, m_pressed == Control::Queue,
                    theme, devicePixelRatio);
    paintIconButton(painter, collapseRect(contentRect), QStringLiteral("chevron-down"), 18,
                    theme.fontColor, m_hovered == Control::Collapse, m_pressed == Control::Collapse,
                    theme, devicePixelRatio);

    // Seek bar and times. While scrubbing, the elapsed time follows the
    // pointer too, so the user sees where they are about to land.
    const int position = displayedPosition();
    const qreal seekFraction =
        m_state.totalSeconds > 0 ? qreal(position) / m_state.totalSeconds : 0.0;
    paintSlider(painter, seekRect(contentRect), seekFraction, theme);

    const QFont timeFont = FontLoader::font(10, QFont::Normal);
    painter.setFont(timeFont);
    painter.setPen(withAlpha(theme.fontColor, 0.68));
    painter.drawText(
        QRectF(contentRect.left() + kPadding, contentRect.top() + kTimeTop, 80.0, kTimeHeight),
        Qt::AlignLeft | Qt::AlignVCenter, toQString(formatClock(position)));
    painter.drawText(QRectF(contentRect.right() - kPadding - 80.0, contentRect.top() + kTimeTop,
                            80.0, kTimeHeight),
                     Qt::AlignRight | Qt::AlignVCenter,
                     toQString(formatClock(m_state.totalSeconds)));

    // Transport. Previous and next need a local queue, exactly like the
    // pill's own controls; direct Store playback dims them.
    const struct {
        Control control;
        QString icon;
        bool enabled;
        int glyph;
    } transport[] = {
        {Control::Previous, QStringLiteral("skip-start-fill"), m_state.localTarget, 18},
        {Control::Play,
         m_state.playing ? QStringLiteral("pause-fill") : QStringLiteral("play-fill"), true, 21},
        {Control::Next, QStringLiteral("skip-end-fill"), m_state.localTarget, 18},
    };
    for (const auto &item : transport) {
        const QRectF rect = transportRect(item.control, contentRect);
        const bool play = item.control == Control::Play;
        const bool hovered = item.control == m_hovered;
        const bool pressed = item.control == m_pressed;

        if (play) {
            QColor fill = theme.hoverColor;
            if (hovered) {
                fill = blend(fill, theme.fontColor, 0.10);
            }
            if (pressed) {
                fill = blend(theme.hoverColor, theme.fontColor, 0.22);
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawEllipse(rect);
        } else if (hovered || pressed) {
            painter.fillPath(roundedPath(rect, 10.0),
                             withAlpha(theme.hoverColor, pressed ? 0.26 : 0.14));
        }

        QColor ink =
            play ? (theme.hoverColor.lightnessF() > 0.62 ? theme.accent.black : theme.accent.white)
                 : theme.fontColor;
        if (!item.enabled) {
            ink = withAlpha(ink, 0.32);
        }
        painter.drawPixmap(
            QPointF(rect.center().x() - item.glyph / 2.0, rect.center().y() - item.glyph / 2.0),
            IconCache::pixmap(item.icon, item.glyph, ink, devicePixelRatio));
    }

    // Loop on the left, long-press on the right, both sitting directly on
    // the card surface with no chip background behind them, the same way
    // they sit in the main window footer. Long-press is the main window's
    // real InlineSwitch widget, positioned by the owner over this row, so
    // its track, label and On/Off colors already match by construction.
    const QRectF loop = loopRect(contentRect);

    // The loop ink mirrors LoopButton in the main window state by state:
    // blue for Auto-next, the loop-icon color for Repeat 1, green for
    // Shuffle, and muted footer text for Off. Hover deepens the color
    // instead of painting a background, again like the main window; the
    // card only knows hovered or not, so the blend runs to its end.
    const bool loopHovered = m_hovered == Control::Loop || m_pressed == Control::Loop;
    const qreal loopHover = loopHovered ? 1.0 : 0.0;
    const bool lightTheme = theme.kind == AppTheme::Light;

    QColor loopInk;
    switch (m_state.loopMode) {
    case LoopMode::All:
        loopInk = lightTheme ? blend(theme.accent.blue600, theme.accent.blue700, loopHover)
                             : blend(theme.accent.blue400, theme.accent.sky400, loopHover);
        break;
    case LoopMode::One:
        loopInk = lightTheme ? blend(theme.loopIconHover, theme.accent.ink900, 0.22)
                             : blend(theme.loopIcon, theme.loopIconHover, loopHover);
        break;
    case LoopMode::Shuffle:
        loopInk = lightTheme ? blend(theme.accent.green600, theme.accent.green700, loopHover)
                             : blend(theme.accent.emerald500, theme.accent.emerald400, loopHover);
        break;
    case LoopMode::Off:
    default:
        loopInk = withAlpha(theme.footerText, 0.45 + 0.35 * loopHover);
        break;
    }
    painter.drawPixmap(
        QPointF(loop.left() + 12.0, loop.center().y() - 8.0),
        IconCache::pixmap(loopIcon(m_state.loopMode), 16, loopInk, devicePixelRatio));
    painter.setFont(FontLoader::font(11, QFont::DemiBold));
    painter.setPen(loopInk);
    painter.drawText(QRectF(loop.left() + 34.0, loop.top(), loop.width() - 40.0, loop.height()),
                     Qt::AlignLeft | Qt::AlignVCenter, loopLabel(m_state.loopMode));

    // Speed: label, slider, the live value, and a reset button. The value
    // is always painted, including while dragging, so the current speed
    // is never something the user has to guess from the handle position.
    painter.setFont(FontLoader::font(11, QFont::DemiBold));
    painter.setPen(theme.fontColor);
    painter.drawText(QRectF(contentRect.left() + kPadding, contentRect.top() + kSpeedTop,
                            kSpeedLabelWidth, kSpeedHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, tr("Speed"));
    paintSlider(painter, speedRect(contentRect), miniPlayerSpeedFraction(displayedSpeed()), theme);

    const QRectF reset = resetSpeedRect(contentRect);
    const QRectF valueRect(reset.left() - 4.0 - kSpeedValueWidth, contentRect.top() + kSpeedTop,
                           kSpeedValueWidth, kSpeedHeight);
    painter.setFont(FontLoader::font(12, QFont::DemiBold));
    painter.setPen(theme.fontColor);
    painter.drawText(valueRect, Qt::AlignRight | Qt::AlignVCenter,
                     tr("%1x").arg(displayedSpeed(), 0, 'f', 2));

    const bool atDefaultSpeed = std::abs(displayedSpeed() - 1.0) < 0.001;
    paintIconButton(painter, reset, QStringLiteral("arrow-counterclockwise"), 16,
                    atDefaultSpeed ? withAlpha(theme.fontColor, 0.32) : theme.fontColor,
                    m_hovered == Control::ResetSpeed, m_pressed == Control::ResetSpeed, theme,
                    devicePixelRatio);

    painter.restore();
}

}  // namespace sky
