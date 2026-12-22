// Shows HTML created by programs of the user, e.g. pictures as data URLs.
#pragma once
#include <QTextBrowser>

namespace flaci::gui {

class HtmlView : public QTextBrowser {
    Q_OBJECT
public:
    explicit HtmlView(QWidget *parent = nullptr);
    void setContent(const QString &html);

private:
    void openLink(const QUrl &url);
};

} // namespace flaci::gui
