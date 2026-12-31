#pragma once

#include <functional>

#include <QColor>
#include <QWidget>

class QLabel;
class QVariantAnimation;

namespace sky {

class HoverTracker;

class SettingsRow final : public QWidget {
    Q_OBJECT

public:
    SettingsRow(const QString &iconId, const QString &title, const QString &description, QWidget *control,
                QWidget *parent = nullptr);

    void setIconTile(std::function<QColor()> fill, std::function<QColor()> glyph);
    void setDescription(const QString &description);
    void setTitle(const QString &title);
    void setCompact(bool compact);
    void setGroupCorners(bool roundTop, bool roundBottom, qreal radius);
    void setModified(bool modified);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_iconId;
    std::function<QColor()> m_tileFill;
    std::function<QColor()> m_tileGlyph;
    QWidget *m_iconSpace;
    QLabel *m_title;
    QLabel *m_description;
    HoverTracker *m_hover = nullptr;
    QVariantAnimation *m_modifiedAnim = nullptr;
    qreal m_modifiedProgress = 0.0;
    bool m_compact = false;
    bool m_modified = false;
    bool m_roundTop = false;
    bool m_roundBottom = false;
    qreal m_cornerRadius = 0.0;
};

}  // namespace sky
