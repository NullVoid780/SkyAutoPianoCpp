#include "ui/settings_window/shortcuts_tab.hpp"

#include <QVBoxLayout>

#include "core/translator.hpp"
#include "core/string_utils.hpp"
#include "ui/settings_window/settings_group.hpp"
#include "ui/settings_window/shortcut_edit.hpp"
#include "ui/settings_window/shortcut_row.hpp"
#include "ui/settings_window/tab_header.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

namespace {

constexpr int kHeaderGap = 20;
constexpr int kBottomGap = 20;
constexpr qreal kFieldRadius = 8;

}  // namespace

ShortcutsTab::ShortcutsTab(QWidget *parent) : QWidget(parent)
{
    auto *header = new TabHeader(QStringLiteral("lightning"), [] { return currentTheme().settings.navIconLightning; },
                                 tr("Keyboard Shortcuts"),
                                 tr("Configure global shortcuts for quick access to features"), this);

    struct RowSpec {
        const char *icon;
        const char *label;
        int field;
    };
    constexpr std::array<RowSpec, 6> kRows = {{
        {"skip-backward", trNoop("Previous Song"), 0},
        {"play-circle", trNoop("Play Current Song"), 1},
        {"skip-forward", trNoop("Next Song"), 2},
        {"eye", trNoop("Show/Hide App"), -1},
        {"speedometer2", trNoop("Increase Speed"), 3},
        {"speedometer", trNoop("Decrease Speed"), 4},
    }};

    auto *playbackGroup = new SettingsGroup(tr("Playback"), this);
    auto *windowGroup = new SettingsGroup(tr("Window"), this);
    for (const RowSpec &spec : kRows) {
        SettingsGroup *target = spec.field < 0 ? windowGroup : playbackGroup;
        auto *row = new ShortcutRow(QString::fromLatin1(spec.icon), tr(spec.label), target);
        ShortcutEdit *field = row->field();
        if (spec.field < 0) {
            field->setText(QStringLiteral("Alt+Tab"));
            field->setCaptureEnabled(false);
        } else {
            m_fields[static_cast<std::size_t>(spec.field)] = field;
            m_rows[static_cast<std::size_t>(spec.field)] = row;
            row->addChildShadow(field, kFieldRadius, [field]() -> std::optional<ShadowSpec> {
                if (!field->hasFocus()) {
                    return std::nullopt;
                }
                return ShadowSpec{3, {0, 0}, currentTheme().settings.shortcutRing};
            });
        }
        target->addRow(row);
    }

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(header);
    column->addSpacing(kHeaderGap);
    column->addWidget(playbackGroup);
    column->addSpacing(22);
    column->addWidget(windowGroup);
    column->addSpacing(kBottomGap);
    column->addStretch();
}

void ShortcutsTab::load(const Config &config)
{
    const ShortcutConfig &s = config.shortcut;
    const std::array<const std::string *, 5> values = {&s.pre, &s.play, &s.next, &s.increaseSpeed, &s.decreaseSpeed};
    for (std::size_t i = 0; i < m_fields.size(); ++i) {
        m_fields[i]->setText(toQString(*values[i]));
    }
}

void ShortcutsTab::collect(Config &config) const
{
    ShortcutConfig &s = config.shortcut;
    const std::array<std::string *, 5> values = {&s.pre, &s.play, &s.next, &s.increaseSpeed, &s.decreaseSpeed};
    for (std::size_t i = 0; i < m_fields.size(); ++i) {
        *values[i] = std::string(trimJs(fromQString(m_fields[i]->text())));
    }
}

void ShortcutsTab::updateModified(const Config &saved)
{
    const ShortcutConfig &s = saved.shortcut;
    const std::array<const std::string *, 5> values = {&s.pre, &s.play, &s.next, &s.increaseSpeed, &s.decreaseSpeed};
    for (std::size_t i = 0; i < m_fields.size(); ++i) {
        const std::string current(trimJs(fromQString(m_fields[i]->text())));
        if (m_rows[i]) {
            m_rows[i]->setModified(current != *values[i]);
        }
    }
}

}  // namespace sky
