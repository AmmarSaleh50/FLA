// Flowing text mixed with clickable characters, e.g. "A = { [a] , [b] }".
#pragma once
#include <QIcon>
#include <QList>
#include <QWidget>
#include <functional>

namespace flaci::gui {

struct Token {
    enum Style { Text, Italic, Bold, Superscript, Subscript, Chip };
    QString text; ///< for chips "icon:<code point>" shows a symbol
    Style style = Text;
};

class TokenFlow : public QWidget {
    Q_OBJECT
public:
    explicit TokenFlow(QWidget *parent = nullptr);

    void clear();
    /// Adds tokens that stay on one line. `clicked` receives the index of the token within the group.
    void add(const QList<Token> &group, const std::function<void(int)> &clicked = {});
    void newLine();

    QSize sizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return layout(width, nullptr); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    struct Group {
        QList<Token> tokens;
        std::function<void(int)> clicked;
        bool lineBreak = false;
    };
    struct Placed {
        QRect rect;
        int group;
        int token;
    };
    int layout(int width, QList<Placed> *placed) const;
    int hit(const QPoint &position, int &token) const;
    void changed();

    QList<Group> m_groups;
    int m_hovered = -1;
};

/// Opens a menu below the cursor to choose one of the characters.
void chooseCharacter(QWidget *parent, const QStringList &characters, const std::function<void(const QString &)> &chosen);
QIcon characterIcon(const QString &character); ///< null for ordinary text

} // namespace flaci::gui
