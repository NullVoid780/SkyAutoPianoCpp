#pragma once

#include "ui/widgets/card_frame.hpp"

class QLabel;

namespace sky {

class ShortcutEdit;

class ShortcutRow final : public CardFrame {
    Q_OBJECT

public:
    ShortcutRow(const QString &iconId, const QString &label, QWidget *parent = nullptr);

    void setGroupCorners(bool roundTop, bool roundBottom, qreal radius);
    void setModified(bool modified);
    ShortcutEdit *field() const { return m_field; }

protected:
    void paintCard(QPainter &painter, const QRectF &body, qreal hover) override;
    qreal cornerRadius() const override { return 12; }

private:
    void refreshIcon();

    QString m_iconId;
    QLabel *m_icon;
    QLabel *m_label = nullptr;
    ShortcutEdit *m_field;
    bool m_roundTop = false;
    bool m_roundBottom = false;
    bool m_modified = false;
    qreal m_cornerRadius = 0.0;
};

}  // namespace sky
