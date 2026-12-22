#pragma once

#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>

#include "model/loop_mode.hpp"

class QPainter;

namespace sky {

// Everything the expanded pill renders, copied from the real player and
// config state each time it changes. The expanded view owns none of it:
// loop mode, speed and long-press all live where the main window keeps
// them, so the two surfaces can never disagree.
struct MiniPlayerCardState {
    QString title;
    QString author;
    bool playing = false;
    bool localTarget = false;
    int positionSeconds = 0;
    int totalSeconds = 0;
    LoopMode loopMode = LoopMode::Off;
    bool longPressMode = false;
    double speed = 1.0;
    int delaySeconds = 1;
};

QSize miniPlayerCardSize();

// Seek and speed math as free functions, so the clamping and rounding the
// pointer goes through can be tested without rendering a window.
qreal miniPlayerSeekFraction(qreal x, qreal trackLeft, qreal trackWidth);
int miniPlayerSeekSeconds(qreal fraction, int totalSeconds);
double miniPlayerSpeedFromFraction(qreal fraction);
qreal miniPlayerSpeedFraction(double speed);
int miniPlayerDelayFromFraction(qreal fraction);
qreal miniPlayerDelayFraction(int seconds);

// The expanded content of the pill itself. This is deliberately not a
// second window: MiniPlayerWindow morphs its own geometry and asks this
// helper to paint and hit-test the expanded rows inside that one window.
// The long-press switch is the main window's real InlineSwitch widget,
// owned and positioned by MiniPlayerWindow over longPressRect().
class MiniPlayerExpandedView {
public:
    enum class Control {
        None,
        Collapse,
        Queue,
        Previous,
        Play,
        Next,
        Loop,
        LongPress,
        ResetSpeed,
    };

    struct Action {
        enum class Kind {
            None,
            Collapse,
            ToggleQueue,
            Previous,
            TogglePlay,
            Next,
            CycleLoop,
            Seek,
            SpeedCommitted,
            DelayCommitted,
        };

        Kind kind = Kind::None;
        int seconds = 0;
        double speed = 1.0;
    };

    void setState(MiniPlayerCardState state);
    void paint(QPainter &painter, const QRectF &contentRect, qreal reveal) const;

    // Mouse handling returns an action for the owning window to run.
    // Returning true from press means the point belonged to a control or
    // slider, so the window must not start a drag from it.
    bool mousePress(const QPointF &point, const QRectF &contentRect);
    void mouseMove(const QPointF &point, const QRectF &contentRect);
    Action mouseRelease(const QPointF &point, const QRectF &contentRect);

    Control hoveredControl() const { return m_hovered; }
    bool isInteracting() const { return m_drag != Drag::None; }
    void clearInteraction();
    QRectF longPressRect(const QRectF &contentRect) const;

private:
    enum class Drag { None, Seek, Speed, Delay };

    QRectF collapseRect(const QRectF &contentRect) const;
    QRectF queueRect(const QRectF &contentRect) const;
    QRectF seekRect(const QRectF &contentRect) const;
    QRectF transportRect(Control control, const QRectF &contentRect) const;
    QRectF loopRect(const QRectF &contentRect) const;
    QRectF speedRect(const QRectF &contentRect) const;
    QRectF resetSpeedRect(const QRectF &contentRect) const;
    QRectF delayRect(const QRectF &contentRect) const;
    Control controlAt(const QPointF &point, const QRectF &contentRect) const;
    int displayedPosition() const;
    double displayedSpeed() const;
    int displayedDelay() const;
    void updateSeekDrag(const QPointF &point, const QRectF &contentRect);
    void updateSpeedDrag(const QPointF &point, const QRectF &contentRect);
    void updateDelayDrag(const QPointF &point, const QRectF &contentRect);

    MiniPlayerCardState m_state;
    Control m_hovered = Control::None;
    Control m_pressed = Control::None;
    Drag m_drag = Drag::None;
    int m_scrubSeconds = 0;
    double m_dragSpeed = 1.0;
    int m_dragDelay = 1;
};

}  // namespace sky
