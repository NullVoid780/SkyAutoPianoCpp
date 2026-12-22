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

// As compact as it can honestly get, mirroring the main window footer:
// header, seek, a times row with long-press centred on it, transport with
// the loop button on its left, and one shared delay/speed row. Rows are
// 34 + 18 + 24 + 36 + 38 with 7 px above, 9 px below and 2 px gaps, so
// the whole card is 320 x 172 instead of the old 352 x 236.
constexpr int kCardWidth = 320;
constexpr int kCardHeight = 172;
constexpr qreal kPadding = 12.0;

constexpr qreal kHeaderTop = 7.0;
constexpr qreal kHeaderHeight = 34.0;
constexpr qreal kBadgeSize = 30.0;
constexpr qreal kBadgeGlyph = 16.0;
constexpr qreal kHeaderButtonSize = 26.0;

constexpr qreal kSeekTop = 43.0;
constexpr qreal kSeekHitHeight = 18.0;
constexpr qreal kTimeTop = 61.0;
constexpr qreal kTimeHeight = 24.0;

constexpr qreal kTransportTop = 87.0;
constexpr qreal kTransportHeight = 36.0;
constexpr qreal kSkipSize = 32.0;
constexpr qreal kPlaySize = 36.0;
constexpr qreal kTransportGap = 7.0;
constexpr qreal kLoopWidth = 88.0;

constexpr qreal kSettingsTop = 125.0;
constexpr qreal kSettingsHeight = 38.0;
constexpr qreal kSettingsLabelHeight = 16.0;
constexpr qreal kDelayColumnWidth = 112.0;
constexpr qreal kSpeedColumnWidth = 172.0;
constexpr qreal kResetSize = 24.0;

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
    const QRectF track(hitRect.left(), centerY - 1.75, hitRect.width(), 3.5);
    const QRectF played(track.left(), track.top(), track.width() * clamped, track.height());

    painter.fillPath(roundedPath(track, 1.75), withAlpha(theme.fontColor, 0.16));
    if (played.width() > 0.0) {
        painter.fillPath(roundedPath(played, 1.75), theme.hoverColor);
    }

    const QPointF handle(track.left() + track.width() * clamped, centerY);
    painter.setPen(QPen(withAlpha(theme.fontColor, 0.18), 1.0));
    painter.setBrush(theme.popoverFill);
    painter.drawEllipse(handle, 5.5, 5.5);
    painter.setPen(Qt::NoPen);
    painter.setBrush(theme.hoverColor);
    painter.drawEllipse(handle, 2.25, 2.25);
}

void paintIconButton(QPainter &painter, const QRectF &rect, const QString &icon, int glyph,
                     const QColor &ink, bool hovered, bool pressed, const Theme &theme,
                     qreal devicePixelRatio) {
    if (hovered || pressed) {
        painter.fillPath(roundedPath(rect, 7.0),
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

// The main window's delay slider is whole seconds from 0 to 5, writing
// panel.delayNext. The card keeps exactly that range and step.
int miniPlayerDelayFromFraction(qreal fraction) {
    return static_cast<int>(std::lround(std::clamp(fraction, 0.0, 1.0) * 5.0));
}

qreal miniPlayerDelayFraction(int seconds) {
    return std::clamp(seconds, 0, 5) / 5.0;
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
    // On the transport line's right end, balancing the loop button on
    // the left so previous/play/next stay centred as a cluster.
    return {contentRect.right() - kPadding - kSkipSize,
            contentRect.top() + kTransportTop + (kTransportHeight - kSkipSize) / 2.0, kSkipSize,
            kSkipSize};
}

QRectF MiniPlayerExpandedView::seekRect(const QRectF &contentRect) const {
    return {contentRect.left() + kPadding, contentRect.top() + kSeekTop,
            contentRect.width() - 2.0 * kPadding, kSeekHitHeight};
}

QRectF MiniPlayerExpandedView::transportRect(Control control, const QRectF &contentRect) const {
    const qreal centerX = contentRect.center().x();
    const qreal centerY = contentRect.top() + kTransportTop + kTransportHeight / 2.0;

    switch (control) {
    case Control::Previous:
        return {centerX - kPlaySize / 2.0 - kTransportGap - kSkipSize, centerY - kSkipSize / 2.0,
                kSkipSize, kSkipSize};
    case Control::Play:
        return {centerX - kPlaySize / 2.0, centerY - kPlaySize / 2.0, kPlaySize, kPlaySize};
    case Control::Next:
        return {centerX + kPlaySize / 2.0 + kTransportGap, centerY - kSkipSize / 2.0, kSkipSize,
                kSkipSize};
    default:
        return {};
    }
}

QRectF MiniPlayerExpandedView::loopRect(const QRectF &contentRect) const {
    // Same line as previous/play/next, on the left, like Lâm asked and
    // like the main window footer keeps it at the left of the player.
    return {contentRect.left() + kPadding, contentRect.top() + kTransportTop, kLoopWidth,
            kTransportHeight};
}

QRectF MiniPlayerExpandedView::longPressRect(const QRectF &contentRect) const {
    // Centred on the times row between the progress bar and the
    // transport controls, exactly where the main window puts it. The
    // owner centres the real InlineSwitch inside this row.
    return {contentRect.left() + kPadding, contentRect.top() + kTimeTop,
            contentRect.width() - 2.0 * kPadding, kTimeHeight};
}

QRectF MiniPlayerExpandedView::delayRect(const QRectF &contentRect) const {
    // Next delay and speed share the last row instead of taking one row
    // each: delay on the left, speed on the right, captions above both
    // sliders. Each column keeps the width its control needs, so the
    // swap costs no card size at all.
    return {contentRect.left() + kPadding, contentRect.top() + kSettingsTop + kSettingsLabelHeight,
            kDelayColumnWidth, kSettingsHeight - kSettingsLabelHeight};
}

QRectF MiniPlayerExpandedView::speedRect(const QRectF &contentRect) const {
    return {contentRect.right() - kPadding - kSpeedColumnWidth,
            contentRect.top() + kSettingsTop + kSettingsLabelHeight, kSpeedColumnWidth,
            kSettingsHeight - kSettingsLabelHeight};
}

QRectF MiniPlayerExpandedView::resetSpeedRect(const QRectF &contentRect) const {
    // The reset stays in the speed column's top-right corner, beside
    // the value it restores.
    return {contentRect.right() - kPadding - kResetSize, contentRect.top() + kSettingsTop - 2.0,
            kResetSize, kResetSize};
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

int MiniPlayerExpandedView::displayedDelay() const {
    return m_drag == Drag::Delay ? m_dragDelay : m_state.delaySeconds;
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

void MiniPlayerExpandedView::updateDelayDrag(const QPointF &point, const QRectF &contentRect) {
    const QRectF track = delayRect(contentRect);
    const qreal fraction = miniPlayerSeekFraction(point.x(), track.left(), track.width());
    m_dragDelay = miniPlayerDelayFromFraction(fraction);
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
    if (delayRect(contentRect).contains(point)) {
        m_drag = Drag::Delay;
        updateDelayDrag(point, contentRect);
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
    if (m_drag == Drag::Delay) {
        updateDelayDrag(point, contentRect);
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
    if (m_drag == Drag::Delay) {
        updateDelayDrag(point, contentRect);
        m_drag = Drag::None;
        return {Action::Kind::DelayCommitted, m_dragDelay, 1.0};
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
    // then collapse. The playlist button moved down to the transport
    // line, so the title gets the width it used to take.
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

    const qreal textLeft = badge.right() + 8.0;
    const qreal textWidth = collapseRect(contentRect).left() - 6.0 - textLeft;
    const QFont titleFont = FontLoader::font(13, QFont::DemiBold);
    const QFont authorFont = FontLoader::font(10, QFont::Normal);
    painter.setFont(titleFont);
    painter.setPen(theme.fontColor);
    painter.drawText(QRectF(textLeft, contentRect.top() + kHeaderTop, textWidth, 19.0),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(titleFont).elidedText(m_state.title, Qt::ElideRight, textWidth));
    painter.setFont(authorFont);
    painter.setPen(withAlpha(theme.fontColor, 0.68));
    painter.drawText(
        QRectF(textLeft, contentRect.top() + kHeaderTop + 18.0, textWidth, 15.0),
        Qt::AlignLeft | Qt::AlignVCenter,
        QFontMetricsF(authorFont).elidedText(m_state.author, Qt::ElideRight, textWidth));

    paintIconButton(painter, collapseRect(contentRect), QStringLiteral("chevron-down"), 15,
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
        QRectF(contentRect.left() + kPadding, contentRect.top() + kTimeTop, 40.0, kTimeHeight),
        Qt::AlignLeft | Qt::AlignVCenter, toQString(formatClock(position)));
    painter.drawText(QRectF(contentRect.right() - kPadding - 40.0, contentRect.top() + kTimeTop,
                            40.0, kTimeHeight),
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
        {Control::Previous, QStringLiteral("skip-start-fill"), m_state.localTarget, 15},
        {Control::Play,
         m_state.playing ? QStringLiteral("pause-fill") : QStringLiteral("play-fill"), true, 18},
        {Control::Next, QStringLiteral("skip-end-fill"), m_state.localTarget, 15},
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

    paintIconButton(painter, queueRect(contentRect), QStringLiteral("music-note-list"), 14,
                    theme.fontColor, m_hovered == Control::Queue, m_pressed == Control::Queue,
                    theme, devicePixelRatio);

    // Loop on the left of the transport line, sitting directly on
    // the card surface with no chip background behind it, the same way
    // it sits in the main window footer. Long-press is the main window's
    // real InlineSwitch widget, centred by the owner on the times row.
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
        QPointF(loop.left() + 1.0, loop.center().y() - 6.0),
        IconCache::pixmap(loopIcon(m_state.loopMode), 12, loopInk, devicePixelRatio));
    painter.setFont(FontLoader::font(10, QFont::DemiBold));
    painter.setPen(loopInk);
    painter.drawText(QRectF(loop.left() + 17.0, loop.top(), loop.width() - 17.0, loop.height()),
                     Qt::AlignLeft | Qt::AlignVCenter, loopLabel(m_state.loopMode));

    // Next delay and speed share the last row, captions above their
    // sliders, so adding delay costs no height at all. Both values are
    // always painted, including while dragging, so neither is something
    // the user has to guess from a handle position. The delay caption
    // reuses the main window's exact string.
    const QRectF speed = speedRect(contentRect);
    const QRectF reset = resetSpeedRect(contentRect);
    painter.setFont(FontLoader::font(11, QFont::DemiBold));
    painter.setPen(theme.fontColor);
    painter.drawText(QRectF(speed.left(), contentRect.top() + kSettingsTop,
                            kSpeedColumnWidth - kResetSize, kSettingsLabelHeight),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     tr("Speed") + QStringLiteral("  ") +
                         tr("%1x").arg(displayedSpeed(), 0, 'f', 2));
    paintSlider(painter, speed, miniPlayerSpeedFraction(displayedSpeed()), theme);

    const bool atDefaultSpeed = std::abs(displayedSpeed() - 1.0) < 0.001;
    paintIconButton(painter, reset, QStringLiteral("arrow-counterclockwise"), 13,
                    atDefaultSpeed ? withAlpha(theme.fontColor, 0.32) : theme.fontColor,
                    m_hovered == Control::ResetSpeed, m_pressed == Control::ResetSpeed, theme,
                    devicePixelRatio);

    const QRectF delay = delayRect(contentRect);
    painter.setFont(FontLoader::font(10, QFont::DemiBold));
    painter.setPen(theme.fontColor);

    // The caption elides before the value does: in a long translation
    // the seconds are the part the user must still be able to read.
    const QStringList delayParts = tr("Delay next: %1s").split(QStringLiteral("%1"));
    const QString delayValue =
        QString::number(displayedDelay()) + (delayParts.size() > 1 ? delayParts[1] : QString());
    const qreal delayValueWidth = QFontMetricsF(painter.font()).horizontalAdvance(delayValue) + 2.0;
    painter.drawText(
        QRectF(delay.left(), contentRect.top() + kSettingsTop, delay.width() - delayValueWidth,
               kSettingsLabelHeight),
        Qt::AlignLeft | Qt::AlignVCenter,
        QFontMetricsF(painter.font())
            .elidedText(delayParts.first(), Qt::ElideRight, delay.width() - delayValueWidth));
    painter.drawText(QRectF(delay.right() - delayValueWidth, contentRect.top() + kSettingsTop,
                            delayValueWidth, kSettingsLabelHeight),
                     Qt::AlignRight | Qt::AlignVCenter, delayValue);
    paintSlider(painter, delay, miniPlayerDelayFraction(displayedDelay()), theme);

    painter.restore();
}

}  // namespace sky
