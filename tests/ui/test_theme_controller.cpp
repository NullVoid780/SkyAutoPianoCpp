#include <catch2/catch_test_macros.hpp>

#include <fstream>

#include "qt_test_support.hpp"
#include "services/settings/config_service.hpp"
#include "services/settings/theme_library_service.hpp"
#include "services/settings/ui_state_service.hpp"
#include "ui/controllers/theme_controller.hpp"
#include "ui/theme_manager.hpp"

using namespace sky;

namespace {

struct ThemeFixture {
    bool appReady = (ensureCoreApp(), true);
    TempDir dir;
    ConfigService config{dir.path() / "config"};
    UiStateService uiState{dir.path() / "data"};
    ThemeLibraryService themeLibrary{dir.path() / "data"};
    ThemeController controller{uiState, config, themeLibrary};

    ThemeFixture() {
        config.load();
        uiState.load();
        themeLibrary.load();
        controller.setFollowSystem(false);
    }
};

}  // namespace

TEST_CASE("ThemeController selects, toggles, and persists built-in and custom themes") {
    ThemeFixture f;
    f.controller.applyStartup();
    CHECK(f.controller.kind() == AppTheme::Light);

    f.controller.toggle();
    CHECK(f.controller.kind() == AppTheme::Dark);
    CHECK(f.uiState.theme() == AppTheme::Dark);
    CHECK(ThemeManager::instance().kind() == AppTheme::Dark);

    ThemeDefinition def;
    def.name = QStringLiteral("Ocean");
    def.light[QStringLiteral("background")] = QColor(240, 248, 255);
    const Result<QString> saved = f.controller.save(def);
    REQUIRE(saved.ok());
    CHECK(f.controller.customThemes().size() == 1);

    f.controller.select(saved.value());
    CHECK(f.controller.activeId() == saved.value());
    CHECK(f.uiState.themeId() == saved.value().toStdString());

    // Preview temporarily changes ThemeManager without overwriting persisted selection.
    ThemeDefinition draft = def;
    draft.name = QStringLiteral("Preview");
    f.controller.preview(draft, AppTheme::Light);
    CHECK(f.controller.isPreviewing());
    CHECK(ThemeManager::instance().kind() == AppTheme::Light);
    f.controller.endPreview();
    CHECK_FALSE(f.controller.isPreviewing());
    CHECK(ThemeManager::instance().kind() == AppTheme::Dark);

    // Export and re-import.
    const auto exported = f.dir.path() / "ocean.skytheme.json";
    REQUIRE(f.controller.exportFile(saved.value(), exported).ok());
    REQUIRE(std::filesystem::exists(exported));
    const Result<QString> imported = f.controller.importFile(exported);
    REQUIRE(imported.ok());
    CHECK(f.controller.customThemes().size() == 2);

    // Removing the active custom theme falls back to default built-in theme.
    CHECK(f.controller.remove(saved.value()));
    CHECK(f.controller.activeId() == QString::fromLatin1(kDefaultThemeId));
}

TEST_CASE("ThemeController rejects invalid theme imports and exports") {
    ThemeFixture f;
    const auto badFile = f.dir.path() / "broken.json";
    {
        std::ofstream out(badFile, std::ios::binary);
        out << "{not json";
    }
    CHECK_FALSE(f.controller.importFile(badFile).ok());
    CHECK_FALSE(
        f.controller.exportFile(QStringLiteral("missing-id"), f.dir.path() / "out.json").ok());
    CHECK_FALSE(f.controller.remove(QStringLiteral("missing-id")));
}

TEST_CASE("ThemeController handles auto day/night mode and seasonal effects preference") {
    CHECK(ThemeController::timeOfDayKind(QTime(5, 59)) == AppTheme::Dark);
    CHECK(ThemeController::timeOfDayKind(QTime(6, 0)) == AppTheme::Light);
    CHECK(ThemeController::timeOfDayKind(QTime(12, 30)) == AppTheme::Light);
    CHECK(ThemeController::timeOfDayKind(QTime(17, 59)) == AppTheme::Light);
    CHECK(ThemeController::timeOfDayKind(QTime(18, 0)) == AppTheme::Dark);
    CHECK(ThemeController::timeOfDayKind(QTime(23, 45)) == AppTheme::Dark);

    ThemeFixture f;
    CHECK_FALSE(f.controller.autoByTime());
    CHECK(f.controller.seasonalEffectsEnabled());

    f.controller.setAutoByTime(true);
    CHECK(f.controller.autoByTime());
    CHECK_FALSE(f.controller.followsSystem());
    CHECK(f.controller.kind() == ThemeController::timeOfDayKind());

    f.controller.setKind(AppTheme::Dark);
    CHECK_FALSE(f.controller.autoByTime());
    CHECK_FALSE(f.controller.followsSystem());

    f.controller.setSeasonalEffectsEnabled(false);
    CHECK_FALSE(f.controller.seasonalEffectsEnabled());
    CHECK_FALSE(f.uiState.seasonalEffectsEnabled());
}

TEST_CASE("ThemeController restores previous or default theme when a season ends") {
    ThemeFixture f;
    f.controller.setSeasonalThemesEnabled(true);
    const QString baseId = QStringLiteral("builtin-midnight");
    const QString christmas = QStringLiteral("builtin-seasonal-christmas");
    const QString newYear = QStringLiteral("builtin-seasonal-newyear");

    f.controller.select(baseId);
    REQUIRE(f.controller.activeId() == baseId);

    // Selecting a seasonal theme remembers the previous non-seasonal theme.
    f.controller.select(christmas);
    CHECK(f.controller.activeId() == christmas);
    CHECK(f.uiState.previousThemeId() == baseId.toStdString());

    // Switching between seasonal themes keeps the original everyday theme.
    f.controller.select(newYear);
    CHECK(f.controller.activeId() == newYear);
    CHECK(f.uiState.previousThemeId() == baseId.toStdString());

    // Still inside the window: do not restore.
    CHECK_FALSE(f.controller.restoreIfSeasonEnded(QDate(2027, 1, 2)));
    CHECK(f.controller.activeId() == newYear);

    // After the season ends: restore the previous non-seasonal theme.
    CHECK(f.controller.restoreIfSeasonEnded(QDate(2027, 1, 20)));
    CHECK(f.controller.activeId() == baseId);
    CHECK(f.uiState.previousThemeId().empty());

    // If previous theme is missing/invalid, fall back to default theme.
    f.controller.select(christmas);
    f.uiState.setPreviousThemeId("non-existent-theme");
    CHECK(f.controller.restoreIfSeasonEnded(QDate(2027, 7, 1)));
    CHECK(f.controller.activeId() == defaultThemeId());
    CHECK(f.uiState.previousThemeId().empty());
}

TEST_CASE("ThemeController handles one-time seasonal themes opt-in and disable") {
    ThemeFixture f;
    f.controller.select(QStringLiteral("builtin-midnight"));
    CHECK(f.controller.shouldShowSeasonalOptIn());
    CHECK_FALSE(f.controller.seasonalThemesEnabled());
    CHECK_FALSE(f.controller.pendingSeasonalBanner(QDate(2026, 12, 31)).has_value());

    // Declining disables seasonal themes and marks the one-time dialog shown forever.
    f.controller.completeSeasonalOptIn(false, QDate(2026, 12, 31));
    CHECK_FALSE(f.controller.shouldShowSeasonalOptIn());
    CHECK_FALSE(f.controller.seasonalThemesEnabled());
    CHECK_FALSE(f.controller.pendingSeasonalBanner(QDate(2026, 12, 31)).has_value());

    // Enabling via a fresh fixture activates seasonal themes and switches to the active season.
    ThemeFixture f2;
    f2.controller.select(QStringLiteral("builtin-midnight"));
    f2.controller.completeSeasonalOptIn(true, QDate(2026, 12, 31));
    CHECK_FALSE(f2.controller.shouldShowSeasonalOptIn());
    CHECK(f2.controller.seasonalThemesEnabled());
    CHECK(findSeasonalTheme(f2.controller.activeId()) != nullptr);

    // Turning seasonal themes off in settings restores the previous non-seasonal theme.
    f2.controller.setSeasonalThemesEnabled(false);
    CHECK(f2.controller.activeId() == QStringLiteral("builtin-midnight"));
}

TEST_CASE("ThemeController lists all overlapping seasonal banners and dismisses them together") {
    ThemeFixture f;
    f.controller.select(QStringLiteral("builtin-midnight"));
    f.uiState.setSeasonalThemesPromptShown();
    f.controller.setSeasonalThemesEnabled(true);

    // Dec 31 has both Christmas and New Year active.
    const auto overlap = f.controller.pendingSeasonalBanners(QDate(2026, 12, 31));
    REQUIRE(overlap.size() == 2);
    CHECK(overlap[0].id == QStringLiteral("builtin-seasonal-christmas"));
    CHECK(overlap[1].id == QStringLiteral("builtin-seasonal-newyear"));

    // Halloween alone returns a single banner.
    const auto single = f.controller.pendingSeasonalBanners(QDate(2026, 10, 31));
    REQUIRE(single.size() == 1);
    CHECK(single[0].id == QStringLiteral("builtin-seasonal-halloween"));

    // Dismissing both clears the overlap list for this year.
    f.controller.dismissSeasonalBanners({overlap[0].id, overlap[1].id}, QDate(2026, 12, 31));
    CHECK(f.controller.pendingSeasonalBanners(QDate(2026, 12, 31)).empty());
}
