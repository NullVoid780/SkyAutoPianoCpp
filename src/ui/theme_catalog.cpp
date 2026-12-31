#include "core/translator.hpp"
#include "ui/theme_catalog.hpp"

#include <QRegularExpression>

#include <algorithm>

namespace sky {

namespace {

using FieldRef = std::function<QColor &(Theme &)>;

QColor hoverShade(const QColor &color)
{
    return color.darker(112);
}

ThemeSlot slot(const char *id, const char *label, FieldRef field)
{
    ThemeSlot result;
    result.id = QString::fromLatin1(id);
    result.label = tr(label);
    result.read = [field](const Theme &theme) { return field(const_cast<Theme &>(theme)); };
    result.write = [field](Theme &theme, const QColor &color) { field(theme) = color; };
    return result;
}

ThemeSlot slot(const char *id, const char *label, FieldRef field, std::function<void(Theme &, const QColor &)> also)
{
    ThemeSlot result = slot(id, label, field);
    result.write = [field, also = std::move(also)](Theme &theme, const QColor &color) {
        field(theme) = color;
        also(theme, color);
    };
    return result;
}

ThemeSlot coreSlot(const char *id, const char *label, FieldRef field)
{
    ThemeSlot result = slot(id, label, std::move(field));
    result.core = true;
    return result;
}

ThemeSection section(const char *id, const char *title, const char *description, const char *iconId,
                     std::vector<ThemeSlot> entries, PreviewScene scene = PreviewScene::Main)
{
    return ThemeSection{QString::fromLatin1(id), tr(title), tr(description),
                        QString::fromLatin1(iconId), std::move(entries), scene};
}

std::vector<ThemeSection> makeSections()
{
    std::vector<ThemeSection> sections;
    sections.push_back(section(
        "app", trNoop("Everyday Colors"), trNoop("The base colors most of the app is built from."), "palette",
        {
            coreSlot("app.surface", trNoop("Base surface"), [](Theme &t) -> QColor & { return t.background; }),
            coreSlot("app.text", trNoop("Text"), [](Theme &t) -> QColor & { return t.fontColor; }),
            coreSlot("app.accent", trNoop("Accent"), [](Theme &t) -> QColor & { return t.hoverColor; }),
            slot("app.success", trNoop("Success"), [](Theme &t) -> QColor & { return t.successColor; }),
            slot("app.error", trNoop("Error"), [](Theme &t) -> QColor & { return t.errorColor; }),
        }));
    sections.push_back(section(
        "main", trNoop("Main Window"), trNoop("The song library window behind everything else."), "music-note-list",
        {
            slot("main.window", trNoop("Window background"), [](Theme &t) -> QColor & { return t.windowMain; },
                 [](Theme &t, const QColor &c) { t.prePaint = c; }),
            slot("main.searchFill", trNoop("Search box"), [](Theme &t) -> QColor & { return t.searchBg; }),
            slot("main.searchText", trNoop("Search text"), [](Theme &t) -> QColor & { return t.searchText; },
                 [](Theme &t, const QColor &c) { t.searchPlaceholder = withAlpha(c, 0.7); }),
            slot("main.searchIcon", trNoop("Search icon"), [](Theme &t) -> QColor & { return t.searchIcon; }),
            slot("main.buttonBorder", trNoop("Button border"), [](Theme &t) -> QColor & { return t.neutralBorder; }),
            slot("main.scrollbar", trNoop("Scrollbar"), [](Theme &t) -> QColor & { return t.scrollHandle; },
                 [](Theme &t, const QColor &c) { t.scrollHandleHover = c; }),
        }));
    sections.push_back(section(
        "title", trNoop("Title Bar"), trNoop("The bar at the top of every window, with the close button."), "window",
        {
            slot("title.fill", trNoop("Background"), [](Theme &t) -> QColor & { return t.titleBarFill; }),
            slot("title.text", trNoop("Title text"), [](Theme &t) -> QColor & { return t.titleBarText; }),
            slot("title.border", trNoop("Window border"), [](Theme &t) -> QColor & { return t.windowBorder; }),
        }));
    sections.push_back(section(
        "card", trNoop("Song Cards"), trNoop("Cards for songs, playlists and the store."), "music-note-beamed",
        {
            slot("card.fill", trNoop("Card background"), [](Theme &t) -> QColor & { return t.cardFill; }),
            slot("card.text", trNoop("Title and values"), [](Theme &t) -> QColor & { return t.cardText; }),
            slot("card.label", trNoop("Labels"), [](Theme &t) -> QColor & { return t.cardLabelTint; }),
            slot("card.edge", trNoop("Top edge"), [](Theme &t) -> QColor & { return t.cardTopEdge; }),
            slot("card.author", trNoop("Author icon"), [](Theme &t) -> QColor & { return t.authorIcon; }),
            slot("card.transcriber", trNoop("Transcriber icon"), [](Theme &t) -> QColor & { return t.transcriberIcon; }),
            slot("card.bpm", trNoop("BPM icon"), [](Theme &t) -> QColor & { return t.bpmIcon; }),
            slot("card.hold", trNoop("Hold badge"), [](Theme &t) -> QColor & { return t.holdBadgeFill; }),
            slot("card.menu", trNoop("Menu button"), [](Theme &t) -> QColor & { return t.actionGlyph; }),
            slot("card.selected", trNoop("Selected outline"), [](Theme &t) -> QColor & { return t.cardSelectedOutline; },
                 [](Theme &t, const QColor &c) { t.cardSelectedTint = c; }),
            slot("card.favorite", trNoop("Favorite heart"), [](Theme &t) -> QColor & { return t.heartOn; }),
            slot("card.storeTag", trNoop("Store tags"), [](Theme &t) -> QColor & { return t.storeBadgeFill; }),
        }));
    sections.push_back(section(
        "footer", trNoop("Player Bar"), trNoop("The bar at the bottom with the song, progress and buttons."), "play-circle",
        {
            slot("footer.fill", trNoop("Bar background"), [](Theme &t) -> QColor & { return t.footerFill; }),
            slot("footer.text", trNoop("Text and icons"), [](Theme &t) -> QColor & { return t.footerText; }),
            slot("footer.edge", trNoop("Top edge"), [](Theme &t) -> QColor & { return t.footerTopEdge; }),
            slot("footer.track", trNoop("Progress track"), [](Theme &t) -> QColor & { return t.progressGroove; }),
            slot("footer.played", trNoop("Progress played"), [](Theme &t) -> QColor & { return t.progressPlayed; }),
            slot("footer.handle", trNoop("Progress handle"), [](Theme &t) -> QColor & { return t.progressHandle; }),
            slot("footer.play", trNoop("Play button"), [](Theme &t) -> QColor & { return t.transportPlay; },
                 [](Theme &t, const QColor &c) { t.transportPlayHover = hoverShade(c); }),
            slot("footer.skip", trNoop("Previous and next"), [](Theme &t) -> QColor & { return t.transportSkip; },
                 [](Theme &t, const QColor &c) { t.transportSkipHover = hoverShade(c); }),
            slot("footer.buttonFill", trNoop("Button fill"), [](Theme &t) -> QColor & { return t.transportFill; }),
            slot("footer.loop", trNoop("Loop icon"), [](Theme &t) -> QColor & { return t.loopIcon; },
                 [](Theme &t, const QColor &c) { t.loopIconHover = hoverShade(c); }),
            slot("footer.speedFill", trNoop("Speed box"), [](Theme &t) -> QColor & { return t.speedFieldBg; }),
            slot("footer.speedText", trNoop("Speed text"), [](Theme &t) -> QColor & { return t.speedFieldText; }),
            slot("footer.switch", trNoop("Switch track"), [](Theme &t) -> QColor & { return t.switchTrackOff; }),
            slot("footer.knob", trNoop("Switch knob"), [](Theme &t) -> QColor & { return t.switchKnob; }),
        }));
    sections.push_back(section(
        "drawer", trNoop("Menu Drawer"), trNoop("The side menu with All Songs, Favorite, Playlists and Store."), "list",
        {
            slot("drawer.fill", trNoop("Drawer background"), [](Theme &t) -> QColor & { return t.drawerFill; }),
            slot("drawer.text", trNoop("Tab text"), [](Theme &t) -> QColor & { return t.navIdleText; },
                 [](Theme &t, const QColor &c) { t.navHoverText = c; }),
            slot("drawer.activeStart", trNoop("Active tab"), [](Theme &t) -> QColor & { return t.navActiveStart; }),
            slot("drawer.selectionBar", trNoop("Selection bar"), [](Theme &t) -> QColor & { return t.bulkFill; }),
        }));
    sections.push_back(section(
        "popup", trNoop("Menus and Dialogs"), trNoop("Pop-up menus, the playlist picker and confirm boxes."), "three-dots-vertical",
        {
            slot("popup.menuFill", trNoop("Menu background"), [](Theme &t) -> QColor & { return t.popoverFill; }),
            slot("popup.menuBorder", trNoop("Menu border"), [](Theme &t) -> QColor & { return t.popoverBorder; }),
            slot("popup.menuHover", trNoop("Menu highlight"), [](Theme &t) -> QColor & { return t.menuHoverText; },
                 [](Theme &t, const QColor &c) { t.menuHoverFill = withAlpha(c, 0.12); }),
            slot("popup.dialogFill", trNoop("Dialog background"), [](Theme &t) -> QColor & { return t.confirmFill; }),
            slot("popup.dialogText", trNoop("Dialog text"), [](Theme &t) -> QColor & { return t.confirmText; }),
            slot("popup.confirm", trNoop("Confirm button"), [](Theme &t) -> QColor & { return t.confirmOk; }),
            slot("popup.dim", trNoop("Dim behind pop-ups"), [](Theme &t) -> QColor & { return t.overlayDim; },
                 [](Theme &t, const QColor &c) { t.confirmOverlay = c; }),
        },
        PreviewScene::Popups));
    sections.push_back(section(
        "toast", trNoop("Notifications"), trNoop("The small messages that slide in at the top."), "info-circle",
        {
            slot("toast.success", trNoop("Success"), [](Theme &t) -> QColor & { return t.toastSuccess; }),
            slot("toast.warning", trNoop("Warning"), [](Theme &t) -> QColor & { return t.toastWarning; }),
            slot("toast.error", trNoop("Error"), [](Theme &t) -> QColor & { return t.toastError; }),
            slot("toast.info", trNoop("Info"), [](Theme &t) -> QColor & { return t.toastInfo; }),
            slot("toast.text", trNoop("Text"), [](Theme &t) -> QColor & { return t.toastText; }),
        },
        PreviewScene::Alerts));
    sections.push_back(section(
        "settings", trNoop("Settings Window"), trNoop("This window: sidebar, pages and cards."), "gear-fill",
        {
            slot("settings.content", trNoop("Page background"), [](Theme &t) -> QColor & { return t.settings.contentFill; }),
            slot("settings.sidebar", trNoop("Sidebar"), [](Theme &t) -> QColor & { return t.settings.sidebarFill; }),
            slot("settings.sidebarEdge", trNoop("Sidebar edge"), [](Theme &t) -> QColor & { return t.settings.sidebarEdge; }),
            slot("settings.card", trNoop("Cards"), [](Theme &t) -> QColor & { return t.settings.cardFill; }),
            slot("settings.cardBorder", trNoop("Card border"), [](Theme &t) -> QColor & { return t.settings.cardBorder; }),
            slot("settings.description", trNoop("Descriptions"), [](Theme &t) -> QColor & { return t.settings.cardDescText; },
                 [](Theme &t, const QColor &c) { t.settings.headerDescText = c; }),
            slot("settings.switch", trNoop("Switch on"), [](Theme &t) -> QColor & { return t.settings.checkStart; },
                 [](Theme &t, const QColor &c) { t.settings.checkEnd = hoverShade(c); }),
            slot("settings.save", trNoop("Save button"), [](Theme &t) -> QColor & { return t.settings.saveStart; },
                 [](Theme &t, const QColor &c) { t.settings.saveEnd = hoverShade(c); }),
        },
        PreviewScene::Settings));
    sections.push_back(section(
        "editor", trNoop("Sheet Editor"), trNoop("The window for editing a song's notes, in both views."), "sheet-editor",
        {
            slot("editor.window", trNoop("Window background"), [](Theme &t) -> QColor & { return t.windowEditor; }),
            slot("editor.accent", trNoop("Cursor and selection"), [](Theme &t) -> QColor & { return t.editor.accent; }),
            slot("editor.panel", trNoop("Info panel"), [](Theme &t) -> QColor & { return t.editor.metaFill; }),
            slot("editor.export", trNoop("Export button"), [](Theme &t) -> QColor & { return t.editor.exportFill; },
                 [](Theme &t, const QColor &c) { t.editor.exportHoverFill = hoverShade(c); }),
        },
        PreviewScene::Editor));
    sections.push_back(section(
        "editorSimple", trNoop("Simple View"), trNoop("Tiles laid out like Sky's keyboard, and the key pad."), "grid-3x3-gap",
        {
            slot("editor.grid", trNoop("Tiles and keys"), [](Theme &t) -> QColor & { return t.gridColor; },
                 [](Theme &t, const QColor &) { deriveEditorTimeline(t); }),
            slot("editor.hover", trNoop("Hovered tile"), [](Theme &t) -> QColor & { return t.gridHoverColor; }),
            slot("editor.dot", trNoop("Empty key dots"), [](Theme &t) -> QColor & { return t.dotColor; }),
            slot("editor.note", trNoop("Plain notes"), [](Theme &t) -> QColor & { return t.gridNoteColor; }),
            slot("editor.active", trNoop("Pressed key"), [](Theme &t) -> QColor & { return t.activeColor; }),
        },
        PreviewScene::Editor));
    sections.push_back(section(
        "editorTimeline", trNoop("Advanced View"), trNoop("The timeline with one row per key."), "bar-chart-steps",
        {
            slot("editor.timeline", trNoop("Track"), [](Theme &t) -> QColor & { return t.editor.timelineFill; }),
            slot("editor.timelineStripe", trNoop("Every other bar"), [](Theme &t) -> QColor & { return t.editor.timelineStripe; }),
            slot("editor.timelineLine", trNoop("Bar lines"), [](Theme &t) -> QColor & { return t.editor.timelineLine; }),
            slot("editor.timelineOctave", trNoop("Octave rows"), [](Theme &t) -> QColor & { return t.editor.timelineOctave; }),
            slot("editor.timelineRuler", trNoop("Ruler and key labels"), [](Theme &t) -> QColor & { return t.editor.timelineRuler; }),
            slot("editor.noteTop", trNoop("Top row notes"), [](Theme &t) -> QColor & { return t.editor.noteTop; }),
            slot("editor.noteMiddle", trNoop("Middle row notes"), [](Theme &t) -> QColor & { return t.editor.noteMiddle; }),
            slot("editor.noteBottom", trNoop("Bottom row notes"), [](Theme &t) -> QColor & { return t.editor.noteBottom; }),
        },
        PreviewScene::Timeline));
    return sections;
}

QuickColor quick(const char *id, const char *label, const char *description, const char *primary,
                 std::vector<std::pair<const char *, std::function<QColor(const QColor &)>>> targets)
{
    QuickColor result{QString::fromLatin1(id), tr(label), tr(description),
                      QString::fromLatin1(primary), {}};
    for (auto &[slotId, derive] : targets) {
        result.targets.emplace_back(QString::fromLatin1(slotId), std::move(derive));
    }
    return result;
}

std::vector<QuickColor> makeQuickColors();

QuickColorSet quickSet(PreviewScene scene, const char *name, const char *description, std::vector<QuickColor> colors)
{
    return QuickColorSet{scene, tr(name), tr(description), std::move(colors)};
}

std::vector<QuickColorSet> makeQuickColorSets()
{
    const auto same = [](const QColor &c) { return c; };
    const auto soft = [](qreal alpha) { return [alpha](const QColor &c) { return withAlpha(c, alpha); }; };
    const auto stripe = [](const QColor &c) { return c.lightnessF() < 0.5 ? c.lighter(112) : c.darker(106); };
    std::vector<QuickColorSet> sets;
    sets.push_back(quickSet(PreviewScene::Main, trNoop("Song List"), trNoop("Pick these five and the rest of the app follows."),
                            makeQuickColors()));
    sets.push_back(quickSet(
        PreviewScene::Popups, trNoop("Menus"), trNoop("The main colors of pop-up menus and confirm boxes."),
        {quick("popupFill", trNoop("Pop-up background"), trNoop("Behind pop-up menus and confirm boxes."), "popup.menuFill",
               {{"popup.menuFill", same}, {"popup.dialogFill", same}}),
         quick("popupText", trNoop("Pop-up text"), trNoop("The words in confirm boxes."), "popup.dialogText",
               {{"popup.dialogText", same}}),
         quick("popupHighlight", trNoop("Highlight"), trNoop("The menu row under the mouse and the confirm button."), "popup.menuHover",
               {{"popup.menuHover", same}, {"popup.confirm", same}}),
         quick("popupBorder", trNoop("Border"), trNoop("The thin line around pop-up menus."), "popup.menuBorder",
               {{"popup.menuBorder", same}}),
         quick("popupDim", trNoop("Dim"), trNoop("The shade over the app behind a pop-up."), "popup.dim", {{"popup.dim", same}})}));
    sets.push_back(quickSet(
        PreviewScene::Alerts, trNoop("Alerts"), trNoop("The main colors of the messages that slide in at the top."),
        {quick("alertSuccess", trNoop("Success"), trNoop("Shown when something worked."), "toast.success", {{"toast.success", same}}),
         quick("alertWarning", trNoop("Warning"), trNoop("Shown when something needs a look."), "toast.warning",
               {{"toast.warning", same}}),
         quick("alertError", trNoop("Error"), trNoop("Shown when something went wrong."), "toast.error", {{"toast.error", same}}),
         quick("alertInfo", trNoop("Info"), trNoop("Shown for progress and tips."), "toast.info", {{"toast.info", same}}),
         quick("alertText", trNoop("Text"), trNoop("The words in every message."), "toast.text", {{"toast.text", same}})}));
    sets.push_back(quickSet(
        PreviewScene::Settings, trNoop("Settings"), trNoop("The main colors of the Settings window."),
        {quick("settingsBackground", trNoop("Background"), trNoop("Behind the pages and the sidebar."), "settings.content",
               {{"settings.content", same}, {"settings.sidebar", same}}),
         quick("settingsCards", trNoop("Cards"), trNoop("The boxes each setting sits in."), "settings.card", {{"settings.card", same}}),
         quick("settingsBorders", trNoop("Borders"), trNoop("Lines around cards and next to the sidebar."), "settings.cardBorder",
               {{"settings.cardBorder", same}, {"settings.sidebarEdge", same}}),
         quick("settingsDescriptions", trNoop("Descriptions"), trNoop("The smaller text under each title."), "settings.description",
               {{"settings.description", same}}),
         quick("settingsSwitches", trNoop("Switches and Save"), trNoop("Switches that are on, and the Save button."), "settings.switch",
               {{"settings.switch", same}, {"settings.save", same}})}));
    sets.push_back(quickSet(
        PreviewScene::Editor, trNoop("Simple View"), trNoop("The main colors of the editor's Simple view."),
        {quick("editorBackground", trNoop("Background"), trNoop("Behind the notes and the key pad."), "editor.window",
               {{"editor.window", same}}),
         quick("editorCells", trNoop("Tiles and keys"), trNoop("The tile for each moment, and the key pad."), "editor.grid",
               {{"editor.grid", same}}),
         quick("editorAccent", trNoop("Cursor and selection"), trNoop("The chosen tile, the playhead and selections."),
               "editor.accent", {{"editor.accent", same}, {"editor.hover", soft(0.18)}}),
         quick("editorNotes", trNoop("Plain notes"), trNoop("Notes when you pick Plain notes."), "editor.note",
               {{"editor.note", same}}),
         quick("editorPanel", trNoop("Info panel"), trNoop("The box with the song name and BPM."), "editor.panel",
               {{"editor.panel", same}})}));
    sets.push_back(quickSet(
        PreviewScene::Timeline, trNoop("Advanced View"), trNoop("The main colors of the editor's timeline."),
        {quick("timelineTrack", trNoop("Track"), trNoop("Behind the notes, with a soft stripe on every other bar."),
               "editor.timeline", {{"editor.timeline", same}, {"editor.timelineStripe", stripe}}),
         quick("timelineLines", trNoop("Bar lines"), trNoop("The lines between bars, beats and keys."), "editor.timelineLine",
               {{"editor.timelineLine", same}}),
         quick("timelineTop", trNoop("Top row notes"), trNoop("Notes for the keys Y to P."), "editor.noteTop",
               {{"editor.noteTop", same}}),
         quick("timelineMiddle", trNoop("Middle row notes"), trNoop("Notes for the keys H to the semicolon."),
               "editor.noteMiddle", {{"editor.noteMiddle", same}}),
         quick("timelineBottom", trNoop("Bottom row notes"), trNoop("Notes for the keys N to the slash."),
               "editor.noteBottom", {{"editor.noteBottom", same}})}));
    return sets;
}

std::vector<QuickColor> makeQuickColors()
{
    const auto same = [](const QColor &c) { return c; };
    const auto soft = [](qreal alpha) { return [alpha](const QColor &c) { return withAlpha(c, alpha); }; };
    std::vector<QuickColor> list;
    list.push_back(quick("accent", trNoop("Accent"), trNoop("Buttons, highlights, progress and the active tab."), "app.accent",
                         {{"app.accent", same},
                          {"footer.played", same},
                          {"footer.handle", same},
                          {"drawer.activeStart", same},
                          {"card.selected", same},
                          {"popup.menuHover", same},
                          {"editor.accent", same},
                          {"settings.switch", same}}));
    list.push_back(quick("background", trNoop("Background"), trNoop("Behind the song list, Settings and the editor."), "main.window",
                         {{"main.window", same},
                          {"editor.window", same},
                          {"settings.content", same},
                          {"settings.sidebar", same},
                          {"drawer.fill", same}}));
    list.push_back(quick("cards", trNoop("Cards and boxes"), trNoop("Song cards, menus, the search box and Settings cards."), "card.fill",
                         {{"app.surface", same},
                          {"card.fill", same},
                          {"settings.card", same},
                          {"popup.menuFill", same},
                          {"main.searchFill", same},
                          {"footer.speedFill", same}}));
    list.push_back(quick("text", trNoop("Text"), trNoop("Titles, labels and everything you read."), "app.text",
                         {{"app.text", same},
                          {"card.text", same},
                          {"footer.text", same},
                          {"main.searchText", same},
                          {"footer.speedText", same},
                          {"card.label", soft(0.8)},
                          {"settings.description", soft(0.7)}}));
    list.push_back(quick("player", trNoop("Player bar"), trNoop("The bar at the bottom with the play buttons."), "footer.fill",
                         {{"footer.fill", same}}));
    return list;
}

using ColorList = std::initializer_list<std::pair<const char *, const char *>>;

ThemeColors toColors(ColorList colors)
{
    ThemeColors result;
    for (const auto &[slotId, value] : colors) {
        result[QString::fromLatin1(slotId)] = QColor(QString::fromLatin1(value));
    }
    return result;
}

ThemeDefinition preset(const char *id, const char *name, ColorList light, ColorList dark,
                       SeasonalEffect effect = SeasonalEffect::None)
{
    ThemeDefinition definition;
    definition.id = QString::fromLatin1(id);
    definition.name = tr(name);
    definition.light = toColors(light);
    definition.dark = toColors(dark);
    definition.builtIn = true;
    definition.seasonalEffect = effect;
    return definition;
}

std::vector<ThemeDefinition> makeBuiltIns()
{
    std::vector<ThemeDefinition> themes;
    themes.push_back(preset(kDefaultThemeId, trNoop("Default"), {}, {}));
    themes.push_back(preset(
        "builtin-midnight", trNoop("Indigo"),
        {{"app.surface", "#f6f7ff"},       {"app.text", "#2a2f5c"},        {"app.accent", "#5b5fe0"},
         {"main.window", "#eef0ff"},       {"main.searchFill", "#e3e6ff"}, {"main.searchText", "#2a2f5c"},
         {"main.scrollbar", "#c3c8f5"},    {"card.fill", "#ffffff"},       {"card.edge", "#d9ddff"},
         {"card.label", "#4a4f86"},        {"footer.fill", "#ffffff"},     {"footer.edge", "#d9ddff"},
         {"footer.track", "#c3c8f5"},      {"footer.played", "#5b5fe0"},   {"footer.handle", "#4338ca"},
         {"footer.speedFill", "#e3e6ff"},  {"footer.speedText", "#2a2f5c"}, {"drawer.fill", "#f6f7ff"},
         {"drawer.activeStart", "#6366f1"}, {"settings.content", "#f6f7ff"},
         {"settings.sidebar", "#ffffff"},  {"settings.card", "#eef0ff"},   {"settings.cardBorder", "#d9ddff"},
         {"editor.accent", "#5b5fe0"}},
        {{"app.surface", "#141a2e"},       {"app.text", "#c7d2fe"},        {"app.accent", "#818cf8"},
         {"main.window", "#0f1424"},       {"main.searchFill", "#1b2340"}, {"card.fill", "#18203a"},
         {"card.edge", "#0b0f1c"},         {"footer.fill", "#121933"},     {"footer.edge", "#0b0f1c"},
         {"footer.track", "#3a4470"},      {"footer.played", "#818cf8"},   {"footer.handle", "#a5b4fc"},
         {"footer.speedFill", "#1b2340"},  {"drawer.fill", "#121933"},     {"drawer.activeStart", "#6366f1"},
         {"popup.menuFill", "#18203a"},  {"settings.content", "#141a2e"},
         {"settings.sidebar", "#121933"},  {"settings.card", "#18203a"},   {"editor.window", "#141a2e"},
         {"editor.accent", "#818cf8"}}));
    themes.push_back(preset(
        "builtin-forest", trNoop("Green"),
        {{"app.surface", "#f6faf6"},       {"app.text", "#24402c"},        {"app.accent", "#2f8a4a"},
         {"main.window", "#eef6ef"},       {"main.searchFill", "#e0efe3"}, {"main.searchText", "#24402c"},
         {"main.scrollbar", "#b5d6bd"},    {"card.fill", "#ffffff"},       {"card.edge", "#cfe5d4"},
         {"card.label", "#3d6147"},        {"card.author", "#1f9e86"},     {"footer.fill", "#ffffff"},
         {"footer.edge", "#cfe5d4"},       {"footer.track", "#b5d6bd"},    {"footer.played", "#2f8a4a"},
         {"footer.handle", "#1f6e38"},     {"footer.speedFill", "#e0efe3"}, {"footer.speedText", "#24402c"},
         {"drawer.fill", "#f6faf6"},       {"drawer.activeStart", "#3f8f55"}, 
         {"settings.content", "#f6faf6"},  {"settings.sidebar", "#ffffff"}, {"settings.card", "#eef6ef"},
         {"settings.cardBorder", "#cfe5d4"}, {"editor.accent", "#2f8a4a"}},
        {{"app.surface", "#17201b"},       {"app.text", "#c8dccb"},        {"app.accent", "#6fbf73"},
         {"main.window", "#121a15"},       {"main.searchFill", "#1d2921"}, {"card.fill", "#1b261f"},
         {"card.edge", "#0c120e"},         {"card.author", "#7dd3c0"},     {"footer.fill", "#16201a"},
         {"footer.edge", "#0c120e"},       {"footer.track", "#3c5244"},    {"footer.played", "#6fbf73"},
         {"footer.handle", "#9be09f"},     {"footer.speedFill", "#1d2921"}, {"drawer.fill", "#16201a"},
         {"drawer.activeStart", "#3f8f55"}, {"popup.menuFill", "#1b261f"},
         {"settings.content", "#17201b"},  {"settings.sidebar", "#16201a"}, {"settings.card", "#1b261f"},
         {"editor.window", "#17201b"},
         {"editor.accent", "#6fbf73"}}));
    themes.push_back(preset(
        "builtin-sunset", trNoop("Orange"),
        {{"app.surface", "#fff8f3"},       {"app.text", "#4a2c2a"},        {"app.accent", "#e8643c"},
         {"main.window", "#fff1e8"},       {"main.searchFill", "#ffe4d4"}, {"main.searchText", "#4a2c2a"},
         {"main.scrollbar", "#f7c0a6"},    {"card.fill", "#ffffff"},       {"card.edge", "#ffd3bd"},
         {"card.label", "#7a4a3f"},        {"footer.fill", "#ffffff"},     {"footer.edge", "#ffd3bd"},
         {"footer.track", "#f7c0a6"},      {"footer.played", "#e8643c"},   {"footer.handle", "#c2410c"},
         {"footer.speedFill", "#ffe4d4"},  {"footer.speedText", "#4a2c2a"}, {"drawer.fill", "#fff8f3"},
         {"drawer.activeStart", "#ff6b6b"}, {"settings.content", "#fff8f3"},
         {"settings.sidebar", "#ffffff"},  {"settings.card", "#fff1e8"},   {"settings.cardBorder", "#ffd3bd"},
         {"editor.accent", "#e8643c"}},
        {{"app.surface", "#221a26"},       {"app.text", "#f3d9c9"},        {"app.accent", "#ff8a5c"},
         {"main.window", "#1c1520"},       {"main.searchFill", "#2c2130"}, {"card.fill", "#2a1f2e"},
         {"card.edge", "#120c14"},         {"footer.fill", "#241b28"},     {"footer.edge", "#120c14"},
         {"footer.track", "#5a4552"},      {"footer.played", "#ff8a5c"},   {"footer.handle", "#ffb38a"},
         {"footer.speedFill", "#2c2130"},  {"drawer.fill", "#241b28"},     {"drawer.activeStart", "#ff6b6b"},
         {"popup.menuFill", "#2a1f2e"},  {"settings.content", "#221a26"},
         {"settings.sidebar", "#241b28"},  {"settings.card", "#2a1f2e"},   {"editor.window", "#221a26"},
         {"editor.accent", "#ff8a5c"}}));
    themes.push_back(preset(
        "builtin-sakura", trNoop("Pink"),
        {{"app.surface", "#fff7fa"},       {"app.text", "#5b3a4a"},        {"app.accent", "#e86a9a"},
         {"main.window", "#fff0f5"},       {"main.searchFill", "#fde4ee"}, {"main.searchText", "#5b3a4a"},
         {"main.scrollbar", "#f0b6cb"},    {"card.fill", "#ffffff"},       {"card.edge", "#f9cfdf"},
         {"card.label", "#8a5a70"},        {"footer.fill", "#ffffff"},     {"footer.edge", "#f9cfdf"},
         {"footer.track", "#f2b8cd"},      {"footer.played", "#e86a9a"},   {"footer.handle", "#d94f86"},
         {"footer.speedFill", "#fde4ee"},  {"footer.speedText", "#5b3a4a"}, {"drawer.fill", "#fff7fa"},
         {"drawer.activeStart", "#f07aa8"}, {"settings.content", "#fff7fa"},
         {"settings.sidebar", "#ffffff"},  {"settings.card", "#fff0f5"},   {"settings.cardBorder", "#f9cfdf"},
         {"editor.accent", "#d94f86"}},
        {{"app.surface", "#261a21"},       {"app.text", "#f5d5e3"},        {"app.accent", "#f472b6"},
         {"main.window", "#1e141a"},       {"main.searchFill", "#2f2029"}, {"card.fill", "#2c1d26"},
         {"card.edge", "#140c11"},         {"footer.fill", "#241820"},     {"footer.edge", "#140c11"},
         {"footer.track", "#5c3b4c"},      {"footer.played", "#f472b6"},   {"footer.handle", "#f9a8d4"},
         {"footer.speedFill", "#2f2029"},  {"drawer.fill", "#241820"},     {"drawer.activeStart", "#f07aa8"},
         {"popup.menuFill", "#2c1d26"},  {"settings.content", "#261a21"},
         {"settings.sidebar", "#241820"},  {"settings.card", "#2c1d26"},   {"editor.window", "#261a21"},
         {"editor.accent", "#f472b6"}}));
    themes.push_back(preset(
        "builtin-ocean", trNoop("Blue"),
        {{"app.surface", "#f5fbff"},       {"app.text", "#1f3b57"},        {"app.accent", "#1e88c8"},
         {"main.window", "#eef7fd"},       {"main.searchFill", "#dceefa"}, {"main.searchText", "#1f3b57"},
         {"card.fill", "#ffffff"},         {"card.edge", "#cfe6f5"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#cfe6f5"},       {"footer.track", "#a9cde6"},    {"footer.played", "#1e88c8"},
         {"footer.handle", "#0f6aa3"},     {"footer.speedFill", "#dceefa"}, {"footer.speedText", "#1f3b57"},
         {"drawer.activeStart", "#1e88c8"}, {"settings.content", "#f5fbff"},
         {"settings.sidebar", "#ffffff"},  {"settings.card", "#eef7fd"},   {"settings.cardBorder", "#cfe6f5"},
         {"editor.accent", "#1e88c8"}},
        {{"app.surface", "#0f1d2b"},       {"app.text", "#cfe3f5"},        {"app.accent", "#38a3e0"},
         {"main.window", "#0b1622"},       {"main.searchFill", "#142636"}, {"card.fill", "#13253a"},
         {"card.edge", "#071019"},         {"footer.fill", "#0f2131"},     {"footer.edge", "#071019"},
         {"footer.track", "#2c4a63"},      {"footer.played", "#38a3e0"},   {"footer.handle", "#7cc7f2"},
         {"footer.speedFill", "#142636"},  {"drawer.fill", "#0f2131"},     {"drawer.activeStart", "#1e88c8"},
         {"popup.menuFill", "#13253a"},  {"settings.content", "#0f1d2b"},
         {"settings.sidebar", "#0f2131"},  {"settings.card", "#13253a"},   {"editor.window", "#0f1d2b"},
         {"editor.accent", "#38a3e0"}}));
    themes.push_back(preset(
        "builtin-paper", trNoop("Black and White"),
        {{"app.surface", "#ffffff"},       {"app.text", "#111111"},        {"app.accent", "#111111"},
         {"main.window", "#fafafa"},       {"main.searchFill", "#efefef"}, {"main.searchText", "#111111"},
         {"main.searchIcon", "#555555"},   {"card.fill", "#ffffff"},       {"card.edge", "#111111"},
         {"card.label", "#444444"},        {"card.author", "#111111"},     {"card.transcriber", "#111111"},
         {"card.bpm", "#111111"},          {"footer.edge", "#111111"},     {"footer.track", "#bdbdbd"},
         {"footer.played", "#111111"},     {"footer.handle", "#111111"},   {"footer.play", "#111111"},
         {"footer.skip", "#555555"},       {"footer.loop", "#111111"},     {"footer.speedFill", "#efefef"},
         {"footer.speedText", "#111111"},  {"drawer.activeStart", "#333333"}, 
         {"settings.content", "#ffffff"},  {"settings.card", "#fafafa"},   {"editor.note", "#111111"},
         {"editor.accent", "#111111"}},
        {{"app.surface", "#111111"},       {"app.text", "#eeeeee"},        {"app.accent", "#8a8a8a"},
         {"main.window", "#0a0a0a"},       {"main.searchFill", "#1c1c1c"}, {"main.searchText", "#eeeeee"},
         {"main.searchIcon", "#aaaaaa"},   {"card.fill", "#141414"},       {"card.edge", "#333333"},
         {"card.label", "#bbbbbb"},        {"card.author", "#eeeeee"},     {"card.transcriber", "#eeeeee"},
         {"card.bpm", "#eeeeee"},          {"footer.fill", "#111111"},     {"footer.edge", "#333333"},
         {"footer.track", "#555555"},      {"footer.played", "#ffffff"},   {"footer.handle", "#ffffff"},
         {"footer.play", "#ffffff"},       {"footer.skip", "#aaaaaa"},     {"footer.loop", "#eeeeee"},
         {"footer.speedFill", "#1c1c1c"},  {"footer.speedText", "#eeeeee"}, {"drawer.fill", "#111111"},
         {"drawer.activeStart", "#444444"}, {"popup.menuFill", "#141414"},
         {"settings.content", "#111111"},  {"settings.sidebar", "#0a0a0a"}, {"settings.card", "#141414"},
         {"editor.window", "#111111"},     {"editor.note", "#ffffff"},
         {"editor.accent", "#ffffff"}}));
    return themes;
}

struct SeasonalWindow {
    const char *id;
    int startMonth;
    int startDay;
    int endMonth;
    int endDay;
};

constexpr SeasonalWindow kSeasonalWindows[] = {
    {"builtin-seasonal-christmas", 12, 1, 1, 2},
    {"builtin-seasonal-newyear", 12, 28, 1, 7},
    {"builtin-seasonal-lunar", 1, 20, 2, 20},
    {"builtin-seasonal-valentine", 2, 7, 2, 16},
    {"builtin-seasonal-spring", 3, 20, 4, 25},
    {"builtin-seasonal-rain", 4, 26, 6, 14},
    {"builtin-seasonal-summer", 6, 15, 8, 31},
    {"builtin-seasonal-halloween", 10, 15, 11, 2},
    {"builtin-seasonal-autumn", 11, 10, 11, 30},
};

bool inSeasonalWindow(const SeasonalWindow &w, const QDate &date)
{
    const int md = date.month() * 100 + date.day();
    const int start = w.startMonth * 100 + w.startDay;
    const int end = w.endMonth * 100 + w.endDay;
    if (start <= end) {
        return md >= start && md <= end;
    }
    return md >= start || md <= end;
}

std::vector<ThemeDefinition> makeSeasonal()
{
    std::vector<ThemeDefinition> themes;
    themes.push_back(preset(
        "builtin-seasonal-christmas", trNoop("Christmas"),
        {{"app.surface", "#f8fbf8"},       {"app.text", "#1e3327"},        {"app.accent", "#c62828"},
         {"main.window", "#f1f6f1"},       {"main.searchFill", "#e2ece3"}, {"main.searchText", "#1e3327"},
         {"card.fill", "#ffffff"},         {"card.edge", "#c8decb"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#c8decb"},       {"footer.track", "#c8decb"},    {"footer.played", "#c62828"},
         {"footer.handle", "#2e7d32"},     {"footer.play", "#c62828"},     {"footer.speedFill", "#e2ece3"},
         {"footer.speedText", "#1e3327"},  {"drawer.fill", "#f4f9f4"},     {"drawer.activeStart", "#2e7d32"},
         {"card.favorite", "#c62828"},     {"settings.content", "#f5faf5"}, {"settings.sidebar", "#ffffff"},
         {"settings.card", "#eaf3eb"},     {"settings.cardBorder", "#c8decb"}, {"editor.accent", "#c62828"}},
        {{"app.surface", "#16241c"},       {"app.text", "#eef5ef"},        {"app.accent", "#ef5350"},
         {"main.window", "#101b15"},       {"main.searchFill", "#1b2c22"}, {"card.fill", "#192a20"},
         {"card.edge", "#2d4a39"},         {"footer.fill", "#132018"},     {"footer.edge", "#2d4a39"},
         {"footer.track", "#2f4f3c"},      {"footer.played", "#ef5350"},   {"footer.handle", "#f5c542"},
         {"footer.play", "#c62828"},       {"footer.speedFill", "#1b2c22"}, {"drawer.fill", "#132018"},
         {"drawer.activeStart", "#2e7d32"}, {"popup.menuFill", "#192a20"}, {"settings.content", "#142119"},
         {"settings.sidebar", "#101b15"},  {"settings.card", "#1b2c22"},   {"settings.cardBorder", "#2d4a39"},
         {"editor.window", "#142119"},     {"editor.accent", "#ef5350"}},
        SeasonalEffect::Snow));
    themes.push_back(preset(
        "builtin-seasonal-newyear", trNoop("New Year"),
        {{"app.surface", "#fbf9f2"},       {"app.text", "#1d2238"},        {"app.accent", "#c5941f"},
         {"main.window", "#f3efe2"},       {"main.searchFill", "#e8e1cc"}, {"main.searchText", "#1d2238"},
         {"card.fill", "#ffffff"},         {"card.edge", "#dfd3b2"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#dfd3b2"},       {"footer.track", "#d9ccb0"},    {"footer.played", "#c5941f"},
         {"footer.handle", "#a67910"},     {"footer.play", "#c5941f"},     {"footer.speedFill", "#e8e1cc"},
         {"footer.speedText", "#1d2238"},  {"drawer.fill", "#f7f3e8"},     {"drawer.activeStart", "#1d2238"},
         {"settings.content", "#faf7ef"},  {"settings.sidebar", "#ffffff"}, {"settings.card", "#f1ebdc"},
         {"settings.cardBorder", "#dfd3b2"}, {"editor.accent", "#c5941f"}},
        {{"app.surface", "#15192d"},       {"app.text", "#f5f1e4"},        {"app.accent", "#f2c14e"},
         {"main.window", "#0e1121"},       {"main.searchFill", "#1a1f38"}, {"card.fill", "#181d34"},
         {"card.edge", "#32385a"},         {"footer.fill", "#111527"},     {"footer.edge", "#32385a"},
         {"footer.track", "#33395a"},      {"footer.played", "#f2c14e"},   {"footer.handle", "#ffe082"},
         {"footer.play", "#d9a520"},       {"footer.speedFill", "#1a1f38"}, {"drawer.fill", "#111527"},
         {"drawer.activeStart", "#3d4675"}, {"popup.menuFill", "#181d34"}, {"settings.content", "#131729"},
         {"settings.sidebar", "#0e1121"},  {"settings.card", "#1b203a"},   {"settings.cardBorder", "#32385a"},
         {"editor.window", "#131729"},     {"editor.accent", "#f2c14e"}},
        SeasonalEffect::Confetti));
    themes.push_back(preset(
        "builtin-seasonal-valentine", trNoop("Valentine's Day"),
        {{"app.surface", "#fff7f9"},       {"app.text", "#421e2b"},        {"app.accent", "#e11d64"},
         {"main.window", "#fdedf2"},       {"main.searchFill", "#fad9e4"}, {"main.searchText", "#421e2b"},
         {"card.fill", "#ffffff"},         {"card.edge", "#f5c2d3"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#f5c2d3"},       {"footer.track", "#f0b6c9"},    {"footer.played", "#e11d64"},
         {"footer.handle", "#be1250"},     {"footer.play", "#e11d64"},     {"footer.speedFill", "#fad9e4"},
         {"footer.speedText", "#421e2b"},  {"drawer.fill", "#fff1f6"},     {"drawer.activeStart", "#e11d64"},
         {"card.favorite", "#e11d64"},     {"settings.content", "#fff5f8"}, {"settings.sidebar", "#ffffff"},
         {"settings.card", "#fce8ef"},     {"settings.cardBorder", "#f5c2d3"}, {"editor.accent", "#e11d64"}},
        {{"app.surface", "#28151f"},       {"app.text", "#fce3ec"},        {"app.accent", "#fb5c94"},
         {"main.window", "#1d0f17"},       {"main.searchFill", "#321a27"}, {"card.fill", "#2c1722"},
         {"card.edge", "#4c283b"},         {"footer.fill", "#21111a"},     {"footer.edge", "#4c283b"},
         {"footer.track", "#5c3047"},      {"footer.played", "#fb5c94"},   {"footer.handle", "#fda4c4"},
         {"footer.play", "#e11d64"},       {"footer.speedFill", "#321a27"}, {"drawer.fill", "#21111a"},
         {"drawer.activeStart", "#be1250"}, {"popup.menuFill", "#2c1722"}, {"settings.content", "#24131c"},
         {"settings.sidebar", "#1d0f17"},  {"settings.card", "#311a26"},   {"settings.cardBorder", "#4c283b"},
         {"editor.window", "#24131c"},     {"editor.accent", "#fb5c94"}},
        SeasonalEffect::Hearts));
    themes.push_back(preset(
        "builtin-seasonal-spring", trNoop("Spring Blossom"),
        {{"app.surface", "#fff9fb"},       {"app.text", "#3e2730"},        {"app.accent", "#ec709b"},
         {"main.window", "#fcf0f4"},       {"main.searchFill", "#f7dfe7"}, {"main.searchText", "#3e2730"},
         {"card.fill", "#ffffff"},         {"card.edge", "#f3cedb"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#f3cedb"},       {"footer.track", "#ecc2d1"},    {"footer.played", "#ec709b"},
         {"footer.handle", "#d44d7d"},     {"footer.play", "#ec709b"},     {"footer.speedFill", "#f7dfe7"},
         {"footer.speedText", "#3e2730"},  {"drawer.fill", "#fff5f8"},     {"drawer.activeStart", "#ec709b"},
         {"settings.content", "#fff7fa"},  {"settings.sidebar", "#ffffff"}, {"settings.card", "#f9e9ef"},
         {"settings.cardBorder", "#f3cedb"}, {"editor.accent", "#d44d7d"}},
        {{"app.surface", "#23191f"},       {"app.text", "#f7e4ec"},        {"app.accent", "#f79bb9"},
         {"main.window", "#1a1217"},       {"main.searchFill", "#2d2028"}, {"card.fill", "#271c22"},
         {"card.edge", "#422f3a"},         {"footer.fill", "#1e151a"},     {"footer.edge", "#422f3a"},
         {"footer.track", "#4f3845"},      {"footer.played", "#f79bb9"},   {"footer.handle", "#fcc5d7"},
         {"footer.play", "#ec709b"},       {"footer.speedFill", "#2d2028"}, {"drawer.fill", "#1e151a"},
         {"drawer.activeStart", "#b54970"}, {"popup.menuFill", "#271c22"}, {"settings.content", "#21171d"},
         {"settings.sidebar", "#1a1217"},  {"settings.card", "#2d2027"},   {"settings.cardBorder", "#422f3a"},
         {"editor.window", "#21171d"},     {"editor.accent", "#f79bb9"}},
        SeasonalEffect::Petals));
    themes.push_back(preset(
        "builtin-seasonal-halloween", trNoop("Halloween"),
        {{"app.surface", "#fdf8f2"},       {"app.text", "#2b1d14"},        {"app.accent", "#e65c00"},
         {"main.window", "#f5ebe0"},       {"main.searchFill", "#ebd9c5"}, {"main.searchText", "#2b1d14"},
         {"card.fill", "#ffffff"},         {"card.edge", "#e3c5a6"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#e3c5a6"},       {"footer.track", "#d9b796"},    {"footer.played", "#e65c00"},
         {"footer.handle", "#b84500"},     {"footer.play", "#e65c00"},     {"footer.speedFill", "#ebd9c5"},
         {"footer.speedText", "#2b1d14"},  {"drawer.fill", "#faf2e8"},     {"drawer.activeStart", "#6a1b9a"},
         {"settings.content", "#fcf5ed"},  {"settings.sidebar", "#ffffff"}, {"settings.card", "#f2e5d7"},
         {"settings.cardBorder", "#e3c5a6"}, {"editor.accent", "#e65c00"}},
        {{"app.surface", "#1d1624"},       {"app.text", "#f5e6d3"},        {"app.accent", "#ff7a18"},
         {"main.window", "#140f19"},       {"main.searchFill", "#271e30"}, {"card.fill", "#211929"},
         {"card.edge", "#3e2e4d"},         {"footer.fill", "#18121f"},     {"footer.edge", "#3e2e4d"},
         {"footer.track", "#4a355c"},      {"footer.played", "#ff7a18"},   {"footer.handle", "#ffb347"},
         {"footer.play", "#e65c00"},       {"footer.speedFill", "#271e30"}, {"drawer.fill", "#18121f"},
         {"drawer.activeStart", "#7b2cbf"}, {"popup.menuFill", "#211929"}, {"settings.content", "#1a1420"},
         {"settings.sidebar", "#140f19"},  {"settings.card", "#261d30"},   {"settings.cardBorder", "#3e2e4d"},
         {"editor.window", "#1a1420"},     {"editor.accent", "#ff7a18"}},
        SeasonalEffect::Bats));
    themes.push_back(preset(
        "builtin-seasonal-autumn", trNoop("Autumn"),
        {{"app.surface", "#fdf7f0"},       {"app.text", "#362216"},        {"app.accent", "#c95b1e"},
         {"main.window", "#f5eadc"},       {"main.searchFill", "#ead8c3"}, {"main.searchText", "#362216"},
         {"card.fill", "#ffffff"},         {"card.edge", "#e2c4a5"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#e2c4a5"},       {"footer.track", "#d7b490"},    {"footer.played", "#c95b1e"},
         {"footer.handle", "#9e4312"},     {"footer.play", "#c95b1e"},     {"footer.speedFill", "#ead8c3"},
         {"footer.speedText", "#362216"},  {"drawer.fill", "#faf1e6"},     {"drawer.activeStart", "#c95b1e"},
         {"settings.content", "#fbf4eb"},  {"settings.sidebar", "#ffffff"}, {"settings.card", "#f2e4d3"},
         {"settings.cardBorder", "#e2c4a5"}, {"editor.accent", "#c95b1e"}},
        {{"app.surface", "#231812"},       {"app.text", "#f5e3d0"},        {"app.accent", "#e8833a"},
         {"main.window", "#1a110d"},       {"main.searchFill", "#2f2018"}, {"card.fill", "#271b14"},
         {"card.edge", "#473124"},         {"footer.fill", "#1e140f"},     {"footer.edge", "#473124"},
         {"footer.track", "#563b2b"},      {"footer.played", "#e8833a"},   {"footer.handle", "#f5b06e"},
         {"footer.play", "#c95b1e"},       {"footer.speedFill", "#2f2018"}, {"drawer.fill", "#1e140f"},
         {"drawer.activeStart", "#b54f16"}, {"popup.menuFill", "#271b14"}, {"settings.content", "#201610"},
         {"settings.sidebar", "#1a110d"},  {"settings.card", "#2d1f17"},   {"settings.cardBorder", "#473124"},
         {"editor.window", "#201610"},     {"editor.accent", "#e8833a"}},
        SeasonalEffect::Leaves));
    themes.push_back(preset(
        "builtin-seasonal-lunar", trNoop("Lunar New Year"),
        {{"app.surface", "#fff8f3"},       {"app.text", "#3a1612"},        {"app.accent", "#c82820"},
         {"main.window", "#f8ebe2"},       {"main.searchFill", "#f0dad0"}, {"main.searchText", "#3a1612"},
         {"card.fill", "#ffffff"},         {"card.edge", "#ecc2b5"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#ecc2b5"},       {"footer.track", "#e5b6a6"},    {"footer.played", "#c82820"},
         {"footer.handle", "#c99618"},     {"footer.play", "#c82820"},     {"footer.speedFill", "#f0dad0"},
         {"footer.speedText", "#3a1612"},  {"drawer.fill", "#fdf2ec"},     {"drawer.activeStart", "#c82820"},
         {"card.favorite", "#c82820"},     {"settings.content", "#fcf4ef"}, {"settings.sidebar", "#ffffff"},
         {"settings.card", "#f7e5dc"},     {"settings.cardBorder", "#ecc2b5"}, {"editor.accent", "#c82820"}},
        {{"app.surface", "#261212"},       {"app.text", "#faead8"},        {"app.accent", "#e34234"},
         {"main.window", "#1a0b0b"},       {"main.searchFill", "#341818"}, {"card.fill", "#2a1414"},
         {"card.edge", "#4f2622"},         {"footer.fill", "#1e0d0d"},     {"footer.edge", "#4f2622"},
         {"footer.track", "#5a2b25"},      {"footer.played", "#e34234"},   {"footer.handle", "#f5c542"},
         {"footer.play", "#c82820"},       {"footer.speedFill", "#341818"}, {"drawer.fill", "#1e0d0d"},
         {"drawer.activeStart", "#a9201a"}, {"popup.menuFill", "#2a1414"}, {"settings.content", "#221010"},
         {"settings.sidebar", "#1a0b0b"},  {"settings.card", "#301717"},   {"settings.cardBorder", "#4f2622"},
         {"editor.window", "#221010"},     {"editor.accent", "#f5c542"}},
        SeasonalEffect::Lanterns));
    themes.push_back(preset(
        "builtin-seasonal-rain", trNoop("Rainy Day"),
        {{"app.surface", "#f4f7fa"},       {"app.text", "#1e2e3d"},        {"app.accent", "#3b6e8c"},
         {"main.window", "#e8eff5"},       {"main.searchFill", "#d7e2ec"}, {"main.searchText", "#1e2e3d"},
         {"card.fill", "#ffffff"},         {"card.edge", "#c3d3e0"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#c3d3e0"},       {"footer.track", "#b9cbd9"},    {"footer.played", "#3b6e8c"},
         {"footer.handle", "#2c5570"},     {"footer.play", "#3b6e8c"},     {"footer.speedFill", "#d7e2ec"},
         {"footer.speedText", "#1e2e3d"},  {"drawer.fill", "#eff4f8"},     {"drawer.activeStart", "#3b6e8c"},
         {"settings.content", "#f2f6fa"},  {"settings.sidebar", "#ffffff"}, {"settings.card", "#e3ecf3"},
         {"settings.cardBorder", "#c3d3e0"}, {"editor.accent", "#3b6e8c"}},
        {{"app.surface", "#161f28"},       {"app.text", "#dbe7f2"},        {"app.accent", "#6da4c7"},
         {"main.window", "#10171f"},       {"main.searchFill", "#1e2935"}, {"card.fill", "#1a242f"},
         {"card.edge", "#2e3f50"},         {"footer.fill", "#131b23"},     {"footer.edge", "#2e3f50"},
         {"footer.track", "#334659"},      {"footer.played", "#6da4c7"},   {"footer.handle", "#9bc7e3"},
         {"footer.play", "#3b6e8c"},       {"footer.speedFill", "#1e2935"}, {"drawer.fill", "#131b23"},
         {"drawer.activeStart", "#2d5975"}, {"popup.menuFill", "#1a242f"}, {"settings.content", "#141d26"},
         {"settings.sidebar", "#10171f"},  {"settings.card", "#1e2a36"},   {"settings.cardBorder", "#2e3f50"},
         {"editor.window", "#141d26"},     {"editor.accent", "#6da4c7"}},
        SeasonalEffect::Rain));
    themes.push_back(preset(
        "builtin-seasonal-summer", trNoop("Summer Night"),
        {{"app.surface", "#f5f8f2"},       {"app.text", "#1f2e24"},        {"app.accent", "#b88918"},
         {"main.window", "#ebf1e6"},       {"main.searchFill", "#dbe5d4"}, {"main.searchText", "#1f2e24"},
         {"card.fill", "#ffffff"},         {"card.edge", "#c7d6bc"},       {"footer.fill", "#ffffff"},
         {"footer.edge", "#c7d6bc"},       {"footer.track", "#bdceb1"},    {"footer.played", "#b88918"},
         {"footer.handle", "#2e6b4e"},     {"footer.play", "#2e6b4e"},     {"footer.speedFill", "#dbe5d4"},
         {"footer.speedText", "#1f2e24"},  {"drawer.fill", "#f0f5ec"},     {"drawer.activeStart", "#2e6b4e"},
         {"settings.content", "#f3f7f0"},  {"settings.sidebar", "#ffffff"}, {"settings.card", "#e5ede0"},
         {"settings.cardBorder", "#c7d6bc"}, {"editor.accent", "#b88918"}},
        {{"app.surface", "#121c22"},       {"app.text", "#e7f0e6"},        {"app.accent", "#ecc95e"},
         {"main.window", "#0c1419"},       {"main.searchFill", "#1a2830"}, {"card.fill", "#152229"},
         {"card.edge", "#29404b"},         {"footer.fill", "#0e171c"},     {"footer.edge", "#29404b"},
         {"footer.track", "#2f4956"},      {"footer.played", "#ecc95e"},   {"footer.handle", "#ffe799"},
         {"footer.play", "#2e6b4e"},       {"footer.speedFill", "#1a2830"}, {"drawer.fill", "#0e171c"},
         {"drawer.activeStart", "#2b5e4a"}, {"popup.menuFill", "#152229"}, {"settings.content", "#101a20"},
         {"settings.sidebar", "#0c1419"},  {"settings.card", "#182730"},   {"settings.cardBorder", "#29404b"},
         {"editor.window", "#101a20"},     {"editor.accent", "#ecc95e"}},
        SeasonalEffect::Fireflies));
    return themes;
}

}  // namespace

const std::vector<ThemeSection> &themeSections()
{
    static const std::vector<ThemeSection> sections = makeSections();
    return sections;
}

const ThemeSlot *findThemeSlot(const QString &id)
{
    for (const ThemeSection &section : themeSections()) {
        for (const ThemeSlot &entry : section.entries) {
            if (entry.id == id) {
                return &entry;
            }
        }
    }
    return nullptr;
}

const std::vector<QuickColorSet> &quickColorSets()
{
    static const std::vector<QuickColorSet> sets = makeQuickColorSets();
    return sets;
}

const QuickColorSet &quickColorSet(PreviewScene scene)
{
    for (const QuickColorSet &set : quickColorSets()) {
        if (set.scene == scene) {
            return set;
        }
    }
    return quickColorSets().front();
}

const std::vector<QuickColor> &themeQuickColors()
{
    return quickColorSet(PreviewScene::Main).colors;
}

void applyQuickColor(ThemeColors &colors, const QuickColor &quick, const QColor &color)
{
    for (const auto &[slotId, derive] : quick.targets) {
        colors[slotId] = derive(color);
    }
}

bool isSlotChanged(const ThemeColors &colors, const ThemeColors &start, const QString &slotId)
{
    const auto now = colors.find(slotId);
    const auto before = start.find(slotId);
    if (now == colors.end() || before == start.end()) {
        return (now == colors.end()) != (before == start.end());
    }
    return now->second != before->second;
}

void restoreSlot(ThemeColors &colors, const ThemeColors &start, const QString &slotId)
{
    if (const auto before = start.find(slotId); before != start.end()) {
        colors[slotId] = before->second;
    } else {
        colors.erase(slotId);
    }
}

bool isQuickColorChanged(const ThemeColors &colors, const ThemeColors &start, const QuickColor &quick)
{
    return std::any_of(quick.targets.begin(), quick.targets.end(),
                       [&](const auto &target) { return isSlotChanged(colors, start, target.first); });
}

void restoreQuickColor(ThemeColors &colors, const ThemeColors &start, const QuickColor &quick)
{
    for (const auto &target : quick.targets) {
        restoreSlot(colors, start, target.first);
    }
}

const std::vector<ThemeDefinition> &builtInThemes()
{
    static const std::vector<ThemeDefinition> themes = makeBuiltIns();
    return themes;
}

const ThemeDefinition *findBuiltInTheme(const QString &id)
{
    for (const ThemeDefinition &theme : builtInThemes()) {
        if (theme.id == id) {
            return &theme;
        }
    }
    return nullptr;
}

const std::vector<ThemeDefinition> &seasonalThemes()
{
    static const std::vector<ThemeDefinition> themes = makeSeasonal();
    return themes;
}

const ThemeDefinition *findSeasonalTheme(const QString &id)
{
    for (const ThemeDefinition &theme : seasonalThemes()) {
        if (theme.id == id) {
            return &theme;
        }
    }
    return nullptr;
}

bool isSeasonalThemeActive(const QString &id, const QDate &date)
{
    for (const SeasonalWindow &window : kSeasonalWindows) {
        if (id == QLatin1String(window.id)) {
            return inSeasonalWindow(window, date);
        }
    }
    return false;
}

std::vector<const ThemeDefinition *> activeSeasonalThemes(const QDate &date)
{
    std::vector<const ThemeDefinition *> result;
    for (const ThemeDefinition &theme : seasonalThemes()) {
        if (isSeasonalThemeActive(theme.id, date)) {
            result.push_back(&theme);
        }
    }
    return result;
}

QString defaultThemeId()
{
    return QString::fromLatin1(kDefaultThemeId);
}

Theme composeTheme(AppTheme base, const ThemeColors &colors)
{
    CoreColors core;
    const auto pick = [&colors](const char *id) -> std::optional<QColor> {
        const auto found = colors.find(QString::fromLatin1(id));
        return found == colors.end() ? std::nullopt : std::optional<QColor>(found->second);
    };
    core.background = pick("app.surface");
    core.fontColor = pick("app.text");
    core.hoverColor = pick("app.accent");
    Theme theme = Theme::build(base, core);
    for (const ThemeSection &section : themeSections()) {
        for (const ThemeSlot &entry : section.entries) {
            if (entry.core) {
                continue;
            }
            if (const auto found = colors.find(entry.id); found != colors.end()) {
                entry.write(theme, found->second);
            }
        }
    }
    const auto chosen = [&colors](const char *id) { return colors.count(QString::fromLatin1(id)) > 0; };
    if (!chosen("title.fill")) {
        theme.titleBarFill = theme.windowMain;
    }
    if (!chosen("title.text")) {
        theme.titleBarText = theme.fontColor;
    }
    if (!chosen("title.border")) {
        theme.windowBorder = theme.titleBarFill;
    }
    return theme;
}

Theme composeTheme(const ThemeDefinition &definition, AppTheme kind)
{
    Theme theme = composeTheme(kind, definition.colors(kind));
    theme.seasonalEffect = definition.seasonalEffect;
    return theme;
}

QString colorToText(const QColor &color)
{
    const QString rgb = color.name(QColor::HexRgb);
    if (color.alpha() == 255) {
        return rgb;
    }
    return rgb + QStringLiteral("%1").arg(color.alpha(), 2, 16, QLatin1Char('0'));
}

std::optional<QColor> colorFromText(const QString &text)
{
    static const QRegularExpression pattern(QStringLiteral("^#?([0-9a-fA-F]{6})([0-9a-fA-F]{2})?$"));
    const QRegularExpressionMatch match = pattern.match(text.trimmed());
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    QColor color(QLatin1Char('#') + match.captured(1));
    if (match.hasCaptured(2)) {
        color.setAlpha(match.captured(2).toInt(nullptr, 16));
    }
    return color;
}

}  // namespace sky
