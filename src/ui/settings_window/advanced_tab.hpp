#pragma once

#include <QWidget>

#include "model/config.hpp"

namespace sky {

class SelectBox;
class ToggleSwitch;

class AdvancedTab final : public QWidget {
    Q_OBJECT

public:
    explicit AdvancedTab(QWidget *parent = nullptr);

    void load(const Config &config);
    void collect(Config &config) const;

signals:
    void logFolderRequested();
    void resetRequested();

private:
    SelectBox *m_pressLength;
    SelectBox *m_chordSpread;
    ToggleSwitch *m_onlyInSky;
    SelectBox *m_keepLogs;
    SelectBox *m_keepCrashes;
};

}  // namespace sky
