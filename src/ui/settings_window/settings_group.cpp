#include "ui/settings_window/settings_group.hpp"

#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include "ui/render/paint_utils.hpp"
#include "ui/settings_window/shortcut_row.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/settings_row.hpp"

namespace sky {

namespace {

constexpr int kTitleGap = 10;
constexpr int kDividerInset = 18;
constexpr qreal kPanelRadius = 12;

class SectionPanel final : public QWidget {
public:
    explicit SectionPanel(QWidget *parent) : QWidget(parent)
    {
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const SettingsPalette &s = currentTheme().settings;
        QPainter painter(this);
        preparePainter(painter);
        const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QPainterPath path = roundedPath(frame, kPanelRadius);
        painter.fillPath(path, s.cardFill);
        painter.setPen(QPen(s.cardBorder, 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
    }
};

class RowDivider final : public QWidget {
public:
    explicit RowDivider(QWidget *parent) : QWidget(parent)
    {
        setFixedHeight(1);
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] { update(); });
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(QRect(kDividerInset, 0, std::max(0, width() - kDividerInset * 2), 1),
                         currentTheme().settings.cardBorder);
    }
};

}  // namespace

SettingsGroup::SettingsGroup(const QString &title, QWidget *parent)
    : QWidget(parent), m_card(new SectionPanel(this)), m_cardLayout(new QVBoxLayout(m_card))
{
    m_card->setObjectName(QStringLiteral("SettingsGroupCard"));
    m_cardLayout->setContentsMargins(0, 0, 0, 0);
    m_cardLayout->setSpacing(0);

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    if (!title.isEmpty()) {
        auto *label = new QLabel(title, this);
        label->setObjectName(QStringLiteral("ThemeGroupTitle"));
        label->setContentsMargins(2, 0, 0, 0);
        column->addWidget(label);
        column->addSpacing(kTitleGap);
    }
    column->addWidget(m_card);
}

void SettingsGroup::addRow(QWidget *row)
{
    if (!row) {
        return;
    }
    if (auto *settingsRow = qobject_cast<SettingsRow *>(row)) {
        settingsRow->setCompact(true);
    }
    if (!m_rows.empty()) {
        m_cardLayout->addWidget(new RowDivider(m_card));
    }
    row->setParent(m_card);
    m_cardLayout->addWidget(row);
    m_rows.push_back(row);
    updateRowCorners();
}

void SettingsGroup::updateRowCorners()
{
    const std::size_t count = m_rows.size();
    for (std::size_t i = 0; i < count; ++i) {
        const bool isFirst = i == 0;
        const bool isLast = i + 1 == count;
        if (auto *settingsRow = qobject_cast<SettingsRow *>(m_rows[i])) {
            settingsRow->setGroupCorners(isFirst, isLast, kPanelRadius);
        } else if (auto *shortcutRow = qobject_cast<ShortcutRow *>(m_rows[i])) {
            shortcutRow->setGroupCorners(isFirst, isLast, kPanelRadius);
        }
    }
}

void SettingsGroup::addRows(std::initializer_list<QWidget *> rows)
{
    for (QWidget *row : rows) {
        addRow(row);
    }
}

}  // namespace sky
