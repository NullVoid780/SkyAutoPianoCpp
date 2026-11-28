#pragma once

#include <optional>
#include <vector>

#include <QColor>
#include <QPixmap>
#include <QPoint>
#include <QPointer>

class QWidget;

namespace sky {

struct ThemeTransitionFrame {
    QPointer<QWidget> window;
    QPixmap snapshot;
    std::optional<QPoint> origin;
};

/**
 * @brief Captures snapshots of visible top-level windows before a theme switch.
 */
std::vector<ThemeTransitionFrame> captureThemeTransition();

/**
 * @brief Plays a circular ripple or crossfade reveal over the updated theme.
 */
void playThemeTransition(std::vector<ThemeTransitionFrame> frames, const QColor &accentColor);

}  // namespace sky
