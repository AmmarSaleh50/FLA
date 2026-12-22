#pragma once
#include "gui/module.h"

#include <QMainWindow>
#include <QMap>

class QStackedWidget;
class QToolButton;

namespace flaci::gui {

class Tape;
class ThemePicker;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    Module *showModule(ModuleId id); ///< creates the module on first use

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void openModule(ModuleId id); ///< also those that are only a link
    QWidget *createHeader();
    void retranslate();
    void showAbout();
    void showBook();
    void fillLanguageMenu();
    void updateThemeButton();
    void themeChanged();

    QStackedWidget *m_stack;
    Tape *m_tape;
    QToolButton *m_languageButton;
    QToolButton *m_aboutButton;
    QToolButton *m_bookButton;
    QToolButton *m_themeButton;   ///< light or dark
    QToolButton *m_paletteButton; ///< choice of the theme
    ThemePicker *m_themePicker;
    QMap<ModuleId, Module *> m_modules;
    ModuleId m_current = ModuleId::Home;
};

} // namespace flaci::gui
