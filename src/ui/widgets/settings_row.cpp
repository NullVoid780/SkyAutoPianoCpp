#include "ui/widgets/settings_row.hpp"

#include <algorithm>

#include <QAbstractButton>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QStyle>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include "ui/core/hover_tracker.hpp"
#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/badge.hpp"

namespace sky {

namespace {

constexpr int kPadX = 18;
constexpr int kPadY = 16;
constexpr qreal kRadius = 14;
constexpr int kPlainIcon = 22;
constexpr int kCompactPadX = 18;
constexpr int kCompactPadY = 16;
constexpr int kCompactIcon = 20;
constexpr int kCompactGap = 14;
constexpr int kTile = 44;
constexpr qreal kTileRadius = 12;
constexpr int kTileGlyph = 22;
constexpr int kCompactTile = 40;
constexpr qreal kCompactTileRadius = 10;
constexpr int kCompactTileGlyph = 20;
constexpr int kIconGap = 16;
constexpr int kTitleGap = 3;
constexpr int kBadgeGap = 8;

}  // namespace

SettingsRow::SettingsRow(const QString &iconId, const QString &title, const QString &description, QWidget *control,
                         QWidget *parent)
    : QWidget(parent),
      m_iconId(iconId),
      m_iconSpace(new QWidget(this)),
      m_titleRow(new QHBoxLayout()),
      m_hover(new HoverTracker(this, kHoverMs, Easing::Ease)),
      m_modifiedAnim(new QVariantAnimation(this))
{
    setAttribute(Qt::WA_Hover);
    m_iconSpace->setFixedSize(kPlainIcon, kPlainIcon);
    m_iconSpace->setAttribute(Qt::WA_TransparentForMouseEvents);

    m_title = new QLabel(title, this);
    m_title->setObjectName(QStringLiteral("SettingsRowTitle"));
    m_description = new QLabel(description, this);
    m_description->setObjectName(QStringLiteral("SettingsRowDescription"));
    m_description->setWordWrap(true);

    m_titleRow->setContentsMargins(0, 0, 0, 0);
    m_titleRow->setSpacing(kBadgeGap);
    m_titleRow->addWidget(m_title);
    m_titleRow->addStretch();
    auto *copy = new QVBoxLayout();
    copy->setSpacing(kTitleGap);
    copy->addLayout(m_titleRow);
    copy->addWidget(m_description);

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(kPadX, kPadY, kPadX, kPadY);
    row->setSpacing(kIconGap);
    row->addWidget(m_iconSpace, 0, Qt::AlignVCenter);
    row->addLayout(copy, 1);
    if (control) {
        control->setParent(this);
        const auto *button = qobject_cast<QAbstractButton *>(control);
        if (control->accessibleName().isEmpty() && !(button && !button->text().isEmpty())) {
            control->setAccessibleName(title);
            control->setAccessibleDescription(description);
        }
        row->addWidget(control, 0, Qt::AlignVCenter);
    }
    m_modifiedAnim->setDuration(kHoverFastMs + 60);
    m_modifiedAnim->setEasingCurve(easingCurve(Easing::EaseOut));
    connect(m_modifiedAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_modifiedProgress = v.toReal();
        update();
    });
    connect(m_hover, &HoverTracker::changed, this, [this] { update(); });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
}

void SettingsRow::setTitle(const QString &title)
{
    m_title->setText(title);
}

void SettingsRow::setDescription(const QString &description)
{
    m_description->setText(description);
}

void SettingsRow::setBadge(const QString &text)
{
    if (m_badge) {
        delete m_badge;
        m_badge = nullptr;
    }
    if (text.isEmpty()) {
        return;
    }
    m_badge = new Badge(text, this);
    m_badge->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_titleRow->insertWidget(1, m_badge, 0, Qt::AlignVCenter);
}

void SettingsRow::setIconTile(std::function<QColor()> fill, std::function<QColor()> glyph)
{
    m_tileFill = std::move(fill);
    m_tileGlyph = std::move(glyph);
    const int size = m_compact ? kCompactTile : kTile;
    m_iconSpace->setFixedSize(size, size);
    update();
}

void SettingsRow::setCompact(bool compact)
{
    if (m_compact == compact) {
        return;
    }
    m_compact = compact;
    if (auto *row = qobject_cast<QHBoxLayout *>(layout())) {
        row->setContentsMargins(compact ? kCompactPadX : kPadX, compact ? kCompactPadY : kPadY,
                                compact ? kCompactPadX : kPadX, compact ? kCompactPadY : kPadY);
        row->setSpacing(compact ? kCompactGap : kIconGap);
    }
    if (m_tileFill) {
        const int size = compact ? kCompactTile : kTile;
        m_iconSpace->setFixedSize(size, size);
    } else {
        const int size = compact ? kCompactIcon : kPlainIcon;
        m_iconSpace->setFixedSize(size, size);
    }
    m_title->setObjectName(QStringLiteral("SettingsRowTitle"));
    m_description->setObjectName(QStringLiteral("SettingsRowDescription"));
    m_title->style()->unpolish(m_title);
    m_title->style()->polish(m_title);
    m_description->style()->unpolish(m_description);
    m_description->style()->polish(m_description);
    update();
}

void SettingsRow::setGroupCorners(bool roundTop, bool roundBottom, qreal radius)
{
    m_roundTop = roundTop;
    m_roundBottom = roundBottom;
    m_cornerRadius = radius;
    update();
}

void SettingsRow::setModified(bool modified)
{
    if (m_modified != modified) {
        m_modified = modified;
        m_modifiedAnim->stop();
        m_modifiedAnim->setStartValue(m_modifiedProgress);
        m_modifiedAnim->setEndValue(modified ? 1.0 : 0.0);
        m_modifiedAnim->start();
    }
}

void SettingsRow::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    m_hover->setActive(true);
}

void SettingsRow::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    m_hover->setActive(false);
}

void SettingsRow::paintEvent(QPaintEvent *)
{
    const Theme &theme = currentTheme();
    const SettingsPalette &s = theme.settings;
    const qreal hover = m_hover ? m_hover->progress() : 0.0;
    QPainter painter(this);
    preparePainter(painter);
    if (!m_compact) {
        const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QPainterPath path = roundedPath(frame, kRadius);
        painter.fillPath(path, s.cardFill);
        painter.setPen(QPen(blend(s.cardBorder, s.cardHoverBorder, hover), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
    } else if (hover > 0.01) {
        const QRectF area = QRectF(rect()).adjusted(1.0, m_roundTop ? 1.0 : 0.0, -1.0,
                                                    m_roundBottom ? -1.0 : 0.0);
        QPainterPath hoverPath;
        const qreal r = m_cornerRadius > 0.0 ? std::max(0.0, m_cornerRadius - 1.0) : 0.0;
        if (r > 0.0 && (m_roundTop || m_roundBottom)) {
            const qreal rt = m_roundTop ? r : 0.0;
            const qreal rb = m_roundBottom ? r : 0.0;
            const qreal x = area.left();
            const qreal y = area.top();
            const qreal w = area.width();
            const qreal h = area.height();
            hoverPath.moveTo(x + rt, y);
            hoverPath.lineTo(x + w - rt, y);
            if (rt > 0.0) {
                hoverPath.quadTo(x + w, y, x + w, y + rt);
            }
            hoverPath.lineTo(x + w, y + h - rb);
            if (rb > 0.0) {
                hoverPath.quadTo(x + w, y + h, x + w - rb, y + h);
            }
            hoverPath.lineTo(x + rb, y + h);
            if (rb > 0.0) {
                hoverPath.quadTo(x, y + h, x, y + h - rb);
            }
            hoverPath.lineTo(x, y + rt);
            if (rt > 0.0) {
                hoverPath.quadTo(x, y, x + rt, y);
            }
            hoverPath.closeSubpath();
        } else {
            hoverPath.addRect(area);
        }
        painter.fillPath(hoverPath, withAlpha(s.subtleHoverFill, 0.35 * hover));
    }

    const qreal modProgress = m_modifiedProgress;
    if (modProgress > 0.01) {
        const QRect titleRect = m_title->geometry();
        const QRect anchorRect = m_badge ? m_badge->geometry() : titleRect;
        const qreal dotX = std::min(static_cast<qreal>(anchorRect.right() + 11),
                                    static_cast<qreal>(m_description->geometry().right() - 6));
        const qreal d = 8.0 * modProgress;
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(s.warnText, modProgress));
        painter.drawEllipse(QRectF(dotX - d / 2.0, titleRect.center().y() - d / 2.0, d, d));
    }

    const QRectF icon(m_iconSpace->geometry());
    const qreal dpr = devicePixelRatioF();
    if (m_tileFill) {
        const qreal radius = m_compact ? kCompactTileRadius : kTileRadius;
        const int glyph = m_compact ? kCompactTileGlyph : kTileGlyph;
        painter.fillPath(roundedPath(icon, radius), m_tileFill());
        painter.drawPixmap(QPointF(icon.center().x() - glyph / 2.0, icon.center().y() - glyph / 2.0),
                           IconCache::pixmap(m_iconId, glyph, m_tileGlyph(), dpr));
    } else {
        const int size = m_compact ? kCompactIcon : kPlainIcon;
        const QColor color = m_compact ? s.cardDescText : theme.fontColor;
        painter.drawPixmap(icon.topLeft(), IconCache::pixmap(m_iconId, size, color, dpr));
    }
}

}  // namespace sky
