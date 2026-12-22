// Shows a word as separate, clickable symbols.
#pragma once
#include <QStringList>
#include <QWidget>

namespace flaci::automata {

class WordView : public QWidget {
    Q_OBJECT
public:
    explicit WordView(QWidget *parent = nullptr);
    void setWord(const QStringList &word);
    const QStringList &word() const { return m_word; }

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;

signals:
    void clicked(int index); ///< -1 if no symbol was hit

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QList<QRect> layoutSymbols(int width) const;
    int indexAt(const QPoint &position) const;
    QStringList m_word;
    int m_hovered = -1;
};

} // namespace flaci::automata
