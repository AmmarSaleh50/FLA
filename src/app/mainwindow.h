#pragma once
#include "gui/module.h"

#include <QMainWindow>
#include <QMap>
#include <functional>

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
    void openWeblink(const QString &address);
    void resetPassword(const QString &link);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void openModule(ModuleId id); ///< also those that are only a link
    QWidget *createHeader();
    void retranslate();
    void showAbout();
    void showBook();
    void fillLanguageMenu();
    void accountClicked();
    void synchronize(bool otherUser);
    void updateAccount();
    void updateThemeButton();
    void themeChanged();
    /// Replaces the stored items while no editor is open.
    void exchangeItems(const std::function<QHash<QString, QString>()> &action);

    QStackedWidget *m_stack;
    Tape *m_tape;
    QToolButton *m_languageButton;
    QToolButton *m_aboutButton;
    QToolButton *m_bookButton;
    QToolButton *m_accountButton;
    QToolButton *m_themeButton;   ///< light or dark
    QToolButton *m_paletteButton; ///< choice of the theme
    ThemePicker *m_themePicker;
    QMap<ModuleId, Module *> m_modules;
    ModuleId m_current = ModuleId::Home;
    bool m_loginOpen = false;
};

} // namespace flaci::gui
