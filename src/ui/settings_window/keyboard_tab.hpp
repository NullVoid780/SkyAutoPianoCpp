#pragma once

#include <array>

#include <QWidget>

#include "model/config.hpp"
#include "model/key_table.hpp"

class QLabel;

namespace sky {

class KeyCap;
class SettingCard;
class ToggleSwitch;

class KeyboardTab final : public QWidget {
    Q_OBJECT

public:
    explicit KeyboardTab(QWidget *parent = nullptr);

    void load(const Config &config);
    void collect(Config &config) const;
    void updateModified(const Config &saved);

private:
    void refreshTipIcon();

    std::array<KeyCap *, kSkyKeyCount> m_caps{};
    ToggleSwitch *m_customKeyboard;
    SettingCard *m_card = nullptr;
    QLabel *m_tipIcon;
};

}  // namespace sky
