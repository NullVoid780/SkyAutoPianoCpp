#pragma once

#include <QWidget>

#include "model/config.hpp"
#include "ui/settings_window/update_overview_card.hpp"

namespace sky {

class ActionButton;
class SettingsRow;
class ToggleSwitch;

class UpdatesTab final : public QWidget {
    Q_OBJECT

public:
    explicit UpdatesTab(const QString &currentVersion, QWidget *parent = nullptr);

    void load(const Config &config);
    void collect(Config &config) const;
    void updateModified(const Config &saved);
    void setBlockUpdates(bool blocked);
    void setChecking(bool checking);
    void showResult(UpdateOverviewCard::State state, const QString &latestVersion = QString());

signals:
    void blockUpdatesToggled(bool blocked);
    void checkRequested();
    void communityRequested();
    void whatsNewRequested();

private:
    UpdateOverviewCard *m_overview;
    ToggleSwitch *m_automatic;
    SettingsRow *m_automaticRow = nullptr;
    ActionButton *m_check;
    bool m_checking = false;
};

}  // namespace sky
