#pragma once

#include <initializer_list>
#include <vector>

#include <QString>
#include <QWidget>

class QVBoxLayout;

namespace sky {

class SettingsGroup final : public QWidget {
    Q_OBJECT

public:
    explicit SettingsGroup(const QString &title = QString(), QWidget *parent = nullptr);

    void addRow(QWidget *row);
    void addRows(std::initializer_list<QWidget *> rows);

private:
    void updateRowCorners();

    QWidget *m_card;
    QVBoxLayout *m_cardLayout;
    std::vector<QWidget *> m_rows;
};

}  // namespace sky
