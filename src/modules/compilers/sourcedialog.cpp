#include "sourcedialog.h"
#include "core/i18n.h"
#include "gui/dialogs.h"
#include "gui/theme.h"
#include "htmlview.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace flaci::gui {

using tdiag::Compiler;
using tdiag::Element;
using tdiag::ElementType;
using tdiag::SourceChoice;

namespace {

QLabel *createTitle(const QString &text)
{
    auto *label = new QLabel(text);
    label->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: bold;"));
    return label;
}

void addButtons(QDialog &dialog, QVBoxLayout *layout, QWidget *left = nullptr)
{
    auto *row = new QHBoxLayout;
    if (left)
        row->addWidget(left);
    row->addStretch();
    QPushButton *cancel = textButton(T("CANCEL"));
    cancel->setAutoDefault(false);
    QPushButton *ok = textButton(T("OK"));
    ok->setObjectName(QStringLiteral("ok"));
    ok->setDefault(true);
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    row->addWidget(cancel);
    row->addWidget(ok);
    layout->addLayout(row);
}

/// Binary output uses one character per byte, everything else is saved as UTF-8.
QByteArray fileContent(const QString &text)
{
    const bool binary = std::any_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() < 9; })
        && std::all_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() < 256; });
    return binary ? text.toLatin1() : text.toUtf8();
}

QString codeTitle(const Element &element)
{
    switch (element.type) {
    case ElementType::Compiler: return T("TDIAG.COMPILERCODE");
    case ElementType::Interpreter: return T("TDIAG.INTERPRETERCODE");
    case ElementType::Program: return T("TDIAG.PROGRAMCODE");
    default: break;
    }
    if (element.dockedRight)
        return T("TDIAG.INPUTCODE");
    return element.dockedLeft ? T("TDIAG.OUTPUTCODE") : T("TDIAG.IOBLOCK");
}

} // namespace

std::optional<SourceChoice> askSource(QWidget *parent, const tdiag::Diagram &diagram, const Element &element)
{
    const bool compiler = element.type == ElementType::Compiler;
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("sourceDialog"));
    const QString title = compiler ? T("TDIAG.SELECTCOMPILER") : T("TDIAG.SELECTINTERPRETER");
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(480);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(14);
    layout->addWidget(createTitle(title));

    auto *list = new QWidget;
    auto *rows = new QVBoxLayout(list);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(12);
    QButtonGroup group;
    QList<SourceChoice> choices;
    const auto addChoice = [&](const SourceChoice &choice, const QString &text, const char *style) {
        auto *button = new QRadioButton(text);
        button->setStyleSheet(QString::fromLatin1(style));
        button->setChecked(choice.kind == SourceChoice::Existing && choice.compilerId == element.source);
        group.addButton(button, int(choices.size()));
        choices.append(choice);
        rows->addWidget(button);
        return button;
    };
    addChoice({SourceChoice::New, {}, {}, {}},
              compiler ? T("TDIAG.SELECTNEWCOMPILER") : T("TDIAG.SELECTNEWINTERPRETER"), "font-weight: bold;")
        ->setObjectName(QStringLiteral("newSource"));
    const QList<Item> grammars = ItemStore::grammars().items();
    auto *grammarBox = new QComboBox;
    grammarBox->setObjectName(QStringLiteral("grammar"));
    if (!grammars.isEmpty()) {
        for (const Item &grammar : grammars)
            grammarBox->addItem(grammar.name);
        QRadioButton *button = addChoice(
            {SourceChoice::NewFromGrammar, {}, {}, {}},
            compiler ? T("TDIAG.SELECTNEWCOMPILERFROMG") : T("TDIAG.SELECTNEWINTERPRETERFROMG"),
            "font-weight: bold;");
        button->setObjectName(QStringLiteral("newSourceFromGrammar"));
        QObject::connect(button, &QRadioButton::toggled, grammarBox, &QWidget::setVisible);
    }
    rows->addWidget(grammarBox);
    grammarBox->hide();
    for (const Compiler &candidate : diagram.selectableCompilers(element.type))
        addChoice({SourceChoice::Existing, candidate.id, {}, {}}, candidate.name,
                  candidate.preset ? "font-style: italic;" : "")
            ->setObjectName(QStringLiteral("source_") + candidate.id);
    auto *address = new QLineEdit;
    address->setObjectName(QStringLiteral("compilerAddress"));
    address->setPlaceholderText(QStringLiteral("https://flaci.com/..."));
    QRadioButton *importButton = addChoice({SourceChoice::Import, {}, {}, {}}, T("TDIAG.IMPORTCOMPILER"), "");
    importButton->setObjectName(QStringLiteral("importSource"));
    rows->addWidget(address);
    QObject::connect(address, &QLineEdit::textEdited, importButton, [importButton] { importButton->setChecked(true); });
    rows->addStretch();
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(list);
    list->setStyleSheet(QStringLiteral("background: white;"));
    scroll->setMinimumHeight(std::min(420, list->sizeHint().height() + 50));
    layout->addWidget(scroll, 1);
    addButtons(dialog, layout);

    if (dialog.exec() != QDialog::Accepted)
        return {};
    SourceChoice choice = choices.value(group.checkedId());
    if (choice.kind == SourceChoice::NewFromGrammar)
        choice.grammar = grammars.value(grammarBox->currentIndex());
    choice.address = address->text();
    return choice;
}

std::optional<QString> askCode(QWidget *parent, const Element &element)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("codeDialog"));
    const QString title = codeTitle(element);
    dialog.setWindowTitle(title);
    if (parent)
        dialog.resize(std::max(400, parent->width() * 6 / 10), 440);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    auto *head = new QHBoxLayout;
    head->addWidget(createTitle(title));
    head->addStretch();
    auto *asHtml = new QCheckBox(T("TDIAG.SHOWASHTML"));
    head->addWidget(asHtml);
    layout->addLayout(head);

    auto *views = new QStackedWidget;
    views->setMinimumHeight(300);
    auto *text = new QPlainTextEdit;
    text->setObjectName(QStringLiteral("code"));
    text->setStyleSheet(QStringLiteral("font-family: Consolas, monospace;"));
    text->setPlainText(element.code);
    auto *html = new HtmlView;
    views->addWidget(text);
    views->addWidget(html);
    // the text field normalises some characters, unchanged (binary) code has to stay as it is
    const auto currentCode = [&] { return text->document()->isModified() ? text->toPlainText() : element.code; };
    text->document()->setModified(false);
    QObject::connect(asHtml, &QCheckBox::toggled, &dialog, [&](bool checked) {
        if (checked)
            html->setContent(currentCode());
        views->setCurrentIndex(checked ? 1 : 0);
    });

    QNetworkAccessManager network;
    if (const QUrl url(element.fromURL.trimmed()); url.scheme().startsWith(QLatin1String("http"))) {
        QPushButton *reload = textButton(T("TDIAG.RELOADFROMURL"));
        reload->setIcon(icon(fa::Refresh, color::Primary));
        reload->setAutoDefault(false);
        layout->addWidget(reload, 0, Qt::AlignLeft);
        QObject::connect(reload, &QPushButton::clicked, &dialog, [&, reload, url] {
            reload->setEnabled(false);
            QNetworkRequest request(url);
            request.setTransferTimeout(15000);
            QNetworkReply *reply = network.get(request);
            QObject::connect(reply, &QNetworkReply::finished, &dialog, [&, reload, reply] {
                reply->deleteLater();
                reload->setEnabled(true);
                if (reply->error() != QNetworkReply::NoError) {
                    showError(&dialog, reply->errorString());
                    return;
                }
                text->setPlainText(QString::fromUtf8(reply->readAll()));
                text->document()->setModified(true);
                if (asHtml->isChecked())
                    html->setContent(currentCode());
            });
        });
    }
    layout->addWidget(views, 1);

    QPushButton *download = nullptr;
    if (element.type == ElementType::Io || element.type == ElementType::Program) {
        download = textButton(T("TDIAG.DOWNLOADASFILE"));
        download->setIcon(icon(fa::Download, color::Primary));
        download->setAutoDefault(false);
        QObject::connect(download, &QPushButton::clicked, &dialog, [&] {
            const QString extension = element.written.isEmpty() ? QStringLiteral("txt") : element.written;
            saveFile(&dialog, fileNameFor(element.name + QLatin1Char('.') + extension), QString(),
                     fileContent(currentCode()));
        });
    }
    addButtons(dialog, layout, download);
    text->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return {};
    const QString code = currentCode();
    return code.isNull() ? QStringLiteral("") : code;
}

} // namespace flaci::gui
