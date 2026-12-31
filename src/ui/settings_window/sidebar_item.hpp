#pragma once

#include <QAbstractButton>

class QVariantAnimation;

namespace sky {

class HoverTracker;

class SidebarItem final : public QAbstractButton {
    Q_OBJECT

public:
    static constexpr qreal kRadius = 10;

    SidebarItem(const QString &iconId, const QString &label, QWidget *parent = nullptr);

    QSize sizeHint() const override;
    void setBadge(bool visible);
    void setDirty(bool visible);
    void setSharedIndicator(bool shared);

signals:
    void arrowMoved(int delta);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    QString m_iconId;
    HoverTracker *m_hover;
    QVariantAnimation *m_dotAnim = nullptr;
    qreal m_dotProgress = 0.0;
    bool m_keyboardFocus = false;
    bool m_badge = false;
    bool m_dirty = false;
    bool m_sharedIndicator = false;
};

}  // namespace sky
