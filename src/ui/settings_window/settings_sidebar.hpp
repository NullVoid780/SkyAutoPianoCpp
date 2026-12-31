#pragma once

#include <vector>

#include <QWidget>

class QVariantAnimation;

namespace sky {

class SidebarItem;

class SettingsSidebar final : public QWidget {
    Q_OBJECT

public:
    static constexpr int kWidth = 240;

    explicit SettingsSidebar(const QString &version, QWidget *parent = nullptr);

    int addItem(const QString &iconId, const QString &label);
    void addSeparator();
    void addSection(const QString &label);
    void setCurrent(int index);
    void setBadge(int index, bool visible);
    void setDirty(int index, bool visible);
    void setItemVisible(int index, bool visible);
    int current() const { return m_current; }

signals:
    void currentChanged(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QRectF versionCard() const;
    void animateIndicator(int index, bool immediate);

    QString m_version;
    std::vector<SidebarItem *> m_items;
    QVariantAnimation *m_indicatorAnim = nullptr;
    qreal m_indicatorY = -1.0;
    qreal m_indicatorH = 0.0;
    int m_current = -1;
};

}  // namespace sky
