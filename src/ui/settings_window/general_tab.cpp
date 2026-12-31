#include "ui/settings_window/general_tab.hpp"

#include <QSignalBlocker>
#include <QVBoxLayout>

#include "core/translator.hpp"
#include "ui/settings_window/settings_group.hpp"
#include "ui/settings_window/tab_header.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/action_button.hpp"
#include "ui/widgets/confirm_popup.hpp"
#include "ui/widgets/select_box.hpp"
#include "ui/widgets/settings_row.hpp"
#include "ui/widgets/toggle_switch.hpp"

namespace sky {

namespace {

constexpr int kHeaderGap = 20;
constexpr int kGroupGap = 22;

const char *languageName(const char *code) {
    const QLatin1String id(code);
    if (id == QLatin1String("en")) {
        return trNoop("English");
    }
    if (id == QLatin1String("vi")) {
        return trNoop("Vietnamese");
    }
    if (id == QLatin1String("zh_CN")) {
        return trNoop("Chinese (Simplified)");
    }
    if (id == QLatin1String("ja")) {
        return trNoop("Japanese");
    }
    return trNoop("Spanish");
}

}  // namespace

GeneralTab::GeneralTab(QWidget *parent)
    : QWidget(parent), m_autoSave(new ToggleSwitch(this)), m_minimizeOnPlay(new ToggleSwitch(this)),
      m_pauseWhenUnfocused(new ToggleSwitch(this)), m_pauseWhenInstrumentClosed(new ToggleSwitch(this)),
      m_miniPlayer(new ToggleSwitch(this)),
      m_playbackMode(new SelectBox(this)),
      m_language(new SelectBox(this)) {
    auto *header = new TabHeader(
        QStringLiteral("sliders"), [] { return currentTheme().settings.navIconSliders; },
        tr("General Settings"), tr("Configure basic application behavior and preferences"), this);
    auto *importButton =
        new ActionButton(ActionButton::Kind::Subtle, QStringLiteral("upload"), tr("Import"));
    auto *exportButton =
        new ActionButton(ActionButton::Kind::Subtle, QStringLiteral("download"), tr("Export"));
    header->addAction(importButton);
    header->addAction(exportButton);

    m_playbackMode->addOption(tr("Lite"), tr("Lighter on weak PCs, may drift a few ms"));
    m_playbackMode->addOption(tr("Strict"), tr("Most accurate timing, uses more CPU"));
    m_playbackMode->setAccessibleName(tr("Playback Mode"));

    m_autoSaveRow = new SettingsRow(QStringLiteral("save"), tr("Auto Save Settings"),
                                    tr("Save your changes by itself when you close Settings."),
                                    m_autoSave, this);
    m_minimizeRow =
        new SettingsRow(QStringLiteral("dash-lg"), tr("Minimize on Play"),
                        tr("Minimize the window when playback starts."), m_minimizeOnPlay, this);
    m_pauseRow =
        new SettingsRow(QStringLiteral("pause-fill"), tr("Pause When Sky Isn't in Front"),
                        tr("Wait for the game before playing, and pause if you switch to another "
                           "window so keys never type into it."),
                        m_pauseWhenUnfocused, this);
    m_instrumentRow = new SettingsRow(
        QStringLiteral("music-note-list"), tr("Pause When the Instrument Is Closed"),
        tr("Only press keys while the instrument is open in Sky. Opening chat or a menu pauses "
           "the song, and it carries on when the instrument is back."),
        m_pauseWhenInstrumentClosed, this);
    m_instrumentRow->setBadge(tr("Beta"));
    m_testDetection =
        new ActionButton(ActionButton::Kind::Subtle, QStringLiteral("eye"), tr("Test"), this);
    m_detectionRow = new SettingsRow(
        QStringLiteral("info-circle"), tr("Instrument Detection"),
        tr("Beta: this feature doesn't work properly yet. You can still turn it on above or "
           "click Test to try it."),
        m_testDetection, this);
    m_detectionRow->setBadge(tr("Beta"));
    m_miniPlayerRow = new SettingsRow(
        QStringLiteral("play-circle"), tr("Floating Mini Player"),
        tr("Keep a small player above other windows while a song is picked. It never takes "
           "keyboard focus from Sky."),
        m_miniPlayer, this);
    m_modeRow =
        new SettingsRow(QStringLiteral("music-note-beamed"), tr("Playback Mode"),
                        tr("Choose how notes are timed while a song plays."), m_playbackMode, this);
    m_language->addOption(tr("Follow Windows"), tr("Use the same language as Windows"));
    for (const LanguageInfo &language : supportedLanguages()) {
        m_language->addOption(QString::fromUtf8(language.nativeName),
                              tr(languageName(language.code)));
    }
    m_language->setAccessibleName(tr("Language"));
    auto *languageRow = new SettingsRow(
        QStringLiteral("translate"), tr("Language"),
        tr("Choose the language of the app. It restarts to switch."), m_language, this);

    auto *quickStartButton = new ActionButton(ActionButton::Kind::Subtle,
                                              QStringLiteral("arrow-clockwise"), tr("Run again"));
    auto *quickStart =
        new SettingsRow(QStringLiteral("lightbulb"), tr("Quick Start"),
                        tr("Go through the first-time setup again."), quickStartButton, this);

    auto *appGroup = new SettingsGroup(tr("Application"), this);
    appGroup->addRows({languageRow, m_autoSaveRow, m_minimizeRow, m_miniPlayerRow});

    auto *playbackGroup = new SettingsGroup(tr("Playback"), this);
    playbackGroup->addRows({m_modeRow, m_pauseRow, m_instrumentRow, m_detectionRow});

    auto *setupGroup = new SettingsGroup(tr("Setup"), this);
    setupGroup->addRow(quickStart);

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(header);
    column->addSpacing(kHeaderGap);
    column->addWidget(appGroup);
    column->addSpacing(kGroupGap);
    column->addWidget(playbackGroup);
    column->addSpacing(kGroupGap);
    column->addWidget(setupGroup);
    column->addStretch();

    connect(importButton, &QAbstractButton::clicked, this, &GeneralTab::importRequested);
    connect(exportButton, &QAbstractButton::clicked, this, &GeneralTab::exportRequested);
    connect(quickStartButton, &QAbstractButton::clicked, this, &GeneralTab::quickStartRequested);
    connect(m_testDetection, &QAbstractButton::clicked, this, &GeneralTab::testDetectionRequested);
    connect(m_language, &SelectBox::currentIndexChanged, this, &GeneralTab::onLanguageChanged);
}

void GeneralTab::setDetectionStatus(const QString &status, bool busy)
{
    if (m_detectionRow) {
        m_detectionRow->setDescription(status);
    }
    if (m_testDetection) {
        m_testDetection->setBusy(busy, tr("Checking..."));
    }
}

void GeneralTab::setLegacyCleanup(const QString &, const QString &, bool, bool, bool) {}

void GeneralTab::setLanguage(const QString &preference) {
    int index = 0;
    const auto &languages = supportedLanguages();
    for (std::size_t i = 0; i < languages.size(); ++i) {
        if (preference == QLatin1String(languages[i].code)) {
            index = static_cast<int>(i) + 1;
        }
    }
    const QSignalBlocker blocker(m_language);
    m_language->setCurrentIndex(index);
}

void GeneralTab::onLanguageChanged(int index) {
    const auto &languages = supportedLanguages();
    const QString preference =
        index <= 0 || index > static_cast<int>(languages.size())
            ? QString()
            : QString::fromLatin1(languages[static_cast<std::size_t>(index - 1)].code);
    emit languageChosen(preference);
    if (resolveLanguage(preference) == currentLanguage()) {
        return;
    }
    if (!m_confirm) {
        m_confirm = new ConfirmPopup(window());
    }
    QPointer<GeneralTab> self(this);
    m_confirm->ask(tr("Restart Sky Auto Piano now to switch the language?"), [self] {
        if (self) {
            emit self->restartRequested();
        }
    });
}

void GeneralTab::load(const Config &config) {
    m_autoSave->setCheckedImmediately(config.panel.autoSave);
    m_minimizeOnPlay->setCheckedImmediately(config.panel.minimizeOnPlay);
    m_pauseWhenUnfocused->setCheckedImmediately(config.panel.pauseWhenUnfocused);
    m_pauseWhenInstrumentClosed->setCheckedImmediately(config.panel.pauseWhenInstrumentClosed);
    m_miniPlayer->setCheckedImmediately(config.panel.miniPlayer);
    const QSignalBlocker blocker(m_playbackMode);
    m_playbackMode->setCurrentIndex(config.panel.playbackMode == PlaybackMode::Strict ? 1 : 0);
}

void GeneralTab::collect(Config &config) const {
    config.panel.autoSave = m_autoSave->isChecked();
    config.panel.minimizeOnPlay = m_minimizeOnPlay->isChecked();
    config.panel.pauseWhenUnfocused = m_pauseWhenUnfocused->isChecked();
    config.panel.pauseWhenInstrumentClosed = m_pauseWhenInstrumentClosed->isChecked();
    config.panel.miniPlayer = m_miniPlayer->isChecked();
    config.panel.playbackMode =
        m_playbackMode->currentIndex() == 1 ? PlaybackMode::Strict : PlaybackMode::Lite;
}

void GeneralTab::updateModified(const Config &saved) {
    const PlaybackMode mode =
        m_playbackMode->currentIndex() == 1 ? PlaybackMode::Strict : PlaybackMode::Lite;
    m_autoSaveRow->setModified(m_autoSave->isChecked() != saved.panel.autoSave);
    m_minimizeRow->setModified(m_minimizeOnPlay->isChecked() != saved.panel.minimizeOnPlay);
    m_miniPlayerRow->setModified(m_miniPlayer->isChecked() != saved.panel.miniPlayer);
    m_modeRow->setModified(mode != saved.panel.playbackMode);
    m_pauseRow->setModified(m_pauseWhenUnfocused->isChecked() != saved.panel.pauseWhenUnfocused);
    m_instrumentRow->setModified(m_pauseWhenInstrumentClosed->isChecked() !=
                                 saved.panel.pauseWhenInstrumentClosed);
}

}  // namespace sky
