#include "ui/settings_window/shortcut_row.hpp"

#include <algorithm>

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>

#include "ui/render/icon_cache.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/settings_window/shortcut_edit.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kPadding = 16;
constexpr int kIconBox = 24;
constexpr int kIconSize = 20;
constexpr int kGap = 14;
constexpr qreal kShift = 0;

}  // namespace

ShortcutRow::ShortcutRow(const QString &iconId, const QString &label, QWidget *parent)
    : CardFrame(0, kShift, true, parent), m_iconId(iconId), m_icon(new QLabel(this)), m_field(new ShortcutEdit(this))
{
    setPadding(QMargins(kPadding, kPadding, kPadding, kPadding));
    m_icon->setFixedSize(kIconBox, kIconBox);
    m_icon->setAlignment(Qt::AlignCenter);
    auto *text = new QLabel(label, this);
    text->setObjectName(QStringLiteral("ShortcutLabel"));
    m_label = text;
    m_field->setAccessibleName(label);

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(kGap);
    row->addWidget(m_icon);
    row->addWidget(text);
    row->addStretch();
    row->addWidget(m_field);

    refreshIcon();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { refreshIcon(); });
}

void ShortcutRow::refreshIcon()
{
    m_icon->setPixmap(IconCache::pixmap(m_iconId, kIconSize, currentTheme().settings.cardDescText,
                                        devicePixelRatioF()));
}

void ShortcutRow::setGroupCorners(bool roundTop, bool roundBottom, qreal radius)
{
    m_roundTop = roundTop;
    m_roundBottom = roundBottom;
    m_cornerRadius = radius;
    update();
}

void ShortcutRow::setModified(bool modified)
{
    if (m_modified != modified) {
        m_modified = modified;
        update();
    }
}

void ShortcutRow::paintCard(QPainter &painter, const QRectF &body, qreal hover)
{
    if (hover > 0) {
        const QRectF area = body.adjusted(1.0, m_roundTop ? 1.0 : 0.0, -1.0,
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
        painter.fillPath(hoverPath,
                         withAlpha(currentTheme().settings.subtleHoverFill, 0.35 * hover));
    }
    if (m_modified && m_label) {
        const SettingsPalette &s = currentTheme().settings;
        const QRect labelRect = m_label->geometry();
        const int textW = m_label->fontMetrics().horizontalAdvance(m_label->text());
        const qreal dotX = labelRect.left() + textW + 11.0;
        const qreal dotY = labelRect.center().y();
        painter.setPen(Qt::NoPen);
        painter.setBrush(s.warnText);
        painter.drawEllipse(QRectF(dotX - 4.0, dotY - 4.0, 8.0, 8.0));
    }
}

}  // namespace sky
