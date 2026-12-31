#pragma once

#include <QPointer>
#include <QWidget>

#include "model/config.hpp"

namespace sky {

class ActionButton;
class ConfirmPopup;
class SelectBox;
class SettingsRow;
class ToggleSwitch;

class GeneralTab final : public QWidget {
    Q_OBJECT

public:
    explicit GeneralTab(QWidget *parent = nullptr);

    void load(const Config &config);
    void collect(Config &config) const;
    void updateModified(const Config &saved);
    void setLanguage(const QString &preference);
    // Legacy cleanup section: the description explains the current state
    // and the Remove action is only enabled when the removal gate is
    // open. Verification of the imported data runs automatically when
    // this page is shown (the application drives it), so there is
    // deliberately no manual verify action here.
    void setLegacyCleanup(const QString &title, const QString &description, bool removeEnabled,
                          bool busy, bool present);
    void setDetectionStatus(const QString &status, bool busy = false);

signals:
    void importRequested();
    void exportRequested();
    void legacyRemovalRequested();
    void quickStartRequested();
    void testDetectionRequested();
    void languageChosen(const QString &preference);
    void restartRequested();

private:
    ToggleSwitch *m_autoSave;
    ToggleSwitch *m_minimizeOnPlay;
    ToggleSwitch *m_pauseWhenUnfocused;
    ToggleSwitch *m_pauseWhenInstrumentClosed;
    ToggleSwitch *m_miniPlayer;
    SelectBox *m_playbackMode;
    SelectBox *m_language;
    SettingsRow *m_autoSaveRow = nullptr;
    SettingsRow *m_minimizeRow = nullptr;
    SettingsRow *m_miniPlayerRow = nullptr;
    SettingsRow *m_modeRow = nullptr;
    SettingsRow *m_pauseRow = nullptr;
    SettingsRow *m_instrumentRow = nullptr;
    SettingsRow *m_detectionRow = nullptr;
    ActionButton *m_testDetection = nullptr;
    QPointer<ConfirmPopup> m_confirm;

    void onLanguageChanged(int index);
};

}  // namespace sky
