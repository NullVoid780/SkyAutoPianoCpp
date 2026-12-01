#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCoreApplication>

#include "qt_test_support.hpp"
#include "ui/settings_window/advanced_tab.hpp"

using namespace sky;

namespace {

QApplication &ensureWidgetApp() {
    if (auto *existing = qobject_cast<QApplication *>(QCoreApplication::instance())) {
        return *existing;
    }
    static int argc = 1;
    static char name[] = "skyautopiano_tests";
    static char *argv[] = {name, nullptr};
    static auto *app = new QApplication(argc, argv);
    return *app;
}

AdvancedConfig roundTrip(const AdvancedConfig &advanced) {
    AdvancedTab tab;
    Config config;
    config.advanced = advanced;
    tab.load(config);
    Config collected;
    tab.collect(collected);
    return collected.advanced;
}

}  // namespace

TEST_CASE("the advanced tab keeps automatic timing and every listed choice") {
    ensureWidgetApp();
    const AdvancedConfig automatic = roundTrip(AdvancedConfig{});
    CHECK(automatic.pressMs == AdvancedConfig::kAutomatic);
    CHECK(automatic.chordSpreadMs == AdvancedConfig::kAutomatic);
    CHECK_FALSE(automatic.shortcutsOnlyInSky);

    AdvancedConfig chosen;
    chosen.pressMs = 45;
    chosen.chordSpreadMs = 0;
    chosen.shortcutsOnlyInSky = true;
    const AdvancedConfig kept = roundTrip(chosen);
    CHECK(kept.pressMs == 45);
    CHECK(kept.chordSpreadMs == 0);
    CHECK(kept.shortcutsOnlyInSky);
}

TEST_CASE("hand-edited advanced values snap to the closest choice") {
    ensureWidgetApp();
    AdvancedConfig edited;
    edited.pressMs = 50;
    edited.chordSpreadMs = 9;
    const AdvancedConfig snapped = roundTrip(edited);
    CHECK(snapped.pressMs == 45);
    CHECK(snapped.chordSpreadMs == 10);
}

TEST_CASE("the advanced tab keeps the chosen log and crash report limits") {
    ensureWidgetApp();
    AdvancedConfig chosen;
    chosen.keepLogFiles = 50;
    chosen.keepCrashReports = 20;
    const AdvancedConfig kept = roundTrip(chosen);
    CHECK(kept.keepLogFiles == 50);
    CHECK(kept.keepCrashReports == 20);
    CHECK(roundTrip(AdvancedConfig{}).keepLogFiles == AdvancedConfig::kDefaultKept);

    AdvancedConfig edited;
    edited.keepLogFiles = 7;
    edited.keepCrashReports = 40;
    const AdvancedConfig snapped = roundTrip(edited);
    CHECK(snapped.keepLogFiles == 5);
    CHECK(snapped.keepCrashReports == 50);
}
