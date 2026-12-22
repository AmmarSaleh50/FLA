// Panel to choose a theme, its light or dark variant and the icon of the program, shown in a menu.
#pragma once
#include <QWidget>

class QAbstractButton;
class QButtonGroup;
class QLabel;

namespace flaci::gui {

class ThemePicker : public QWidget {
    Q_OBJECT
public:
    explicit ThemePicker(QWidget *parent = nullptr);
    void retranslate();

private:
    void showCurrent();

    QButtonGroup *m_themes;
    QButtonGroup *m_modes;
    QLabel *m_iconTitle;
    QButtonGroup *m_icons;
};

} // namespace flaci::gui
