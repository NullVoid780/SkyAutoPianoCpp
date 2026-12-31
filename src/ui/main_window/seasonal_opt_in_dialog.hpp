#pragma once

#include <vector>

#include <QString>
#include <QWidget>

#include "ui/core/overlay.hpp"

class QGridLayout;
class QLabel;
class QPushButton;
class QTimer;

namespace sky {

struct ThemeDefinition;

class SeasonalOptInDialog final : public Overlay {
    Q_OBJECT

public:
    explicit SeasonalOptInDialog(QWidget *window);

    void present();
    void presentPicker(const std::vector<ThemeDefinition> &themes);

signals:
    void decided(bool enable);
    void themeChosen(const QString &themeId, const std::vector<QString> &shownIds);

protected:
    QWidget *panel() const override { return m_panel; }
    QColor dimColor() const override;
    ShadowSpec panelShadow() const override;
    qreal panelRadius() const override { return 16; }
    QRect panelGeometry() const override;
    void paintPanel(QPainter &painter, const QRectF &rect) override;
    qreal backdropBlurRadius() const override { return 10; }
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void rebuildCards(const std::vector<ThemeDefinition> &themes, bool selectable,
                      int previewHeight);
    void selectCard(const QString &themeId);
    void applyTextAndStyles();
    void finish(bool enable);
    void finishPicker(const QString &themeId);
    void tick();

    QWidget *m_panel;
    QLabel *m_title;
    QLabel *m_subtitle;
    QWidget *m_grid;
    QGridLayout *m_gridLayout;
    QPushButton *m_decline;
    QPushButton *m_enable;
    QTimer *m_timer;
    std::vector<QWidget *> m_shots;
    std::vector<QString> m_shownIds;
    QString m_selectedId;
    bool m_pickerMode = false;
    bool m_answered = false;
};

}  // namespace sky
