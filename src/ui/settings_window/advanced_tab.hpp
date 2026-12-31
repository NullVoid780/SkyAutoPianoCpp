#pragma once

#include <QWidget>

#include "model/config.hpp"

namespace sky {

class SelectBox;
class SettingsRow;
class ToggleSwitch;

class AdvancedTab final : public QWidget {
    Q_OBJECT

public:
    explicit AdvancedTab(QWidget *parent = nullptr);

    void load(const Config &config);
    void collect(Config &config) const;
    void updateModified(const Config &saved);

signals:
    void logFolderRequested();
    void resetRequested();

private:
    SelectBox *m_pressLength;
    SelectBox *m_chordSpread;
    ToggleSwitch *m_onlyInSky;
    SelectBox *m_keepLogs;
    SelectBox *m_keepCrashes;
    SettingsRow *m_pressRow = nullptr;
    SettingsRow *m_chordRow = nullptr;
    SettingsRow *m_onlyInSkyRow = nullptr;
    SettingsRow *m_keepLogsRow = nullptr;
    SettingsRow *m_keepCrashesRow = nullptr;
};

}  // namespace sky
