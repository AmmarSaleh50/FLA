// Panel to choose a theme and its light or dark variant, shown in a menu.
#pragma once
#include <QWidget>

class QAbstractButton;
class QButtonGroup;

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
};

} // namespace flaci::gui
