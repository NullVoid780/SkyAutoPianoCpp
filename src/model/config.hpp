#pragma once

#include <array>
#include <optional>
#include <string>

namespace sky {

enum class PlaybackMode { Lite, Strict };
enum class AppTheme { Light, Dark };

struct PanelConfig {
    bool longPressMode = false;
    double speed = 1.0;
    double delayNext = 1.0;
    bool autoSave = true;
    bool minimizeOnPlay = true;
    bool pauseWhenUnfocused = true;
    bool pauseWhenInstrumentClosed = false;
    bool miniPlayer = true;
    std::optional<int> miniPlayerX;
    std::optional<int> miniPlayerY;
    PlaybackMode playbackMode = PlaybackMode::Lite;
};

struct KeyboardConfig {
    bool customKeyboard = false;
    std::array<std::string, 15> keys = {"y", "u", "i", "o", "p", "h", "j", "k",
                                        "l", ";", "n", "m", ",", ".", "/"};
};

struct ShortcutConfig {
    std::string pre = "Ctrl+Shift+C";
    std::string play = "Ctrl+Shift+V";
    std::string next = "Ctrl+Shift+B";
    std::string increaseSpeed = "Ctrl+Up";
    std::string decreaseSpeed = "Ctrl+Down";
};

struct UpdateConfig {
    bool blockUpdate = false;
};

struct AdvancedConfig {
    static constexpr int kAutomatic = -1;
    static constexpr int kDefaultKept = 10;
    static constexpr int kMinKept = 3;
    static constexpr int kMaxKept = 100;

    int pressMs = kAutomatic;
    int chordSpreadMs = kAutomatic;
    bool shortcutsOnlyInSky = false;
    int keepLogFiles = kDefaultKept;
    int keepCrashReports = kDefaultKept;
};

struct Config {
    PanelConfig panel;
    KeyboardConfig keyboard;
    ShortcutConfig shortcut;
    UpdateConfig update;
    AdvancedConfig advanced;
    AppTheme appTheme = AppTheme::Dark;
};

}  // namespace sky
