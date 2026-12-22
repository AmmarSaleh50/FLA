// Drawing of derivation trees.
#pragma once
#include "derivation.h"

#include <QImage>
#include <QScrollArea>
#include <optional>

namespace flaci::gui {

QImage treeImage(const grammars::TreeNode &tree, qreal scale = 1);

/// Scrollable derivation tree with buttons for the zoom.
class TreeView : public QScrollArea {
    Q_OBJECT
public:
    explicit TreeView(QWidget *parent = nullptr);

    void setTree(const grammars::TreeNode &tree); ///< already laid out
    void clear();
    int zoom() const;
    void setZoom(int percent);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    class Canvas;
    class ZoomBar;
    Canvas *m_canvas;
    ZoomBar *m_zoomBar;
};

} // namespace flaci::gui
