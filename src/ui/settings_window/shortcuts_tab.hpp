#pragma once

#include <array>

#include <QWidget>

#include "model/config.hpp"

namespace sky {

class ShortcutEdit;
class ShortcutRow;

class ShortcutsTab final : public QWidget {
    Q_OBJECT

public:
    explicit ShortcutsTab(QWidget *parent = nullptr);

    void load(const Config &config);
    void collect(Config &config) const;
    void updateModified(const Config &saved);

private:
    std::array<ShortcutEdit *, 5> m_fields{};
    std::array<ShortcutRow *, 5> m_rows{};
};

}  // namespace sky
