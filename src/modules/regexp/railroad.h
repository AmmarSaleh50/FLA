// Railroad diagram of a regular expression.
#pragma once
#include "regexsyntax.h"

#include <QWidget>
#include <memory>

namespace flaci::gui {

class RailroadBox;

class RailroadDiagram : public QWidget {
    Q_OBJECT
public:
    explicit RailroadDiagram(QWidget *parent = nullptr);
    ~RailroadDiagram() override;

    void setExpression(const RegexNode &expression);
    void clear();
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    std::unique_ptr<RailroadBox> m_root;
};

} // namespace flaci::gui
