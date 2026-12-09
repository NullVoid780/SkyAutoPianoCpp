#pragma once

#include <memory>

#include <QWidget>

#include "ui/core/easing.hpp"

class QTimer;
class QVariantAnimation;

namespace sky {

class BackdropBlur;

class DropOverlay final : public QWidget {
    Q_OBJECT

public:
    enum class Mode { Ready, Rejected };

    explicit DropOverlay(QWidget *window);
    ~DropOverlay() override;

    void present(Mode mode, int sheetCount, bool skipsOtherFiles);
    void confirm(int sheetCount);
    void dismiss();
    void syncToWindow();

    bool isPresented() const { return m_presented; }
    Mode mode() const { return m_mode; }
    bool isConfirmed() const { return m_confirmed; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVariantAnimation *makeAnimation(qreal *value);
    void animate(QVariantAnimation *animation, qreal from, qreal to, int durationMs, Easing easing);
    void syncMarch();
    QString title() const;
    QString subtitle() const;

    QWidget *m_window;
    std::unique_ptr<BackdropBlur> m_backdrop;
    QVariantAnimation *m_presence;
    QVariantAnimation *m_tone;
    QVariantAnimation *m_settle;
    QVariantAnimation *m_march;
    QTimer *m_hold;
    qreal m_presenceValue = 0;
    qreal m_toneValue = 0;
    qreal m_settleValue = 0;
    qreal m_marchValue = 0;
    Mode m_mode = Mode::Ready;
    int m_count = 0;
    bool m_skipsOthers = false;
    bool m_presented = false;
    bool m_confirmed = false;
};

}  // namespace sky
