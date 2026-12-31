#pragma once

#include <QPointer>
#include <QWidget>

#include "model/toast.hpp"
#include "ui/settings_window/theme_card.hpp"

class QLabel;

namespace sky {

class ConfirmPopup;
class SelectBox;
class ThemeBuilder;
class ThemeController;
class ThemeGrid;
class ToggleSwitch;

class ThemesTab final : public QWidget {
    Q_OBJECT

public:
    explicit ThemesTab(ThemeController &themes, QWidget *parent = nullptr);

    bool isEditing() const;
    void leave();

signals:
    void toastRequested(const sky::Toast &toast);
    void editingChanged(bool editing);

private:
    void rebuild();
    void refreshActive();
    void openBuilder(const ThemeDefinition &draft, bool isNew);
    void closeBuilder();
    void onCardAction(const QString &id, ThemeCard::Action action);
    void createTheme();
    void importTheme();
    void exportTheme(const QString &id);
    void deleteTheme(const QString &id);
    void notify(ToastType type, const std::string &message);
    void refreshModeChoice();
    void refreshEffectsToggle();
    void refreshSeasonalVisibility();
    ConfirmPopup *confirm();

    ThemeController &m_themes;
    QWidget *m_gallery;
    QLabel *m_seasonalTitle = nullptr;
    ThemeGrid *m_seasonal = nullptr;
    ThemeGrid *m_builtIn;
    ThemeGrid *m_custom;
    QLabel *m_emptyHint;
    SelectBox *m_modeChoice;
    ToggleSwitch *m_seasonalToggle = nullptr;
    ToggleSwitch *m_effectsToggle = nullptr;
    ThemeBuilder *m_builder;
    QPointer<ConfirmPopup> m_confirm;
};

}  // namespace sky
