#include "ui/settings_window/advanced_tab.hpp"

#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cstdlib>

#include "core/translator.hpp"
#include "ui/settings_window/settings_group.hpp"
#include "ui/settings_window/tab_header.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/action_button.hpp"
#include "ui/widgets/select_box.hpp"
#include "ui/widgets/settings_row.hpp"
#include "ui/widgets/toggle_switch.hpp"

namespace sky {

namespace {

constexpr int kHeaderGap = 20;
constexpr int kGroupGap = 22;

constexpr std::array<int, 6> kPressOptions = {AdvancedConfig::kAutomatic, 20, 30, 45, 60, 80};
constexpr std::array<int, 6> kChordOptions = {AdvancedConfig::kAutomatic, 0, 3, 6, 10, 15};
constexpr std::array<int, 4> kKeepOptions = {5, AdvancedConfig::kDefaultKept, 20, 50};

template <std::size_t N>
int closestIndex(const std::array<int, N> &options, int value) {
    int best = 0;
    for (std::size_t i = 0; i < N; ++i) {
        if (options[i] == value) {
            return static_cast<int>(i);
        }
        if (options[i] >= 0 && value >= 0 &&
            std::abs(options[i] - value) <
                std::abs(options[static_cast<std::size_t>(best)] - value)) {
            best = static_cast<int>(i);
        }
    }
    return best;
}

template <std::size_t N>
int optionAt(const std::array<int, N> &options, int index) {
    return options[static_cast<std::size_t>(std::clamp(index, 0, static_cast<int>(N) - 1))];
}

}  // namespace

AdvancedTab::AdvancedTab(QWidget *parent)
    : QWidget(parent), m_pressLength(new SelectBox(this)), m_chordSpread(new SelectBox(this)),
      m_onlyInSky(new ToggleSwitch(this)), m_keepLogs(new SelectBox(this)),
      m_keepCrashes(new SelectBox(this)) {
    auto *header = new TabHeader(
        QStringLiteral("gear-fill"), [] { return currentTheme().hoverColor; },
        tr("Advanced Settings"), tr("Extra options for playback and troubleshooting."), this);

    for (int value : kPressOptions) {
        if (value == AdvancedConfig::kAutomatic) {
            m_pressLength->addOption(tr("Automatic"), tr("25 ms in Strict, 35 ms in Lite"));
        } else {
            m_pressLength->addOption(tr("%1 ms").arg(value));
        }
    }
    m_pressLength->setAccessibleName(tr("Key Press Length"));
    for (int value : kChordOptions) {
        if (value == AdvancedConfig::kAutomatic) {
            m_chordSpread->addOption(tr("Automatic"), tr("3 ms in Strict, none in Lite"));
        } else if (value == 0) {
            m_chordSpread->addOption(tr("Off"), tr("All keys at once"));
        } else {
            m_chordSpread->addOption(tr("%1 ms").arg(value));
        }
    }
    m_chordSpread->setAccessibleName(tr("Chord Spread"));

    m_pressRow = new SettingsRow(
        QStringLiteral("keyboard"), tr("Key Press Length"),
        tr("How long each key stays pressed. Try a longer time if notes get skipped."),
        m_pressLength, this);
    m_chordRow =
        new SettingsRow(QStringLiteral("music-note-list"), tr("Chord Spread"),
                        tr("Press chord keys slightly apart. Helps when a chord misses a note."),
                        m_chordSpread, this);
    m_onlyInSkyRow =
        new SettingsRow(QStringLiteral("shield-check"), tr("Shortcuts Only in Sky"),
                        tr("Turn shortcuts off while you're using other apps."), m_onlyInSky, this);
    auto *logsButton =
        new ActionButton(ActionButton::Kind::Subtle, QStringLiteral("folder2"), tr("Open folder"));
    auto *logs = new SettingsRow(QStringLiteral("folder2"), tr("Log Files"),
                                 tr("Open the folder with the app's logs."), logsButton, this);
    for (int value : kKeepOptions) {
        const QString hint = value == AdvancedConfig::kDefaultKept ? tr("Default") : QString();
        m_keepLogs->addOption(tr("%1 files").arg(value), hint);
        m_keepCrashes->addOption(tr("%1 reports").arg(value), hint);
    }
    m_keepLogs->setAccessibleName(tr("Log Files to Keep"));
    m_keepCrashes->setAccessibleName(tr("Crash Reports to Keep"));
    m_keepLogsRow = new SettingsRow(QStringLiteral("list"), tr("Log Files to Keep"),
                                    tr("Older log files are deleted."), m_keepLogs, this);
    m_keepCrashesRow =
        new SettingsRow(QStringLiteral("bug"), tr("Crash Reports to Keep"),
                        tr("Older crash reports are deleted."), m_keepCrashes, this);
    auto *resetButton = new ActionButton(ActionButton::Kind::Subtle,
                                         QStringLiteral("arrow-counterclockwise"), tr("Reset"));
    auto *reset = new SettingsRow(
        QStringLiteral("arrow-counterclockwise"), tr("Reset All Settings"),
        tr("Go back to the default settings. Your songs, playlists and themes are kept."),
        resetButton, this);

    auto *timingGroup = new SettingsGroup(tr("Playback Timing"), this);
    timingGroup->addRows({m_pressRow, m_chordRow});

    auto *shortcutGroup = new SettingsGroup(tr("Shortcuts"), this);
    shortcutGroup->addRow(m_onlyInSkyRow);

    auto *troubleGroup = new SettingsGroup(tr("Troubleshooting"), this);
    troubleGroup->addRows({logs, m_keepLogsRow, m_keepCrashesRow, reset});

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(header);
    column->addSpacing(kHeaderGap);
    column->addWidget(timingGroup);
    column->addSpacing(kGroupGap);
    column->addWidget(shortcutGroup);
    column->addSpacing(kGroupGap);
    column->addWidget(troubleGroup);
    column->addStretch();

    connect(logsButton, &QAbstractButton::clicked, this, &AdvancedTab::logFolderRequested);
    connect(resetButton, &QAbstractButton::clicked, this, &AdvancedTab::resetRequested);
}

void AdvancedTab::load(const Config &config) {
    const AdvancedConfig &advanced = config.advanced;
    {
        const QSignalBlocker blocker(m_pressLength);
        m_pressLength->setCurrentIndex(closestIndex(kPressOptions, advanced.pressMs));
    }
    {
        const QSignalBlocker blocker(m_chordSpread);
        m_chordSpread->setCurrentIndex(closestIndex(kChordOptions, advanced.chordSpreadMs));
    }
    m_onlyInSky->setCheckedImmediately(advanced.shortcutsOnlyInSky);
    {
        const QSignalBlocker blocker(m_keepLogs);
        m_keepLogs->setCurrentIndex(closestIndex(kKeepOptions, advanced.keepLogFiles));
    }
    {
        const QSignalBlocker blocker(m_keepCrashes);
        m_keepCrashes->setCurrentIndex(closestIndex(kKeepOptions, advanced.keepCrashReports));
    }
}

void AdvancedTab::collect(Config &config) const {
    config.advanced.pressMs = optionAt(kPressOptions, m_pressLength->currentIndex());
    config.advanced.chordSpreadMs = optionAt(kChordOptions, m_chordSpread->currentIndex());
    config.advanced.shortcutsOnlyInSky = m_onlyInSky->isChecked();
    config.advanced.keepLogFiles = optionAt(kKeepOptions, m_keepLogs->currentIndex());
    config.advanced.keepCrashReports = optionAt(kKeepOptions, m_keepCrashes->currentIndex());
}

void AdvancedTab::updateModified(const Config &saved) {
    const AdvancedConfig &s = saved.advanced;
    m_pressRow->setModified(optionAt(kPressOptions, m_pressLength->currentIndex()) != s.pressMs);
    m_chordRow->setModified(optionAt(kChordOptions, m_chordSpread->currentIndex()) !=
                            s.chordSpreadMs);
    m_onlyInSkyRow->setModified(m_onlyInSky->isChecked() != s.shortcutsOnlyInSky);
    m_keepLogsRow->setModified(optionAt(kKeepOptions, m_keepLogs->currentIndex()) !=
                               s.keepLogFiles);
    m_keepCrashesRow->setModified(optionAt(kKeepOptions, m_keepCrashes->currentIndex()) !=
                                  s.keepCrashReports);
}

}  // namespace sky
