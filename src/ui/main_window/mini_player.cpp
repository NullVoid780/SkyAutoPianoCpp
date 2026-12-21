#include "ui/main_window/mini_player.hpp"

#include <QEnterEvent>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QShowEvent>
#include <QUrl>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>

#include "core/string_utils.hpp"
#include "core/translator.hpp"
#include "net/http_client.hpp"
#include "platform/window_attributes.hpp"
#include "services/settings/config_service.hpp"
#include "services/store/store_mapping.hpp"
#include "ui/animation/horizontal_expand.hpp"
#include "ui/controllers/player_controller.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

// Every dimension of the pill lives here so the whole widget scales as one
// piece. The third live test asked for smaller and roomier at once, so the
// interior padding went up while the pill shrank: text space gave way, the
// margins and the 28 px hit targets didn't.
constexpr int kCollapsedWidth = 178;
constexpr int kExpandedWidth = 300;
constexpr int kHeight = 46;
// No drop shadow behind the pill, so the translucent window only needs
// this hair of room to keep the border stroke from clipping.
constexpr qreal kInset = 1.0;
constexpr qreal kCoverSize = 32.0;
constexpr qreal kCoverRadius = 7.0;
constexpr int kCoverGlyph = 15;
constexpr int kCoverCacheSide = 128;  // 4x the cover, for high-DPI screens
constexpr qreal kTextRightPadding = 14.0;
constexpr qreal kTextControlGap = 12.0;
constexpr qreal kTitleTop = 4.0;
constexpr qreal kTitleHeight = 18.0;
constexpr qreal kAuthorTop = 23.0;
constexpr qreal kAuthorHeight = 15.0;
constexpr int kTitleFontSize = 12;
constexpr int kAuthorFontSize = 10;
constexpr qreal kControlSize = 28.0;
constexpr qreal kControlGap = 8.0;
constexpr qreal kControlRightPadding = 14.0;
constexpr qreal kControlRadius = 8.0;
constexpr int kSkipGlyph = 15;
constexpr int kPlayGlyph = 17;
constexpr int kHideGlyph = 11;
constexpr qreal kBorderWidth = 2.5;
// Extra inset past each corner tangent point, so the progress stroke's
// round caps stay inside the silhouette where the pill starts curving up.
constexpr qreal kProgressEndInset = 2.0;
constexpr int kScreenMargin = 16;

// The cover slot's one margin, derived from the body so the left inset,
// the top and bottom insets and the gap to the text all stay equal at any
// pill height. Real covers and the round placeholder share the slot, so
// artwork arriving or going away never moves anything.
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

QPixmap centreCrop(const QPixmap &source) {
    if (source.isNull() || source.width() == source.height()) {
        return source;
    }
    const int side = std::min(source.width(), source.height());
    return source.copy((source.width() - side) / 2, (source.height() - side) / 2, side, side);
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

MiniPlayerWindow::MiniPlayerWindow(PlayerController &player, ConfigService &config)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                           Qt::WindowDoesNotAcceptFocus),
      m_player(player), m_config(config),
      m_expand(new HorizontalExpand(this, kCollapsedWidth, kExpandedWidth, 220, this)),
      m_http(new HttpClient({QString::fromLatin1(kStoreApiHost)}, this)),
      m_progressAnimation(new QVariantAnimation(this)) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    setFixedHeight(kHeight);
    resize(kCollapsedWidth, kHeight);
    setAccessibleName(tr("Floating Mini Player"));
    setWindowTitle(tr("Floating Mini Player"));

    // HorizontalExpand owns the timing and width range used elsewhere in the
    // app. A top-level window has no layout to notice its min/max changes,
    // so apply each animated width explicitly.
    connect(m_expand, &HorizontalExpand::progressChanged, this, [this] {
        resize(m_expand->currentWidth(), kHeight);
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
    });
    connect(&m_player, &PlayerController::playingChanged, this, [this] {
        updateToolTip();
        update();
    });
    connect(&m_player, &PlayerController::positionChanged, this, [this] { refreshProgress(true); });
    connect(&m_config, &ConfigService::changed, this, &MiniPlayerWindow::refreshVisibility);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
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
        fromRight = 3;
        break;
    case Control::Play:
        fromRight = 2;
        break;
    case Control::Next:
        fromRight = 1;
        break;
    case Control::Hide:
        fromRight = 0;
        break;
    case Control::None:
        return {};
    }
    const qreal right =
        pill.right() - kControlRightPadding - fromRight * (kControlSize + kControlGap);
    return {right - kControlSize, pill.center().y() - kControlSize / 2.0, kControlSize,
            kControlSize};
}

MiniPlayerWindow::Control MiniPlayerWindow::controlAt(const QPointF &point) const {
    if (m_expand->progress() < 0.65) {
        return Control::None;
    }
    for (const Control control : {Control::Previous, Control::Play, Control::Next, Control::Hide}) {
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

void MiniPlayerWindow::placeInitially() {
    const QList<QRect> screens = availableScreens();
    if (screens.isEmpty()) {
        return;
    }
    const PanelConfig panel = m_config.panel();
    const QSize wantedSize(kExpandedWidth, kHeight);
    if (panel.miniPlayerX && panel.miniPlayerY) {
        move(miniPlayerClampedPosition(QPoint(*panel.miniPlayerX, *panel.miniPlayerY), wantedSize,
                                       screens));
    } else {
        QRect primary = screens.first();
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            primary = screen->availableGeometry();
        }
        move(miniPlayerDefaultPosition(primary, wantedSize));
    }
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
        hide();
    }
}

void MiniPlayerWindow::refreshTarget() {
    const QString cover = toQString(m_player.target().coverUrl);
    if (cover != m_coverUrl) {
        m_coverUrl = cover;
        m_cover = m_coverCache.value(cover);
        if (m_cover.isNull() && !cover.isEmpty()) {
            fetchCover(cover);
        }
    }
    refreshProgress(false);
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

void MiniPlayerWindow::fetchCover(const QString &url) {
    const quint64 token = ++m_coverToken;
    HttpRequest request;
    request.url = QUrl(url);
    request.maxBytes = 4 * 1024 * 1024;
    QPointer<MiniPlayerWindow> self(this);
    m_http->send(request, [self, token, url](Result<HttpResponse> result) {
        if (!self || token != self->m_coverToken || url != self->m_coverUrl || !result ||
            !result.value().isSuccess()) {
            return;
        }
        QPixmap cover;
        if (!cover.loadFromData(result.value().body) || cover.isNull()) {
            return;
        }
        cover = centreCrop(cover).scaled(kCoverCacheSide, kCoverCacheSide, Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
        if (self->m_coverCache.size() >= 24) {
            self->m_coverCache.clear();
        }
        self->m_coverCache.insert(url, cover);
        self->m_cover = cover;
        self->update();
    });
}

void MiniPlayerWindow::persistPosition() {
    const QPoint clamped =
        miniPlayerClampedPosition(pos(), QSize(kExpandedWidth, kHeight), availableScreens());
    move(clamped);
    OrderedJson partial = OrderedJson::object();
    partial["miniPlayerX"] = clamped.x();
    partial["miniPlayerY"] = clamped.y();
    m_config.updatePanel(partial);
}

void MiniPlayerWindow::updateToolTip() {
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
    move(miniPlayerClampedPosition(pos(), QSize(kExpandedWidth, kHeight), availableScreens()));
    m_expand->setExpanded(true);
}

void MiniPlayerWindow::leaveEvent(QEvent *event) {
    QWidget::leaveEvent(event);
    m_hovered = Control::None;
    updateToolTip();
    if (!m_dragging) {
        m_expand->setExpanded(false);
    }
    update();
}

void MiniPlayerWindow::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    m_pressed = controlAt(event->position());
    m_pressGlobal = event->globalPosition().toPoint();
    m_dragOffset = m_pressGlobal - pos();
    m_maybeDrag = m_pressed == Control::None;
    m_dragging = false;
    update();
    event->accept();
}

void MiniPlayerWindow::mouseMoveEvent(QMouseEvent *event) {
    const QPoint global = event->globalPosition().toPoint();
    if (m_maybeDrag && (global - m_pressGlobal).manhattanLength() >= 4) {
        m_dragging = true;
    }
    if (m_dragging) {
        move(miniPlayerClampedPosition(global - m_dragOffset, size(), availableScreens()));
        setCursor(Qt::ClosedHandCursor);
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
    const bool wasDragging = m_dragging;
    const Control released = controlAt(event->position());
    m_dragging = false;
    m_maybeDrag = false;
    unsetCursor();
    if (wasDragging) {
        persistPosition();
        if (!rect().contains(event->position().toPoint())) {
            m_expand->setExpanded(false);
        }
    } else if (m_pressed != Control::None && released == m_pressed) {
        const bool local = m_player.target().kind == PlaybackTarget::Kind::Local;
        switch (m_pressed) {
        case Control::Previous:
            if (local)
                m_player.previous();
            break;
        case Control::Play:
            m_player.togglePlay();
            break;
        case Control::Next:
            if (local)
                m_player.next();
            break;
        case Control::Hide: {
            OrderedJson partial = OrderedJson::object();
            partial["miniPlayer"] = false;
            m_config.updatePanel(partial);
            break;
        }
        case Control::None:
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
    const QRectF pill = pillRect();
    const qreal radius = pill.height() / 2.0;
    painter.fillPath(roundedPath(pill, radius), withAlpha(theme.popoverFill, 0.97));
    painter.setPen(QPen(theme.popoverBorder, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(roundedPath(pill.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5));

    const QRectF cover = miniPlayerCoverRect(pill);
    // Real covers keep the rounded-square treatment; the music-note
    // placeholder is a full circle, so it reads as an icon badge rather
    // than missing artwork. Both share one slot whose left, top, bottom
    // and text margins are all the same derived value.
    const qreal coverRadius = m_cover.isNull() ? kCoverSize / 2.0 : kCoverRadius;
    painter.save();
    painter.setClipPath(roundedPath(cover, coverRadius));
    if (!m_cover.isNull()) {
        painter.drawPixmap(cover, m_cover, QRectF(m_cover.rect()));
    } else {
        QLinearGradient gradient(cover.topLeft(), cover.bottomRight());
        gradient.setColorAt(0.0, blend(theme.cardFill, theme.hoverColor, 0.28));
        gradient.setColorAt(1.0, blend(theme.cardFill, theme.cardSelectedTint, 0.42));
        painter.fillRect(cover, gradient);
        const QPixmap glyph = IconCache::pixmap(QStringLiteral("music-note-beamed"), kCoverGlyph,
                                                theme.hoverColor, devicePixelRatioF());
        painter.drawPixmap(
            QPointF(cover.center().x() - kCoverGlyph / 2.0, cover.center().y() - kCoverGlyph / 2.0),
            glyph);
    }
    painter.restore();
    painter.setPen(QPen(withAlpha(theme.fontColor, 0.12), 1.0));
    painter.drawPath(roundedPath(cover.adjusted(0.5, 0.5, -0.5, -0.5), coverRadius - 0.5));

    const qreal textLeft = miniPlayerTextLeft(pill);
    const qreal controlsLeft = controlRect(Control::Previous).left();
    const qreal textRight = pill.right() - kTextRightPadding +
                            (controlsLeft - kTextControlGap - (pill.right() - kTextRightPadding)) *
                                m_expand->progress();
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

    const qreal reveal = std::clamp((m_expand->progress() - 0.35) / 0.65, 0.0, 1.0);
    if (reveal > 0.0) {
        painter.save();
        painter.setOpacity(reveal);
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
            {Control::Hide, QStringLiteral("x-lg"), true, kHideGlyph},
        };
        for (const auto &item : controls) {
            const QRectF rect = controlRect(item.control);
            const bool play = item.control == Control::Play;
            const bool hovered = item.control == m_hovered;
            const bool pressed = item.control == m_pressed;
            if (play || hovered || pressed) {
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
            // Custom themes may use a pale accent, so derive the glyph ink
            // from the selected accent instead of assuming a dark pill.
            QColor ink = play ? (theme.hoverColor.lightnessF() > 0.62 ? theme.accent.black
                                                                      : theme.accent.white)
                              : theme.fontColor;
            if (!item.enabled) {
                ink = withAlpha(ink, 0.32);
            }
            painter.drawPixmap(
                QPointF(rect.center().x() - item.glyph / 2.0, rect.center().y() - item.glyph / 2.0),
                IconCache::pixmap(item.icon, item.glyph, ink, devicePixelRatioF()));
        }
        painter.restore();
    }

    // The progress is the bottom border itself: a faint straight track on
    // the bottom line, then the accent stroke covers it from the left to
    // the song's reported position. No arcs, so nothing bends upward.
    const QRectF border = pill.adjusted(kBorderWidth / 2.0, kBorderWidth / 2.0, -kBorderWidth / 2.0,
                                        -kBorderWidth / 2.0);
    QPen track(withAlpha(theme.fontColor, 0.16), kBorderWidth, Qt::SolidLine, Qt::RoundCap,
               Qt::RoundJoin);
    painter.setPen(track);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(bottomBorderPath(border, 1.0));
    if (m_progress > 0.0) {
        QPen played(theme.hoverColor, kBorderWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(played);
        painter.drawPath(bottomBorderPath(border, m_progress));
    }
}

}  // namespace sky
