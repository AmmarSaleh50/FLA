// Form for the properties of the selected element.
#pragma once
#include "diagram.h"

#include <QHash>
#include <QList>
#include <QTimer>
#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QToolButton;

namespace flaci::gui {

class PropertyPanel : public QWidget {
    Q_OBJECT
public:
    using Field = QString tdiag::Element::*;

    explicit PropertyPanel(QWidget *parent = nullptr);

    /// Receives changed values after a short delay.
    std::function<void(int element, Field field, const QString &value)> edited;

    void setElement(const tdiag::Element *element); ///< nullptr if not exactly one is selected
    /// GUID of the diagram at the server, needed for the addresses of its compilers.
    void setDiagram(const QString &guid) { m_diagramGuid = guid; }
    void flush();                                   ///< passes on pending changes at once
    void retranslate();

private:
    struct Input {
        const char *label;
        Field field;
        QWidget *box;
        QLabel *caption;
        QLineEdit *edit;
        bool pending = false;
    };
    Input &addInput(const char *label, const char *name, Field field);
    void change(bool &pending);

    int m_element = 0;
    bool m_updating = false;
    QTimer m_timer;
    QList<Input *> m_inputs;
    std::vector<std::unique_ptr<Input>> m_storage;
    QWidget *m_generatorBox;
    QLabel *m_generatorCaption;
    QComboBox *m_generator;
    QLabel *m_state;
    QString m_diagramGuid;
    QWidget *m_addressBox;
    QLabel *m_addressCaption;
    QLineEdit *m_address;
    QToolButton *m_copyAddress;
    QWidget *m_commentBox;
    QLabel *m_commentCaption;
    QPlainTextEdit *m_comment;
    bool m_commentPending = false;
};

} // namespace flaci::gui
