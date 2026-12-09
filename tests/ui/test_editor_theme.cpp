#include <catch2/catch_test_macros.hpp>

#include "qt_test_support.hpp"
#include "ui/editor_window/key_colors.hpp"
#include "ui/theme_catalog.hpp"
#include "ui/theme_manager.hpp"
#include "ui/widgets/theme_preview.hpp"

using namespace sky;

namespace {

QString id(const char *text) {
    return QString::fromLatin1(text);
}

struct ThemeRestore {
    ~ThemeRestore() { ThemeManager::instance().apply(Theme::light(), false); }
};

}  // namespace

TEST_CASE("the editor keeps its look when a theme sets no editor colors") {
    const Theme light = Theme::light();
    const Theme dark = Theme::dark();
    for (const Theme *theme : {&light, &dark}) {
        CHECK(theme->editor.accent == QColor("#3b82f6"));
        CHECK(theme->editor.noteTop == QColor("#3b82f6"));
        CHECK(theme->editor.noteMiddle == QColor("#16a34a"));
        CHECK(theme->editor.noteBottom == QColor("#935be8"));
        CHECK(theme->editor.timelineFill == theme->gridColor);
        CHECK(theme->editor.timelineRuler == theme->background);
        CHECK(theme->editor.timelineLine == blend(theme->gridColor, theme->fontColor, 0.34));
        CHECK(theme->editor.timelineStripe == blend(theme->gridColor, theme->fontColor, 0.035));
        CHECK(theme->editor.timelineOctave == blend(theme->gridColor, theme->activeColor, 0.10));
    }
    CHECK(light.gridNoteColor == QColor("#334155"));
    CHECK(dark.gridNoteColor == QColor("#e5e7eb"));
}

TEST_CASE("editor theme colors reach both editor views") {
    ensureCoreApp();
    const ThemeRestore restore;
    const QColor accent("#ff7a00");
    const QColor top("#00b3a4");
    const QColor bottom("#c2185b");
    const QColor plain("#5d4037");
    ThemeManager::instance().apply(composeTheme(AppTheme::Light, {{id("editor.accent"), accent},
                                                                  {id("editor.noteTop"), top},
                                                                  {id("editor.noteBottom"), bottom},
                                                                  {id("editor.note"), plain}}),
                                   false);
    CHECK(keyAccentColor() == accent);
    CHECK(keyNoteColor(0, true) == top);
    CHECK(keyNoteColor(4, true) == top);
    CHECK(keyNoteColor(7, true) == Theme::light().editor.noteMiddle);
    CHECK(keyNoteColor(14, true) == bottom);
    CHECK(keyNoteColor(3, false) == plain);
    CHECK(keyNoteColor(12, false) == plain);

    ThemeManager::instance().apply(Theme::dark(), false);
    CHECK(keyAccentColor() == Theme::dark().editor.accent);
    CHECK(keyNoteColor(0, false) == Theme::dark().gridNoteColor);
}

TEST_CASE("the timeline follows the tile color until it is set on its own") {
    const QColor tiles("#33445566");
    const Theme following = composeTheme(AppTheme::Dark, {{id("editor.grid"), tiles}});
    CHECK(following.gridColor == tiles);
    CHECK(following.editor.timelineFill == tiles);
    CHECK(following.editor.timelineLine == blend(tiles, following.fontColor, 0.34));
    CHECK(following.editor.timelineStripe == blend(tiles, following.fontColor, 0.035));

    const QColor track("#101820");
    const QColor lines("#8899aa");
    const Theme own = composeTheme(AppTheme::Dark, {{id("editor.grid"), tiles},
                                                    {id("editor.timeline"), track},
                                                    {id("editor.timelineLine"), lines}});
    CHECK(own.gridColor == tiles);
    CHECK(own.editor.timelineFill == track);
    CHECK(own.editor.timelineLine == lines);
    CHECK(own.editor.timelineRuler == Theme::dark().background);
}

TEST_CASE("built-in themes tint the editor accent and keep plain notes calm") {
    for (const char *themeId : {"builtin-midnight", "builtin-forest", "builtin-sunset",
                                "builtin-sakura", "builtin-ocean"}) {
        INFO(themeId);
        const ThemeDefinition *definition = findBuiltInTheme(id(themeId));
        REQUIRE(definition);
        for (AppTheme kind : {AppTheme::Light, AppTheme::Dark}) {
            const Theme theme = composeTheme(*definition, kind);
            CHECK(theme.editor.accent != Theme::forKind(kind).editor.accent);
            CHECK(theme.gridNoteColor == Theme::forKind(kind).gridNoteColor);
        }
    }
    const ThemeDefinition *paper = findBuiltInTheme(id("builtin-paper"));
    REQUIRE(paper);
    CHECK(composeTheme(*paper, AppTheme::Light).editor.accent == QColor("#111111"));
    CHECK(composeTheme(*paper, AppTheme::Dark).gridNoteColor == QColor("#ffffff"));
}

TEST_CASE("the live preview has a tab for each editor view") {
    const QStringList simple = previewSlotIds(PreviewScene::Editor);
    for (const char *slot :
         {"editor.window", "editor.accent", "editor.grid", "editor.hover", "editor.dot",
          "editor.note", "editor.active", "editor.panel", "editor.export"}) {
        INFO(slot);
        CHECK(simple.contains(id(slot)));
    }
    const QStringList timeline = previewSlotIds(PreviewScene::Timeline);
    for (const char *slot :
         {"editor.window", "editor.accent", "editor.timeline", "editor.timelineStripe",
          "editor.timelineLine", "editor.timelineOctave", "editor.timelineRuler", "editor.noteTop",
          "editor.noteMiddle", "editor.noteBottom"}) {
        INFO(slot);
        CHECK(timeline.contains(id(slot)));
    }
    CHECK_FALSE(timeline.contains(id("editor.note")));
    CHECK(quickColorSet(PreviewScene::Timeline).scene == PreviewScene::Timeline);
    CHECK(quickColorSet(PreviewScene::Editor).scene == PreviewScene::Editor);
}
