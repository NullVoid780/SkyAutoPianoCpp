#pragma once

#include <QWidget>

class QVariantAnimation;

namespace sky {

/**
 * @brief Smoothly expands and collapses a child widget vertically.
 *
 * Unlocks height constraints when fully expanded so responsive child layouts
 * adapt freely to width changes, and hides at zero height when collapsed.
 */
class ExpandReveal final : public QWidget {
    Q_OBJECT

public:
    explicit ExpandReveal(QWidget *content, int durationMs = 220, QWidget *parent = nullptr);

    void setExpanded(bool expanded, bool animated = true);
    bool isExpanded() const { return m_expanded; }
    qreal progress() const { return m_progress; }
    QWidget *content() const { return m_content; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void expandedChanged(bool expanded);

private:
    int measureContentHeight() const;
    void applyProgress(qreal progress);
    void syncRestingConstraints();

    QWidget *m_content;
    QVariantAnimation *m_anim;
    int m_durationMs;
    int m_targetHeight = 0;
    qreal m_progress = 0.0;
    bool m_expanded = false;
};

}  // namespace sky
