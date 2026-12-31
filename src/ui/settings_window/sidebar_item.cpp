#include "ui/settings_window/sidebar_item.hpp"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QVariantAnimation>

#include "ui/core/hover_tracker.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kHeight = 42;
constexpr int kPadX = 14;
constexpr int kIconSize = 18;
constexpr int kGap = 12;
constexpr int kBadge = 8;
constexpr qreal kBarWidth = 3;
constexpr qreal kBarHeight = 18;

}  // namespace

SidebarItem::SidebarItem(const QString &iconId, const QString &label, QWidget *parent)
    : QAbstractButton(parent),
      m_iconId(iconId),
      m_hover(new HoverTracker(this, kHoverMs, Easing::Ease)),
      m_dotAnim(new QVariantAnimation(this))
{
    setText(label);
    setCheckable(true);
    setAutoExclusive(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setFixedHeight(kHeight);
    m_dotAnim->setDuration(kHoverFastMs + 60);
    m_dotAnim->setEasingCurve(easingCurve(Easing::EaseOut));
    connect(m_dotAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_dotProgress = v.toReal();
        update();
    });
    connect(m_hover, &HoverTracker::changed, this, [this] { update(); });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
}

QSize SidebarItem::sizeHint() const
{
    return QSize(200, kHeight);
}

void SidebarItem::setBadge(bool visible)
{
    m_badge = visible;
}

void SidebarItem::setDirty(bool visible)
{
    if (visible != m_dirty) {
        m_dirty = visible;
        m_dotAnim->stop();
        m_dotAnim->setStartValue(m_dotProgress);
        m_dotAnim->setEndValue(visible ? 1.0 : 0.0);
        m_dotAnim->start();
    }
}

void SidebarItem::setSharedIndicator(bool shared)
{
    if (m_sharedIndicator != shared) {
        m_sharedIndicator = shared;
        update();
    }
}

void SidebarItem::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        click();
        return;
    }
    if (event->key() == Qt::Key_Up) {
        emit arrowMoved(-1);
        return;
    }
    if (event->key() == Qt::Key_Down) {
        emit arrowMoved(1);
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

void SidebarItem::focusInEvent(QFocusEvent *event)
{
    m_keyboardFocus = event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason;
    QAbstractButton::focusInEvent(event);
}

void SidebarItem::focusOutEvent(QFocusEvent *event)
{
    m_keyboardFocus = false;
    QAbstractButton::focusOutEvent(event);
}

void SidebarItem::paintEvent(QPaintEvent *)
{
    const Theme &theme = currentTheme();
    const SettingsPalette &s = theme.settings;
    QPainter painter(this);
    preparePainter(painter);
    const qreal hover = m_hover->progress();
    const QRectF body = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QPainterPath path = roundedPath(body, kRadius);

    QColor ink = blend(s.cardDescText, theme.fontColor, hover);
    if (isChecked()) {
        if (!m_sharedIndicator) {
            painter.fillPath(path, s.subtleHoverFill);
            const QRectF bar(body.left(), body.center().y() - kBarHeight / 2.0, kBarWidth,
                             kBarHeight);
            painter.fillPath(roundedPath(bar, kBarWidth / 2.0), theme.hoverColor);
        }
        ink = theme.fontColor;
    } else if (hover > 0) {
        painter.fillPath(path, withAlpha(s.subtleFill, hover));
    }

    const qreal iconLeft = body.left() + kPadX;
    painter.drawPixmap(QPointF(iconLeft, body.center().y() - kIconSize / 2.0),
                       IconCache::pixmap(m_iconId, kIconSize, isChecked() ? theme.hoverColor : ink,
                                         devicePixelRatioF()));
    const qreal textLeft = iconLeft + kIconSize + kGap;
    const qreal dotProgress = m_dotProgress;
    const bool hasDot = m_dirty || dotProgress > 0.01;
    const qreal textRight = body.right() - kPadX - (hasDot ? (kBadge + kGap) * dotProgress : 0);
    painter.setFont(FontLoader::font(14.5, isChecked() ? QFont::DemiBold : QFont::Medium));
    painter.setPen(ink);
    painter.drawText(QRectF(textLeft, body.top(), textRight - textLeft, body.height()), Qt::AlignVCenter | Qt::AlignLeft,
                     text());

    if (hasDot && dotProgress > 0.01) {
        const qreal d = kBadge * dotProgress;
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(s.warnText, dotProgress));
        painter.drawEllipse(
            QRectF(body.right() - kPadX - kBadge / 2.0 - d / 2.0, body.center().y() - d / 2.0, d, d));
    }
    if (hasFocus() && m_keyboardFocus) {
        paintFocusRing(painter, body.adjusted(1.5, 1.5, -1.5, -1.5), kRadius - 1, theme.hoverColor);
    }
}

}  // namespace sky
