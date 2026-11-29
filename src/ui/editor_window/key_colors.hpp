#pragma once

#include <algorithm>
#include <array>

#include <QColor>

#include "ui/theme_manager.hpp"

namespace sky {

inline constexpr int kKeysPerPadRow = 5;

inline QColor keyAccentColor()
{
    return currentTheme().editor.accent;
}

inline bool &colorfulNotesSetting()
{
    static bool colorful = true;
    return colorful;
}

inline bool colorfulNotes()
{
    return colorfulNotesSetting();
}

inline void setColorfulNotes(bool colorful)
{
    colorfulNotesSetting() = colorful;
}

inline QColor keyNoteColor(int key, bool colorful)
{
    const Theme &theme = currentTheme();
    if (!colorful) {
        return theme.gridNoteColor;
    }
    const std::array<QColor, 3> colors = {theme.editor.noteTop, theme.editor.noteMiddle,
                                          theme.editor.noteBottom};
    return colors[static_cast<std::size_t>(std::clamp(key / kKeysPerPadRow, 0, 2))];
}

inline QColor keyRowColor(int key)
{
    return keyNoteColor(key, colorfulNotes());
}

inline QColor keyInkColor(const QColor &fill)
{
    return fill.lightnessF() > 0.62 ? QColor(0x1F, 0x29, 0x37) : QColor(Qt::white);
}

}  // namespace sky
