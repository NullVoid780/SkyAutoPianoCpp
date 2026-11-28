#include "ui/animation/theme_transition.hpp"

#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QPainter>
#include <QVariantAnimation>
#include <QWidget>

#include <algorithm>

#include "ui/core/easing.hpp"
#include "ui/render/paint_utils.hpp"

namespace sky {

namespace {

constexpr int kCrossfadeDurationMs = 380;
constexpr int kMaxAuraRadius = 180;

class ThemeTransitionOverlay final : public QWidget {
public:
    ThemeTransitionOverlay(QWidget *window, QPixmap snapshot, std::optional<QPoint> origin,
                           const QColor &accent)
        : QWidget(window), m_snapshot(std::move(snapshot)), m_origin(origin), m_accent(accent),
          m_anim(new QVariantAnimation(this)) {
        setObjectName(QStringLiteral("ThemeTransitionOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setGeometry(window->rect());
        window->installEventFilter(this);

        m_anim->setEasingCurve(easingCurve(Easing::Ease));
        m_anim->setDuration(kCrossfadeDurationMs);
        m_anim->setStartValue(0.0);
        m_anim->setEndValue(1.0);
        connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            m_progress = std::clamp(value.toReal(), 0.0, 1.0);
            update();
        });
        connect(m_anim, &QVariantAnimation::finished, this, &QWidget::close);

        show();
        raise();
        m_anim->start();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (watched == parentWidget() && event->type() == QEvent::Resize) {
            setGeometry(parentWidget()->rect());
        }
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override {
        if (m_snapshot.isNull()) {
            return;
        }
        QPainter painter(this);
        preparePainter(painter);
        painter.setOpacity(1.0 - m_progress);
        painter.drawPixmap(0, 0, m_snapshot);

        if (m_origin && m_progress > 0.01 && m_progress < 0.99) {
            painter.setOpacity(1.0);
            const QPointF center(*m_origin);
            const qreal radius = kMaxAuraRadius * m_progress;
            QColor ring = m_accent;
            ring.setAlphaF(0.20 * (1.0 - m_progress));
            painter.setPen(QPen(ring, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(center, radius, radius);
        }
    }

private:
    QPixmap m_snapshot;
    std::optional<QPoint> m_origin;
    QColor m_accent;
    QVariantAnimation *m_anim;
    qreal m_progress = 0.0;
};

}  // namespace

std::vector<ThemeTransitionFrame> captureThemeTransition() {
    std::vector<ThemeTransitionFrame> frames;
    if (!qobject_cast<QApplication *>(QCoreApplication::instance())) {
        return frames;
    }
    const QPoint cursorGlobal = QCursor::pos();
    QWidget *cursorWidget = QApplication::widgetAt(cursorGlobal);
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (!window || !window->isVisible() || window->isMinimized() || window->width() <= 0 ||
            window->height() <= 0) {
            continue;
        }
        const Qt::WindowFlags flags = window->windowFlags();
        if ((flags & Qt::Popup) || (flags & Qt::ToolTip)) {
            continue;
        }
        if (window->objectName() == QLatin1String("ThemeTransitionOverlay")) {
            continue;
        }
        for (auto *existing : window->findChildren<QWidget *>(
                 QStringLiteral("ThemeTransitionOverlay"), Qt::FindDirectChildrenOnly)) {
            existing->hide();
            existing->close();
        }
        QPixmap snapshot = window->grab();
        if (snapshot.isNull()) {
            continue;
        }
        std::optional<QPoint> origin;
        if (window->isActiveWindow() && cursorWidget && cursorWidget->window() == window) {
            const QPoint local = window->mapFromGlobal(cursorGlobal);
            if (window->rect().contains(local)) {
                origin = local;
            }
        }
        frames.push_back({window, std::move(snapshot), origin});
    }
    return frames;
}

void playThemeTransition(std::vector<ThemeTransitionFrame> frames, const QColor &accentColor) {
    for (ThemeTransitionFrame &frame : frames) {
        if (!frame.window || frame.snapshot.isNull()) {
            continue;
        }
        new ThemeTransitionOverlay(frame.window, std::move(frame.snapshot), frame.origin,
                                   accentColor);
    }
}

}  // namespace sky
