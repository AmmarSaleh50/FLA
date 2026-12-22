#include "propertypanel.h"
#include "core/i18n.h"
#include "core/sync.h"
#include "gui/dialogs.h"
#include "gui/theme.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

namespace flaci::gui {

using tdiag::Element;
using tdiag::ElementType;

namespace {

constexpr int EditDelay = 500;

QLabel *createCaption()
{
    auto *label = new QLabel;
    label->setStyleSheet(QStringLiteral("font-size: 12px; color: rgba(0,0,0,0.54);"));
    return label;
}

QWidget *createBox(QLabel *caption, QWidget *input)
{
    auto *box = new QWidget;
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 8);
    layout->setSpacing(0);
    layout->addWidget(caption);
    layout->addWidget(input);
    return box;
}

QString notNull(const QString &text) { return text.isNull() ? QStringLiteral("") : text; }

} // namespace

PropertyPanel::PropertyPanel(QWidget *parent) : QWidget(parent)
{
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(16, 12, 16, 12);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);

    grid->addWidget(addInput("NAME", "elementName", &Element::name).box, 0, 0, 1, 2);
    grid->addWidget(addInput("TDIAG.INPUTLANGUAGE", "elementInput", &Element::input).box, 1, 0);
    grid->addWidget(addInput("TDIAG.OUTPUTLANGUAGE", "elementOutput", &Element::output).box, 1, 1);
    grid->addWidget(addInput("TDIAG.WRITTENIN", "elementWritten", &Element::written).box, 2, 0);

    m_generator = new QComboBox;
    m_generator->setObjectName(QStringLiteral("elementGenerator"));
    m_generator->addItem(QStringLiteral("LALR(1)"), QStringLiteral("LALR"));
    m_generator->addItem(QStringLiteral("LL(1)"), QStringLiteral("LL1"));
    m_generatorCaption = createCaption();
    m_generatorBox = createBox(m_generatorCaption, m_generator);
    grid->addWidget(m_generatorBox, 2, 1);
    m_state = createCaption();
    grid->addWidget(m_state, 2, 1, Qt::AlignVCenter);

    grid->addWidget(addInput("TDIAG.FROMURL", "elementUrl", &Element::fromURL).box, 3, 0, 1, 2);

    auto *addressRow = new QWidget;
    auto *addressLayout = new QHBoxLayout(addressRow);
    addressLayout->setContentsMargins(0, 0, 0, 0);
    m_address = new QLineEdit;
    m_address->setObjectName(QStringLiteral("compilerUrl"));
    m_address->setReadOnly(true);
    addressLayout->addWidget(m_address);
    m_copyAddress = iconButton(fa::Copy, QString());
    m_copyAddress->setObjectName(QStringLiteral("copyCompilerUrl"));
    connect(m_copyAddress, &QToolButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_address->text());
        showMessage(this, T("HINT"), T("TDIAG.COPYCOMPILERURLSUCCESS"));
    });
    addressLayout->addWidget(m_copyAddress);
    m_addressCaption = createCaption();
    m_addressBox = createBox(m_addressCaption, addressRow);
    grid->addWidget(m_addressBox, 5, 0, 1, 2);

    m_comment = new QPlainTextEdit;
    m_comment->setObjectName(QStringLiteral("elementComment"));
    m_comment->setFixedHeight(120);
    m_commentCaption = createCaption();
    m_commentBox = createBox(m_commentCaption, m_comment);
    grid->addWidget(m_commentBox, 4, 0, 1, 2);
    grid->setRowStretch(6, 1);

    m_timer.setSingleShot(true);
    m_timer.setInterval(EditDelay);
    connect(&m_timer, &QTimer::timeout, this, &PropertyPanel::flush);
    connect(m_comment, &QPlainTextEdit::textChanged, this, [this] { change(m_commentPending); });
    connect(m_generator, &QComboBox::activated, this, [this] {
        flush();
        if (m_element && edited)
            edited(m_element, &Element::generator, m_generator->currentData().toString());
    });
    retranslate();
    setElement(nullptr);
}

PropertyPanel::Input &PropertyPanel::addInput(const char *label, const char *name, Field field)
{
    auto input = std::make_unique<Input>();
    input->label = label;
    input->field = field;
    input->caption = createCaption();
    input->edit = new QLineEdit;
    input->edit->setObjectName(QString::fromLatin1(name));
    input->box = createBox(input->caption, input->edit);
    Input *result = input.get();
    connect(result->edit, &QLineEdit::textEdited, this, [this, result] { change(result->pending); });
    m_inputs.append(result);
    m_storage.push_back(std::move(input));
    return *result;
}

void PropertyPanel::change(bool &pending)
{
    if (m_updating)
        return;
    pending = true;
    m_timer.start();
}

void PropertyPanel::flush()
{
    m_timer.stop();
    if (!m_element || !edited)
        return;
    const int element = m_element;
    // reset all flags first, `edited` leads to setElement()
    QList<std::pair<Field, QString>> changes;
    for (Input *input : std::as_const(m_inputs))
        if (std::exchange(input->pending, false))
            changes.append({input->field, notNull(input->edit->text())});
    if (std::exchange(m_commentPending, false))
        changes.append({&Element::name, notNull(m_comment->toPlainText())});
    for (const auto &[field, value] : changes)
        edited(element, field, value);
}

void PropertyPanel::setElement(const Element *element)
{
    const int id = element ? element->id : 0;
    if (id != m_element) {
        flush();
        m_element = id;
    }
    setVisible(element);
    if (!element)
        return;
    m_updating = true;
    const bool translator = element->isTranslator();
    const bool program = element->type == ElementType::Program;
    const bool comment = element->type == ElementType::Comment;
    const auto isVisible = [&](Field field) {
        if (field == &Element::name)
            return !comment;
        if (field == &Element::input)
            return translator;
        if (field == &Element::output)
            return element->type == ElementType::Compiler;
        if (field == &Element::written)
            return translator || program;
        return program; // address
    };
    // elements receiving their content from a compiler adopt its properties
    const bool editable = !translator || !(element->isPreset() || element->dockedBottomLeft);
    for (Input *input : std::as_const(m_inputs)) {
        input->box->setVisible(isVisible(input->field));
        input->edit->setEnabled(editable);
        const QString value = element->*input->field;
        if (!input->pending && input->edit->text() != value)
            input->edit->setText(value);
    }
    const bool definition = translator && element->written == QLatin1String("TDL");
    m_generatorBox->setVisible(definition);
    m_generator->setEnabled(editable);
    m_generator->setCurrentIndex(element->generator == QLatin1String("LL1") ? 1 : 0);
    const bool hasAddress = definition && !element->isPreset() && !isLocalId(element->source) && !m_diagramGuid.isEmpty();
    m_addressBox->setVisible(hasAddress);
    if (hasAddress)
        m_address->setText(tdiag::compilerAddress(element->source, m_diagramGuid));
    m_state->setVisible(program || (translator && element->isExecutable()));
    m_state->setText(element->isExecutable() ? T("TDIAG.RUNABLEON") : T("TDIAG.NOTRUNABLE"));
    m_commentBox->setVisible(comment);
    if (comment && !m_commentPending && m_comment->toPlainText() != element->name)
        m_comment->setPlainText(element->name);
    m_updating = false;
}

void PropertyPanel::retranslate()
{
    for (Input *input : std::as_const(m_inputs))
        input->caption->setText(T(input->label));
    m_generatorCaption->setText(T("TDIAG.GENERATOR"));
    m_addressCaption->setText(T("TDIAG.COMPILERURL"));
    m_copyAddress->setToolTip(T("COPYTOCLIPBOARD"));
    m_commentCaption->setText(T("TDIAG.COMMENT"));
}

} // namespace flaci::gui
