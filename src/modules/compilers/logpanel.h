// Output of a T-diagram as text or HTML.
#pragma once
#include <QWidget>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QStackedWidget;
class QToolButton;

namespace flaci::gui {

class HtmlView;

class LogPanel : public QWidget {
    Q_OBJECT
public:
    explicit LogPanel(QWidget *parent = nullptr);

    void setLog(const QString &log);
    /// Share of the editor's width in percent: 33, 48 or 63, common to all diagrams.
    static int widthPercentage();
    void updateButtons();
    void retranslate();

signals:
    void closeRequested();
    void resizeRequested();

private:
    void changeSize(int change);
    void updateView();

    static inline int s_size = 0;
    QString m_log;
    QToolButton *m_enlarge;
    QToolButton *m_shrink;
    QLabel *m_title;
    QCheckBox *m_asHtml;
    QStackedWidget *m_views;
    QPlainTextEdit *m_text;
    HtmlView *m_html;
};

} // namespace flaci::gui
