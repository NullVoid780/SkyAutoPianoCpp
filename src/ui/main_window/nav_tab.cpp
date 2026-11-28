#include "ui/main_window/nav_tab.hpp"

#include <QFontMetrics>
#include <QPainter>
#include <QVariantAnimation>

#include <algorithm>

#include "ui/core/easing.hpp"
#include "ui/core/hover_tracker.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kMinHeight = 42;
constexpr int kPadX = 14;
constexpr int kIcon = 16;
constexpr int kGap = 10;
constexpr qreal kRadius = 10;
constexpr qreal kHoverShift = 6.0;
constexpr qreal kIconPop = 0.14;
constexpr qreal kIndicatorWidth = 3.0;

QFont tabFont() {
    return FontLoader::font(14, QFont::Medium);
}

}  // namespace

NavTab::NavTab(const QString &iconId, const QString &label, QWidget *parent)
    : QAbstractButton(parent), m_iconId(iconId),
      m_hover(new HoverTracker(this, kHoverMs, Easing::EaseOut)),
      m_activeAnim(new QVariantAnimation(this)) {
    setText(label);
    setCheckable(true);
    setAutoExclusive(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(kMinHeight);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_activeAnim->setDuration(kHeaderExpandMs);
    m_activeAnim->setEasingCurve(easingCurve(Easing::EaseOut));
    connect(m_activeAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_active = std::clamp(value.toReal(), 0.0, 1.0);
        update();
    });
    connect(this, &QAbstractButton::toggled, this, [this](bool checked) {
        const qreal target = checked ? 1.0 : 0.0;
        if (!isVisible()) {
            m_activeAnim->stop();
            m_active = target;
            update();
            return;
        }
        m_activeAnim->stop();
        m_activeAnim->setStartValue(m_active);
        m_activeAnim->setEndValue(target);
        m_activeAnim->start();
    });
}

QSize NavTab::sizeHint() const {
    return QSize(kPadX * 2 + kIcon + kGap + QFontMetrics(tabFont()).horizontalAdvance(text()),
                 kMinHeight);
}

void NavTab::paintEvent(QPaintEvent *) {
    const Theme &theme = currentTheme();
    QPainter painter(this);
    preparePainter(painter);

    const qreal hover = m_hover->progress();
    const qreal pressOffset = isDown() ? 0.5 : 0.0;
    const QRectF box = QRectF(rect()).translated(0, pressOffset);
    const QPainterPath path = roundedPath(box, kRadius);

    // Subtle inactive hover glass surface + border glint
    if (m_active < 0.99 && hover > 0.001) {
        painter.fillPath(path, withAlpha(theme.navHoverFill, hover * (1.0 - m_active)));
        painter.save();
        painter.setPen(QPen(withAlpha(theme.hoverColor, 0.22 * hover * (1.0 - m_active)), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), kRadius - 0.5, kRadius - 0.5);
        painter.restore();
    }

    // Active background fill smoothly animated on tab switch
    if (m_active > 0.001) {
        painter.fillPath(path, withAlpha(theme.navActiveStart, m_active));
    }

    // Modern left vertical accent bar (grows smoothly on hover and rests taller when active)
    const qreal barFactor = std::max(m_active, hover * 0.78);
    if (barFactor > 0.01) {
        const qreal barHeight = 18.0 * barFactor;
        const QRectF bar(box.left() + 4.0, box.center().y() - barHeight / 2.0, kIndicatorWidth,
                         barHeight);
        const QColor barColor =
            blend(theme.hoverColor, withAlpha(theme.accent.white, 0.92), m_active);
        paintPill(painter, bar, withAlpha(barColor, std::clamp(barFactor * 1.15, 0.0, 1.0)));
    }

    // Icon & label micro-glide + subtle icon pop on hover
    const qreal shift = kHoverShift * hover * (1.0 - m_active);
    const qreal iconScale = 1.0 + kIconPop * hover * (1.0 - m_active);
    const QColor hoverInk = blend(theme.navIdleText, theme.navHoverText, hover);
    const QColor ink = blend(hoverInk, theme.accent.white, m_active);

    const qreal iconCenterX = box.left() + kPadX + shift + kIcon / 2.0;
    const qreal iconCenterY = box.center().y();
    painter.save();
    painter.translate(iconCenterX, iconCenterY);
    painter.scale(iconScale, iconScale);
    painter.drawPixmap(QPointF(-kIcon / 2.0, -kIcon / 2.0),
                       IconCache::pixmap(m_iconId, kIcon, ink, devicePixelRatioF()));
    painter.restore();

    painter.setFont(tabFont());
    painter.setPen(ink);
    painter.drawText(box.adjusted(kPadX + kIcon + kGap + shift, 0, -kPadX, 0),
                     Qt::AlignVCenter | Qt::AlignLeft, text());

    if (hasFocus()) {
        painter.setPen(QPen(withAlpha(theme.hoverColor, 0.6), 1, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box.adjusted(1.5, 1.5, -1.5, -1.5), kRadius - 1, kRadius - 1);
    }
}

}  // namespace sky
