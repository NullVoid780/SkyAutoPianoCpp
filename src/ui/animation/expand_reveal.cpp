#include "ui/animation/expand_reveal.hpp"

#include <QVBoxLayout>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>

#include "ui/core/easing.hpp"

namespace sky {

ExpandReveal::ExpandReveal(QWidget *content, int durationMs, QWidget *parent)
    : QWidget(parent), m_content(content), m_anim(new QVariantAnimation(this)),
      m_durationMs(durationMs) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setContentsMargins(0, 0, 0, 0);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (m_content) {
        m_content->setParent(this);
        layout->addWidget(m_content);
    }

    m_anim->setEasingCurve(easingCurve(Easing::EaseOut));
    connect(m_anim, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { applyProgress(value.toReal()); });
    connect(m_anim, &QVariantAnimation::finished, this, [this] {
        m_progress = m_expanded ? 1.0 : 0.0;
        syncRestingConstraints();
        emit expandedChanged(m_expanded);
    });

    setExpanded(false, false);
}

int ExpandReveal::measureContentHeight() const {
    if (!m_content) {
        return 0;
    }
    int probeWidth = width();
    if (probeWidth <= 0 && parentWidget()) {
        probeWidth = parentWidget()->width();
    }
    if (probeWidth > 0 && m_content->hasHeightForWidth()) {
        return std::max(0, m_content->heightForWidth(probeWidth));
    }
    if (m_content->layout()) {
        m_content->layout()->activate();
    }
    return std::max(0, m_content->sizeHint().height());
}

void ExpandReveal::applyProgress(qreal progress) {
    m_progress = std::clamp(progress, 0.0, 1.0);
    const int currentHeight =
        std::max(0, static_cast<int>(std::lround(m_targetHeight * m_progress)));
    setMinimumHeight(currentHeight);
    setMaximumHeight(currentHeight);
    updateGeometry();
}

void ExpandReveal::syncRestingConstraints() {
    if (m_expanded) {
        setMinimumHeight(0);
        setMaximumHeight(QWIDGETSIZE_MAX);
        show();
    } else {
        setMinimumHeight(0);
        setMaximumHeight(0);
        hide();
    }
    updateGeometry();
}

void ExpandReveal::setExpanded(bool expanded, bool animated) {
    const bool stateChanged = (m_expanded != expanded);
    if (!animated) {
        m_anim->stop();
        m_expanded = expanded;
        m_progress = expanded ? 1.0 : 0.0;
        syncRestingConstraints();
        if (stateChanged) {
            emit expandedChanged(m_expanded);
        }
        return;
    }

    if (!stateChanged && ((m_anim->state() == QAbstractAnimation::Running) ||
                          m_progress == (expanded ? 1.0 : 0.0))) {
        return;
    }

    m_expanded = expanded;
    const qreal start = m_progress;
    const qreal end = expanded ? 1.0 : 0.0;
    const qreal distance = std::abs(end - start);
    if (distance <= 0.001) {
        m_anim->stop();
        m_progress = end;
        syncRestingConstraints();
        emit expandedChanged(m_expanded);
        return;
    }

    m_targetHeight = expanded ? measureContentHeight() : std::max(height(), measureContentHeight());
    if (m_targetHeight <= 0) {
        m_anim->stop();
        m_progress = end;
        syncRestingConstraints();
        emit expandedChanged(m_expanded);
        return;
    }

    if (expanded) {
        show();
    }
    m_anim->stop();
    m_anim->setEasingCurve(easingCurve(expanded ? Easing::EaseOut : Easing::Ease));
    m_anim->setDuration(std::max(60, static_cast<int>(std::lround(m_durationMs * distance))));
    m_anim->setStartValue(start);
    m_anim->setEndValue(end);
    applyProgress(start);
    m_anim->start();
}

QSize ExpandReveal::sizeHint() const {
    if (!m_content) {
        return QSize(0, 0);
    }
    const QSize childHint = m_content->sizeHint();
    if (m_anim->state() == QAbstractAnimation::Running) {
        return QSize(childHint.width(),
                     std::max(0, static_cast<int>(std::lround(m_targetHeight * m_progress))));
    }
    return m_expanded ? childHint : QSize(childHint.width(), 0);
}

QSize ExpandReveal::minimumSizeHint() const {
    if (!m_content) {
        return QSize(0, 0);
    }
    if (m_anim->state() == QAbstractAnimation::Running || !m_expanded) {
        return QSize(0, 0);
    }
    return m_content->minimumSizeHint();
}

}  // namespace sky
