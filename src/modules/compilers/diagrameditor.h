// Editor of one T-diagram.
#pragma once
#include "diagram.h"
#include "gui/documentmodule.h"
#include "runengine.h"

class QFrame;
class QPushButton;

namespace flaci::gui {

class CompilerEditor;
class ComponentPalette;
class DiagramCanvas;
class LogPanel;
class PropertyPanel;

class DiagramEditor : public DocumentEditor {
    Q_OBJECT
public:
    DiagramEditor(const Item &item, const ItemStore &store, QWidget *parent = nullptr); ///< throws Error

    ~DiagramEditor() override;

    void save() override;
    void activated() override;
    void retranslate() override;

    tdiag::Diagram &diagram() { return m_diagram; }
    tdiag::DiagramRunner &runner() { return m_runner; }
    void refresh(); ///< shows the current state of diagram() and schedules saving

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QWidget *createToolBar();
    QWidget *createSideBar();
    QPushButton *addToolButton(QLayout *layout, char16_t glyph, const char *text, const char *name,
                               void (DiagramEditor::*action)());
    void updateControls();
    void updateLogWidth();

    void editSelected();
    void selectSource();
    void editCode(int id);
    void copySelected();
    void removeSelected();
    void undo();
    void redo();
    void run();
    void openCompiler(int id);
    void closeCompiler();
    void storeCompiler();
    void dragComponent(tdiag::ElementType type, const QPoint &topLeft, const QSize &size);
    void dropComponent();
    int selectedElement() const; ///< 0 unless exactly one element is selected

    tdiag::CompilerLibrary m_library;
    tdiag::Diagram m_diagram;
    tdiag::DiagramRunner m_runner;
    QString m_savedState;
    bool m_hasSound = false;
    QTimer m_saveTimer;

    QStackedWidget *m_pages;
    QWidget *m_diagramPage;
    QScrollArea *m_scroll;
    DiagramCanvas *m_canvas;
    ComponentPalette *m_palette;
    PropertyPanel *m_properties;
    LogPanel *m_log;
    QFrame *m_dragFrame;
    CompilerEditor *m_compilerEditor = nullptr;
    QString m_openCompiler;

    QLabel *m_componentsTitle;
    QLabel *m_elementTitle;
    QLabel *m_selectedTitle;
    QList<std::pair<QPushButton *, const char *>> m_buttons; ///< with the keys of their texts
    QPushButton *m_editButton;
    QPushButton *m_selectButton;
    QPushButton *m_copyButton;
    QPushButton *m_deleteButton;
    QPushButton *m_undoButton;
    QPushButton *m_redoButton;
    QPushButton *m_runButton;
};

} // namespace flaci::gui
