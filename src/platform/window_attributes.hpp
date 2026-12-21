#pragma once

class QColor;
class QWidget;

namespace sky {

void applyTitleBarColors(QWidget *window, const QColor &fill, const QColor &text, const QColor &border);

// Makes a tool window stay above normal windows without ever becoming the
// active window when shown or clicked. Mouse input still reaches it.
void applyNonActivatingTopmost(QWidget *window);

}  // namespace sky
