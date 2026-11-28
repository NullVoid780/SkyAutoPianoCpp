#include "ui/animation/horizontal_expand.hpp"

#include <QVariantAnimation>
#include <QWidget>

#include <algorithm>
#include <cmath>

#include "ui/core/easing.hpp"

namespace sky {

HorizontalExpand::HorizontalExpand(QWidget *target, int collapsedWidth, int expandedWidth,
                                   int durationMs, QObject *parent)
    : QObject(parent), m_target(target), m_anim(new QVariantAnimation(this)),
      m_collapsedWidth(std::max(0, collapsedWidth)),
      m_expandedWidth(std::max(m_collapsedWidth, expandedWidth)), m_durationMs(durationMs) {
    m_anim->setEasingCurve(easingCurve(Easing::EaseOut));
    connect(m_anim, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { applyProgress(value.toReal()); });
    connect(m_anim, &QVariantAnimation::finished, this, [this] {
        applyProgress(m_expanded ? 1.0 : 0.0);
        emit finished(m_expanded);
    });
    applyProgress(0.0);
}

bool HorizontalExpand::isRunning() const {
    return m_anim->state() == QAbstractAnimation::Running;
}

int HorizontalExpand::currentWidth() const {
    const qreal span = static_cast<qreal>(m_expandedWidth - m_collapsedWidth);
    return std::max(0, static_cast<int>(std::lround(m_collapsedWidth + span * m_progress)));
}

void HorizontalExpand::applyProgress(qreal progress) {
    m_progress = std::clamp(progress, 0.0, 1.0);
    if (m_target) {
        const int width = currentWidth();
        m_target->setMinimumWidth(width);
        m_target->setMaximumWidth(width);
        m_target->updateGeometry();
    }
    emit progressChanged(m_progress);
}

void HorizontalExpand::setRange(int collapsedWidth, int expandedWidth) {
    m_collapsedWidth = std::max(0, collapsedWidth);
    m_expandedWidth = std::max(m_collapsedWidth, expandedWidth);
    if (!isRunning()) {
        applyProgress(m_expanded ? 1.0 : 0.0);
    }
}

void HorizontalExpand::setExpanded(bool expanded, bool animated) {
    const bool stateChanged = (m_expanded != expanded);
    if (!animated) {
        m_anim->stop();
        m_expanded = expanded;
        applyProgress(expanded ? 1.0 : 0.0);
        if (stateChanged) {
            emit finished(m_expanded);
        }
        return;
    }

    if (!stateChanged && (isRunning() || m_progress == (expanded ? 1.0 : 0.0))) {
        return;
    }

    m_expanded = expanded;
    const qreal start = m_progress;
    const qreal end = expanded ? 1.0 : 0.0;
    const qreal distance = std::abs(end - start);
    if (distance <= 0.001) {
        m_anim->stop();
        applyProgress(end);
        emit finished(m_expanded);
        return;
    }

    m_anim->stop();
    m_anim->setEasingCurve(easingCurve(expanded ? Easing::EaseOut : Easing::Ease));
    m_anim->setDuration(std::max(60, static_cast<int>(std::lround(m_durationMs * distance))));
    m_anim->setStartValue(start);
    m_anim->setEndValue(end);
    m_anim->start();
}

}  // namespace sky
