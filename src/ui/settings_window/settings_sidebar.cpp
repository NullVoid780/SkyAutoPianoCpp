#include "ui/settings_window/settings_sidebar.hpp"

#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include "core/translator.hpp"
#include "ui/core/easing.hpp"
#include "ui/render/font_loader.hpp"
#include "ui/render/paint_utils.hpp"
#include "ui/settings_window/sidebar_item.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kSide = 14;
constexpr int kHeaderTop = 22;
constexpr int kLogo = 32;
constexpr int kTitleGap = 12;
constexpr int kListTop = 24;
constexpr int kItemGap = 3;
constexpr int kDividerGap = 10;
constexpr int kSectionTop = 14;
constexpr int kSectionBottom = 4;
constexpr int kCardHeight = 60;
constexpr int kCardBottom = 16;
constexpr qreal kCardRadius = 12;
constexpr int kCardPadX = 16;

}  // namespace

SettingsSidebar::SettingsSidebar(const QString &version, QWidget *parent)
    : QWidget(parent), m_version(version), m_indicatorAnim(new QVariantAnimation(this))
{
    setFixedWidth(kWidth);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(kSide, kHeaderTop + kLogo + kListTop, kSide + 1,
                               kCardHeight + kCardBottom * 2);
    column->setSpacing(kItemGap);
    column->addStretch();
    m_indicatorAnim->setDuration(kHeaderExpandMs);
    m_indicatorAnim->setEasingCurve(easingCurve(Easing::EaseOut));
    connect(m_indicatorAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_indicatorY = v.toReal();
        update();
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
}

int SettingsSidebar::addItem(const QString &iconId, const QString &label)
{
    auto *item = new SidebarItem(iconId, label, this);
    item->setSharedIndicator(true);
    const int index = static_cast<int>(m_items.size());
    auto *column = static_cast<QVBoxLayout *>(layout());
    column->insertWidget(column->count() - 1, item);
    m_items.push_back(item);
    connect(item, &QAbstractButton::clicked, this, [this, index] { setCurrent(index); });
    connect(item, &SidebarItem::arrowMoved, this, [this, index](int delta) {
        const int count = static_cast<int>(m_items.size());
        if (count <= 0) {
            return;
        }
        const int next = (index + delta + count) % count;
        setCurrent(next);
        m_items[static_cast<std::size_t>(next)]->setFocus(Qt::OtherFocusReason);
    });
    return index;
}

void SettingsSidebar::addSeparator()
{
    auto *line = new QWidget(this);
    line->setObjectName(QStringLiteral("SidebarDivider"));
    line->setAttribute(Qt::WA_StyledBackground);
    line->setFixedHeight(1);
    auto *column = static_cast<QVBoxLayout *>(layout());
    column->insertSpacing(column->count() - 1, kDividerGap);
    column->insertWidget(column->count() - 1, line);
    column->insertSpacing(column->count() - 1, kDividerGap);
}

void SettingsSidebar::addSection(const QString &label)
{
    auto *title = new QLabel(label, this);
    title->setObjectName(QStringLiteral("SidebarSectionTitle"));
    title->setContentsMargins(14, 0, 0, 0);
    auto *column = static_cast<QVBoxLayout *>(layout());
    if (!m_items.empty()) {
        column->insertSpacing(column->count() - 1, kSectionTop);
    }
    column->insertWidget(column->count() - 1, title);
    column->insertSpacing(column->count() - 1, kSectionBottom);
}

void SettingsSidebar::setCurrent(int index)
{
    if (index < 0 || index >= static_cast<int>(m_items.size())) {
        return;
    }
    m_items[static_cast<std::size_t>(index)]->setChecked(true);
    if (index == m_current) {
        return;
    }
    const bool immediate = m_current < 0;
    m_current = index;
    animateIndicator(index, immediate);
    emit currentChanged(index);
}

void SettingsSidebar::animateIndicator(int index, bool immediate)
{
    if (index < 0 || index >= static_cast<int>(m_items.size())) {
        return;
    }
    if (layout()) {
        layout()->activate();
    }
    const QRect target = m_items[static_cast<std::size_t>(index)]->geometry();
    if (target.height() <= 0) {
        return;
    }
    m_indicatorH = target.height();
    m_indicatorAnim->stop();
    if (immediate || m_indicatorY < 0.0) {
        m_indicatorY = target.top();
        update();
        return;
    }
    m_indicatorAnim->setStartValue(m_indicatorY);
    m_indicatorAnim->setEndValue(static_cast<qreal>(target.top()));
    m_indicatorAnim->start();
}

void SettingsSidebar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_current >= 0) {
        animateIndicator(m_current, true);
    }
}

void SettingsSidebar::setItemVisible(int index, bool visible)
{
    if (index >= 0 && index < static_cast<int>(m_items.size())) {
        m_items[static_cast<std::size_t>(index)]->setVisible(visible);
    }
}

void SettingsSidebar::setBadge(int index, bool visible)
{
    if (index >= 0 && index < static_cast<int>(m_items.size())) {
        m_items[static_cast<std::size_t>(index)]->setBadge(visible);
    }
}

void SettingsSidebar::setDirty(int index, bool visible)
{
    if (index >= 0 && index < static_cast<int>(m_items.size())) {
        m_items[static_cast<std::size_t>(index)]->setDirty(visible);
    }
}

QRectF SettingsSidebar::versionCard() const
{
    return QRectF(kSide, height() - kCardBottom - kCardHeight, width() - 1 - kSide * 2,
                  kCardHeight);
}

void SettingsSidebar::paintEvent(QPaintEvent *)
{
    const Theme &theme = currentTheme();
    const SettingsPalette &s = theme.settings;
    QPainter painter(this);
    preparePainter(painter);
    painter.fillRect(rect(), s.sidebarFill);
    painter.fillRect(QRectF(width() - 1, 0, 1, height()), s.sidebarEdge);

    const QRectF logo(kSide + 4, kHeaderTop, kLogo, kLogo);
    painter.drawPixmap(logo.toRect(), QIcon(QStringLiteral(":/icon/Icon9.ico")).pixmap(kLogo, kLogo));
    painter.setFont(FontLoader::font(20, QFont::DemiBold));
    painter.setPen(theme.fontColor);
    painter.drawText(QRectF(logo.right() + kTitleGap, logo.top(), width() - logo.right(), kLogo),
                     Qt::AlignVCenter | Qt::AlignLeft, tr("Settings"));

    if (m_current >= 0 && m_indicatorY >= 0.0 && m_indicatorH > 0.0) {
        const QRectF pill(kSide + 0.5, m_indicatorY + 0.5, width() - 1 - kSide * 2 - 1.0,
                          m_indicatorH - 1.0);
        painter.fillPath(roundedPath(pill, SidebarItem::kRadius), s.subtleHoverFill);
        const QRectF bar(pill.left(), pill.center().y() - 9.0, 3.0, 18.0);
        painter.fillPath(roundedPath(bar, 1.5), theme.hoverColor);
    }

    const QRectF card = versionCard();
    painter.fillPath(roundedPath(card, kCardRadius), s.subtleFill);
    const qreal textLeft = card.left() + kCardPadX;
    const QRectF upper(textLeft, card.top() + 10, card.right() - textLeft, card.height() / 2 - 10);
    const QRectF lower(textLeft, card.center().y(), card.right() - textLeft, card.height() / 2 - 8);
    painter.setFont(FontLoader::font(12, QFont::Normal));
    painter.setPen(s.cardDescText);
    painter.drawText(upper, Qt::AlignLeft | Qt::AlignBottom, tr("App Version"));
    painter.setFont(FontLoader::font(15, QFont::Medium));
    painter.setPen(theme.fontColor);
    painter.drawText(lower, Qt::AlignLeft | Qt::AlignTop, m_version);
}

}  // namespace sky
