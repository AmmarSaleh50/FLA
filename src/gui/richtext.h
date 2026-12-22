// Formatted text with line breaks. QLabel lays its text out again for every question of the layout, which makes pages
// with much text slow to open.
#pragma once
#include <QHash>
#include <QTextDocument>
#include <QWidget>

class QLabel;

namespace flaci::gui {

class RichText : public QWidget {
    Q_OBJECT
public:
    /// card: white with a border
    explicit RichText(bool card = false, QWidget *parent = nullptr);

    void setText(const QString &html);
    QString text() const { return m_text; }

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void changeEvent(QEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void textChanged();

    QString m_text;
    bool m_card;
    mutable QTextDocument m_document;
    mutable QHash<int, int> m_heights; ///< by width
    QLabel *m_label = nullptr;         ///< shown instead of the text when the mouse is used, for selecting text
};

} // namespace flaci::gui
