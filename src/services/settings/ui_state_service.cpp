#include "services/settings/ui_state_service.hpp"

#include <algorithm>

#include "core/file_system.hpp"
#include "core/logger.hpp"
#include "core/text_file.hpp"

namespace sky {

namespace {

std::vector<std::string> stringList(const OrderedJson &raw, const char *key) {
    std::vector<std::string> values;
    const auto it = raw.find(key);
    if (it == raw.end() || !it->is_array()) {
        return values;
    }
    for (const OrderedJson &item : *it) {
        if (item.is_string()) {
            values.push_back(item.get<std::string>());
        }
    }
    return values;
}

OrderedJson toJsonArray(const std::vector<std::string> &values) {
    OrderedJson array = OrderedJson::array();
    for (const std::string &value : values) {
        array.push_back(value);
    }
    return array;
}

}  // namespace

UiStateService::UiStateService(std::filesystem::path dataDirectory, QObject *parent)
    : QObject(parent), m_path(dataDirectory / "ui-state.json") {}

void UiStateService::load() {
    m_raw = OrderedJson::object();
    std::error_code ec;
    if (std::filesystem::exists(m_path, ec)) {
        auto text = readTextFile(m_path);
        auto parsed =
            text ? parseJson<OrderedJson>(text.value()) : Result<OrderedJson>(text.error());
        if (parsed && parsed.value().is_object()) {
            m_raw = std::move(parsed).value();
        } else {
            Logger::warning("ui-state", "Ignoring unreadable ui-state.json");
        }
    }
    m_theme = m_raw.value("theme", OrderedJson()) == "dark" ? AppTheme::Dark : AppTheme::Light;
    m_favorites = stringList(m_raw, "favorites");
    m_recentPlays = stringList(m_raw, "recentPlays");
    if (legacyMigrationStatus() == "importing") {
        // The previous run stopped mid-import: the outcome is unknown, so the
        // persisted state must ask for a review instead of claiming success.
        OrderedJson migration = legacyMigration();
        migration["status"] = "needs_review";
        m_raw["legacyMigration"] = std::move(migration);
        save();
    }
}

bool UiStateService::save() {
    m_raw["theme"] = m_theme == AppTheme::Dark ? "dark" : "light";
    m_raw["favorites"] = toJsonArray(m_favorites);
    m_raw["recentPlays"] = toJsonArray(m_recentPlays);
    if (auto ensured = ensureDir(m_path.parent_path()); !ensured) {
        Logger::error("ui-state", ensured.error().details);
        return false;
    }
    if (auto written = atomicWrite(m_path, dumpJson(m_raw, 4)); !written) {
        Logger::error("ui-state", written.error().details);
        return false;
    }
    return true;
}

void UiStateService::setTheme(AppTheme theme) {
    if (theme == m_theme) {
        return;
    }
    m_theme = theme;
    save();
    emit themeChanged(theme);
}

void UiStateService::setFavorites(std::vector<std::string> names) {
    m_favorites = std::move(names);
    save();
    emit favoritesChanged();
}

void UiStateService::setRecentPlays(std::vector<std::string> names) {
    m_recentPlays = std::move(names);
    save();
    emit recentPlaysChanged();
}

std::string UiStateService::themeId() const {
    const auto found = m_raw.find("themeId");
    return found != m_raw.end() && found->is_string() ? found->get<std::string>() : std::string();
}

void UiStateService::setThemeId(const std::string &id) {
    if (themeId() == id) {
        return;
    }
    if (id.empty()) {
        m_raw.erase("themeId");
    } else {
        m_raw["themeId"] = id;
    }
    save();
}

std::string UiStateService::previousThemeId() const {
    const auto found = m_raw.find("previousThemeId");
    return found != m_raw.end() && found->is_string() ? found->get<std::string>() : std::string();
}

void UiStateService::setPreviousThemeId(const std::string &id) {
    if (previousThemeId() == id) {
        return;
    }
    if (id.empty()) {
        m_raw.erase("previousThemeId");
    } else {
        m_raw["previousThemeId"] = id;
    }
    save();
}

bool UiStateService::quickStartDone() const {
    const auto found = m_raw.find("quickStartDone");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setQuickStartDone() {
    if (quickStartDone()) {
        return;
    }
    m_raw["quickStartDone"] = true;
    save();
}

bool UiStateService::editorAdvancedView() const {
    const auto found = m_raw.find("editorAdvancedView");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setEditorAdvancedView(bool advanced) {
    if (editorAdvancedView() == advanced) {
        return;
    }
    m_raw["editorAdvancedView"] = advanced;
    save();
}

bool UiStateService::editorColorfulNotes() const {
    const auto found = m_raw.find("editorColorfulNotes");
    return found == m_raw.end() || !found->is_boolean() || found->get<bool>();
}

void UiStateService::setEditorColorfulNotes(bool colorful) {
    if (editorColorfulNotes() == colorful) {
        return;
    }
    m_raw["editorColorfulNotes"] = colorful;
    save();
}

bool UiStateService::editorSoundMuted() const {
    const auto found = m_raw.find("editorSoundMuted");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setEditorSoundMuted(bool muted) {
    if (editorSoundMuted() == muted) {
        return;
    }
    m_raw["editorSoundMuted"] = muted;
    save();
}

std::string UiStateService::language() const {
    const auto found = m_raw.find("language");
    return found != m_raw.end() && found->is_string() ? found->get<std::string>() : std::string();
}

void UiStateService::setLanguage(const std::string &code) {
    if (language() == code) {
        return;
    }
    if (code.empty()) {
        m_raw.erase("language");
    } else {
        m_raw["language"] = code;
    }
    save();
}

std::string UiStateService::readLanguage(const std::filesystem::path &dataDirectory) {
    UiStateService state(dataDirectory);
    state.load();
    return state.language();
}

bool UiStateService::followSystemTheme() const {
    const auto found = m_raw.find("followSystemTheme");
    return found == m_raw.end() || !found->is_boolean() || found->get<bool>();
}

void UiStateService::setFollowSystemTheme(bool follow) {
    if (followSystemTheme() == follow && m_raw.contains("followSystemTheme")) {
        return;
    }
    m_raw["followSystemTheme"] = follow;
    save();
}

bool UiStateService::autoThemeByTime() const {
    const auto found = m_raw.find("autoThemeByTime");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setAutoThemeByTime(bool enabled) {
    if (autoThemeByTime() == enabled && m_raw.contains("autoThemeByTime")) {
        return;
    }
    m_raw["autoThemeByTime"] = enabled;
    save();
}

bool UiStateService::seasonalEffectsEnabled() const {
    const auto found = m_raw.find("seasonalEffects");
    return found == m_raw.end() || !found->is_boolean() || found->get<bool>();
}

void UiStateService::setSeasonalEffectsEnabled(bool enabled) {
    if (seasonalEffectsEnabled() == enabled && m_raw.contains("seasonalEffects")) {
        return;
    }
    m_raw["seasonalEffects"] = enabled;
    save();
}

bool UiStateService::seasonalThemesEnabled() const {
    const auto found = m_raw.find("seasonalThemesEnabled");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setSeasonalThemesEnabled(bool enabled) {
    if (seasonalThemesEnabled() == enabled && m_raw.contains("seasonalThemesEnabled")) {
        return;
    }
    m_raw["seasonalThemesEnabled"] = enabled;
    save();
}

bool UiStateService::seasonalThemesPromptShown() const {
    const auto found = m_raw.find("seasonalThemesPromptShown");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setSeasonalThemesPromptShown() {
    if (seasonalThemesPromptShown()) {
        return;
    }
    m_raw["seasonalThemesPromptShown"] = true;
    save();
}

bool UiStateService::legacyImportOffered() const {
    const auto found = m_raw.find("legacyImportOffered");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setLegacyImportOffered() {
    m_raw["legacyImportOffered"] = true;
    save();
}

OrderedJson UiStateService::legacyMigration() const {
    const auto found = m_raw.find("legacyMigration");
    return found != m_raw.end() && found->is_object() ? *found : OrderedJson::object();
}

std::string UiStateService::legacyMigrationStatus() const {
    return legacyMigration().value("status", std::string("not_detected"));
}

bool UiStateService::setLegacyMigration(const std::string &status,
                                        const std::string &sourceFingerprint, OrderedJson result) {
    const bool hadPrevious = m_raw.contains("legacyMigration");
    const OrderedJson previous = hadPrevious ? m_raw["legacyMigration"] : OrderedJson();
    OrderedJson migration = OrderedJson::object();
    migration["version"] = 1;
    migration["status"] = status;
    migration["sourceFingerprint"] = sourceFingerprint;
    migration["result"] = std::move(result);
    m_raw["legacyMigration"] = std::move(migration);
    if (!save()) {
        if (hadPrevious) {
            m_raw["legacyMigration"] = previous;
        } else {
            m_raw.erase("legacyMigration");
        }
        return false;
    }
    return true;
}

bool UiStateService::legacyRemoved() const {
    const auto found = m_raw.find("legacyRemoved");
    return found != m_raw.end() && found->is_boolean() && found->get<bool>();
}

void UiStateService::setLegacyRemoved() {
    m_raw["legacyRemoved"] = true;
    save();
}

bool UiStateService::isSeasonalBannerDismissed(const std::string &key) const {
    const auto list = stringList(m_raw, "dismissedSeasonal");
    return std::find(list.begin(), list.end(), key) != list.end();
}

void UiStateService::dismissSeasonalBanner(const std::string &key) {
    if (key.empty() || isSeasonalBannerDismissed(key)) {
        return;
    }
    auto list = stringList(m_raw, "dismissedSeasonal");
    list.push_back(key);
    m_raw["dismissedSeasonal"] = toJsonArray(list);
    save();
}

}  // namespace sky
