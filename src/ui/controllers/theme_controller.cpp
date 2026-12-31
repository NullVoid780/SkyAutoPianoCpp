#include "ui/controllers/theme_controller.hpp"

#include <QGuiApplication>
#include <QStyleHints>
#include <QTimer>

#include "core/string_utils.hpp"
#include "core/translator.hpp"
#include "services/settings/config_service.hpp"
#include "services/settings/theme_library_service.hpp"
#include "services/settings/ui_state_service.hpp"
#include "ui/theme_manager.hpp"

namespace sky {

ThemeController::ThemeController(UiStateService &uiState, ConfigService &config,
                                 ThemeLibraryService &library, QObject *parent)
    : QObject(parent),
      m_uiState(uiState),
      m_config(config),
      m_library(library),
      m_timeTimer(new QTimer(this)) {
    connect(&m_library, &ThemeLibraryService::changed, this, &ThemeController::themesChanged);
    if (qGuiApp) {
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
                &ThemeController::syncWithSystem);
    }
    m_timeTimer->setInterval(60000);
    connect(m_timeTimer, &QTimer::timeout, this, &ThemeController::syncWithTime);
}

std::optional<AppTheme> ThemeController::systemKind() {
    if (!qGuiApp) {
        return std::nullopt;
    }
    switch (QGuiApplication::styleHints()->colorScheme()) {
    case Qt::ColorScheme::Dark:
        return AppTheme::Dark;
    case Qt::ColorScheme::Light:
        return AppTheme::Light;
    default:
        return std::nullopt;
    }
}

bool ThemeController::followsSystem() const {
    return m_uiState.followSystemTheme() && !m_uiState.autoThemeByTime();
}

void ThemeController::setFollowSystem(bool follow) {
    if (follow && m_uiState.autoThemeByTime()) {
        m_uiState.setAutoThemeByTime(false);
        m_timeTimer->stop();
        emit autoByTimeChanged(false);
    }
    if (follow == m_uiState.followSystemTheme()) {
        return;
    }
    m_uiState.setFollowSystemTheme(follow);
    emit followSystemChanged(follow);
    if (follow) {
        syncWithSystem();
    }
}

bool ThemeController::autoByTime() const {
    return m_uiState.autoThemeByTime();
}

void ThemeController::setAutoByTime(bool enabled) {
    if (enabled && m_uiState.followSystemTheme()) {
        m_uiState.setFollowSystemTheme(false);
        emit followSystemChanged(false);
    }
    if (enabled == m_uiState.autoThemeByTime()) {
        return;
    }
    m_uiState.setAutoThemeByTime(enabled);
    emit autoByTimeChanged(enabled);
    if (enabled) {
        m_timeTimer->start();
        syncWithTime();
    } else {
        m_timeTimer->stop();
    }
}

AppTheme ThemeController::timeOfDayKind(const QTime &time) {
    const int hour = time.hour();
    return (hour >= 6 && hour < 18) ? AppTheme::Light : AppTheme::Dark;
}

bool ThemeController::seasonalEffectsEnabled() const {
    return m_uiState.seasonalEffectsEnabled();
}

void ThemeController::setSeasonalEffectsEnabled(bool enabled) {
    if (enabled == m_uiState.seasonalEffectsEnabled()) {
        return;
    }
    m_uiState.setSeasonalEffectsEnabled(enabled);
    emit seasonalEffectsChanged(enabled);
}

bool ThemeController::seasonalThemesEnabled() const {
    return m_uiState.seasonalThemesEnabled();
}

void ThemeController::setSeasonalThemesEnabled(bool enabled) {
    if (enabled == m_uiState.seasonalThemesEnabled()) {
        return;
    }
    m_uiState.setSeasonalThemesEnabled(enabled);
    emit seasonalThemesEnabledChanged(enabled);
    if (!enabled) {
        restoreIfSeasonEnded();
    }
}

bool ThemeController::shouldShowSeasonalOptIn() const {
    return !m_uiState.seasonalThemesPromptShown();
}

void ThemeController::completeSeasonalOptIn(bool enable, const QDate &date) {
    m_uiState.setSeasonalThemesPromptShown();
    setSeasonalThemesEnabled(enable);
    if (enable) {
        const auto active = activeSeasonalThemes(date);
        if (!active.empty() && !findSeasonalTheme(activeId())) {
            select(active.front()->id);
        }
        for (const ThemeDefinition *theme : active) {
            if (theme) {
                dismissSeasonalBanner(theme->id, date);
            }
        }
    }
}

void ThemeController::storeKind(AppTheme kind) {
    m_uiState.setTheme(kind);
    m_config.setTheme(kind);
}

void ThemeController::syncWithTime() {
    restoreIfSeasonEnded();
    if (!autoByTime()) {
        return;
    }
    const AppTheme target = timeOfDayKind();
    if (target == kind()) {
        return;
    }
    storeKind(target);
    if (m_previewing) {
        emit activeChanged(activeId());
    } else {
        applyActive();
    }
}

void ThemeController::syncWithSystem() {
    if (!followsSystem()) {
        return;
    }
    const auto system = systemKind();
    if (!system || *system == kind()) {
        return;
    }
    storeKind(*system);
    if (m_previewing) {
        emit activeChanged(activeId());
    } else {
        applyActive();
    }
}

ThemeDefinition ThemeController::fromCustom(const CustomTheme &theme) {
    ThemeDefinition definition;
    definition.id = toQString(theme.id);
    definition.name = toQString(theme.name);
    for (AppTheme kind : {AppTheme::Light, AppTheme::Dark}) {
        for (const auto &[key, value] : kind == AppTheme::Dark ? theme.dark : theme.light) {
            if (const auto color = colorFromText(toQString(value))) {
                definition.colors(kind)[toQString(key)] = *color;
            }
        }
    }
    return definition;
}

CustomTheme ThemeController::toCustom(const ThemeDefinition &definition) {
    CustomTheme theme;
    theme.id = definition.builtIn ? std::string() : fromQString(definition.id);
    theme.name = fromQString(definition.name);
    for (AppTheme kind : {AppTheme::Light, AppTheme::Dark}) {
        ThemeColorList &target = kind == AppTheme::Dark ? theme.dark : theme.light;
        for (const auto &[key, color] : definition.colors(kind)) {
            if (findThemeSlot(key)) {
                target.emplace_back(fromQString(key), fromQString(colorToText(color)));
            }
        }
    }
    return theme;
}

std::vector<ThemeDefinition> ThemeController::customThemes() const {
    std::vector<ThemeDefinition> themes;
    for (const CustomTheme &theme : m_library.themes()) {
        themes.push_back(fromCustom(theme));
    }
    return themes;
}

std::optional<ThemeDefinition> ThemeController::definition(const QString &id) const {
    if (const ThemeDefinition *builtIn = findBuiltInTheme(id)) {
        return *builtIn;
    }
    if (const ThemeDefinition *seasonal = findSeasonalTheme(id)) {
        return *seasonal;
    }
    if (const CustomTheme *custom = m_library.find(fromQString(id))) {
        return fromCustom(*custom);
    }
    return std::nullopt;
}

QString ThemeController::activeId() const {
    const QString id = toQString(m_uiState.themeId());
    return definition(id) ? id : defaultThemeId();
}

AppTheme ThemeController::kind() const {
    return m_uiState.theme();
}

void ThemeController::applyActive() {
    m_previewing = false;
    const QString id = activeId();
    const auto active = definition(id);
    ThemeManager::instance().apply(active ? composeTheme(*active, kind()) : Theme::forKind(kind()));
    emit activeChanged(id);
}

void ThemeController::applyStartup() {
    if (autoByTime()) {
        storeKind(timeOfDayKind());
        m_timeTimer->start();
    } else if (followsSystem()) {
        if (const auto system = systemKind()) {
            storeKind(*system);
        }
    }
    if (!restoreIfSeasonEnded()) {
        applyActive();
    }
}

void ThemeController::select(const QString &id) {
    if (!definition(id)) {
        return;
    }
    const QString current = activeId();
    const bool nextSeasonal = findSeasonalTheme(id) != nullptr;
    const bool currentSeasonal = findSeasonalTheme(current) != nullptr;
    if (nextSeasonal) {
        if (!currentSeasonal) {
            m_uiState.setPreviousThemeId(fromQString(current));
        }
    } else {
        m_uiState.setPreviousThemeId(std::string());
    }
    m_uiState.setThemeId(id == defaultThemeId() ? std::string() : fromQString(id));
    applyActive();
}

void ThemeController::toggle() {
    setKind(m_uiState.theme() == AppTheme::Dark ? AppTheme::Light : AppTheme::Dark);
}

void ThemeController::setKind(AppTheme kind) {
    setAutoByTime(false);
    setFollowSystem(false);
    storeKind(kind);
    applyActive();
}

void ThemeController::preview(const ThemeDefinition &draft, AppTheme kind) {
    m_previewing = true;
    ThemeManager::instance().apply(composeTheme(draft, kind), false);
}

void ThemeController::endPreview() {
    if (m_previewing) {
        applyActive();
    }
}

Result<QString> ThemeController::save(const ThemeDefinition &definition) {
    auto saved = m_library.save(toCustom(definition));
    if (!saved) {
        return saved.error();
    }
    const QString id = toQString(saved.value());
    if (!m_previewing && id == activeId()) {
        applyActive();
    }
    return id;
}

bool ThemeController::remove(const QString &id) {
    const bool wasActive = id == activeId();
    if (!m_library.remove(fromQString(id))) {
        return false;
    }
    if (toQString(m_uiState.themeId()) == id) {
        m_uiState.setThemeId(std::string());
    }
    if (wasActive && !m_previewing) {
        applyActive();
    }
    return true;
}

Result<QString> ThemeController::importFile(const std::filesystem::path &file) {
    auto read = ThemeLibraryService::readThemeFile(file);
    if (!read) {
        return read.error();
    }
    auto saved = m_library.save(std::move(read).value());
    if (!saved) {
        return saved.error();
    }
    return toQString(saved.value());
}

Result<void> ThemeController::exportFile(const QString &id,
                                         const std::filesystem::path &file) const {
    const auto found = definition(id);
    if (!found) {
        return Error{"THEME_EXPORT_FAILED", trUtf8("The theme could not be exported."), {}};
    }
    return ThemeLibraryService::writeThemeFile(file, toCustom(*found));
}

QString ThemeController::suggestName(const QString &wanted, const QString &ignoreId) const {
    return toQString(m_library.uniqueName(fromQString(wanted), fromQString(ignoreId)));
}

std::vector<ThemeDefinition> ThemeController::pendingSeasonalBanners(const QDate &date) const {
    std::vector<ThemeDefinition> pending;
    if (!m_uiState.seasonalThemesPromptShown() || !seasonalThemesEnabled()) {
        return pending;
    }
    const QString current = activeId();
    if (findSeasonalTheme(current) != nullptr) {
        return pending;
    }
    for (const ThemeDefinition *theme : activeSeasonalThemes(date)) {
        if (!theme || theme->id == current) {
            continue;
        }
        const std::string key = fromQString(QStringLiteral("%1:%2").arg(theme->id).arg(date.year()));
        if (!m_uiState.isSeasonalBannerDismissed(key)) {
            pending.push_back(*theme);
        }
    }
    return pending;
}

std::optional<ThemeDefinition> ThemeController::pendingSeasonalBanner(const QDate &date) const {
    const auto pending = pendingSeasonalBanners(date);
    if (pending.empty()) {
        return std::nullopt;
    }
    return pending.front();
}

void ThemeController::dismissSeasonalBanner(const QString &id, const QDate &date) {
    if (id.isEmpty()) {
        return;
    }
    const std::string key = fromQString(QStringLiteral("%1:%2").arg(id).arg(date.year()));
    m_uiState.dismissSeasonalBanner(key);
}

void ThemeController::dismissSeasonalBanners(const std::vector<QString> &ids, const QDate &date) {
    for (const QString &id : ids) {
        dismissSeasonalBanner(id, date);
    }
}

bool ThemeController::restoreIfSeasonEnded(const QDate &date) {
    const bool debugAll = qEnvironmentVariable("SKY_ALL_SEASONAL_THEMES") == QLatin1String("1");
    const QString current = activeId();
    if (!findSeasonalTheme(current)) {
        return false;
    }
    const bool disabledByUser = !seasonalThemesEnabled() && !debugAll;
    const bool seasonOver = !isSeasonalThemeActive(current, date) && !debugAll;
    if (!disabledByUser && !seasonOver) {
        return false;
    }
    const QString prev = toQString(m_uiState.previousThemeId());
    QString target = defaultThemeId();
    if (!prev.isEmpty() && definition(prev)) {
        if (!findSeasonalTheme(prev) || (!disabledByUser && isSeasonalThemeActive(prev, date))) {
            target = prev;
        }
    }
    m_uiState.setPreviousThemeId(std::string());
    m_uiState.setThemeId(target == defaultThemeId() ? std::string() : fromQString(target));
    applyActive();
    return true;
}

}  // namespace sky
