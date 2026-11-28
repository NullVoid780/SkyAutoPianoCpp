#pragma once

#include <QObject>

class QVariantAnimation;
class QWidget;

namespace sky {

/**
 * @brief Smoothly animates a target widget's width between collapsed and expanded bounds.
 */
class HorizontalExpand final : public QObject {
    Q_OBJECT

public:
    HorizontalExpand(QWidget *target, int collapsedWidth, int expandedWidth, int durationMs = 220,
                     QObject *parent = nullptr);

    void setRange(int collapsedWidth, int expandedWidth);
    void setExpanded(bool expanded, bool animated = true);
    bool isExpanded() const { return m_expanded; }
    bool isRunning() const;
    qreal progress() const { return m_progress; }
    int currentWidth() const;

signals:
    void progressChanged(qreal progress);
    void finished(bool expanded);

private:
    void applyProgress(qreal progress);

    QWidget *m_target;
    QVariantAnimation *m_anim;
    int m_collapsedWidth;
    int m_expandedWidth;
    int m_durationMs;
    qreal m_progress = 0.0;
    bool m_expanded = false;
};

}  // namespace sky
