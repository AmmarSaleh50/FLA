#include "dialogs.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "theme.h"

#include <QCheckBox>
#include <QBuffer>
#include <QButtonGroup>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <ranges>

namespace flaci::gui {

namespace {

QVBoxLayout *prepare(QDialog &dialog, const QString &title)
{
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(380);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(12);
    auto *caption = new QLabel(title);
    caption->setTextFormat(Qt::PlainText);
    setThemedStyle(caption, QStringLiteral("font-family: @DisplayFont; font-size: 21px;"));
    layout->addWidget(caption);
    return layout;
}

void addButtons(QDialog &dialog, QVBoxLayout *layout, const QString &accept, const QString &reject)
{
    auto *row = new QHBoxLayout;
    row->addStretch();
    if (!reject.isEmpty()) {
        QPushButton *button = textButton(reject);
        button->setAutoDefault(false);
        QObject::connect(button, &QPushButton::clicked, &dialog, &QDialog::reject);
        row->addWidget(button);
    }
    QPushButton *button = textButton(accept, true);
    button->setDefault(true);
    QObject::connect(button, &QPushButton::clicked, &dialog, &QDialog::accept);
    row->addWidget(button);
    layout->addLayout(row);
}

QString &lastDirectory()
{
    static QString directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return directory;
}

} // namespace

bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &yes, const QString &no)
{
    QDialog dialog(parent);
    QVBoxLayout *layout = prepare(dialog, title);
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    layout->addWidget(label);
    addButtons(dialog, layout, yes.isEmpty() ? T("OK") : yes, no.isEmpty() ? T("CANCEL") : no);
    return dialog.exec() == QDialog::Accepted;
}

bool confirmOnce(QWidget *parent, const QString &title, const QString &text, const QString &key)
{
    const QString remembered = QStringLiteral("yes");
    if (Storage::instance().value(key) == remembered)
        return true;
    QDialog dialog(parent);
    QVBoxLayout *layout = prepare(dialog, title);
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    layout->addWidget(label);
    auto *dontAsk = new QCheckBox(T("DONTASKAGAIN"));
    layout->addWidget(dontAsk);
    addButtons(dialog, layout, T("OK"), T("CANCEL"));
    if (dialog.exec() != QDialog::Accepted)
        return false;
    if (dontAsk->isChecked())
        Storage::instance().setValue(key, remembered);
    return true;
}

void showMessage(QWidget *parent, const QString &title, const QString &text)
{
    QDialog dialog(parent);
    QVBoxLayout *layout = prepare(dialog, title);
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextBrowserInteraction);
    label->setOpenExternalLinks(true);
    layout->addWidget(label);
    addButtons(dialog, layout, T("OK"), QString());
    dialog.exec();
}

void showError(QWidget *parent, const QString &text) { showMessage(parent, T("ERROR"), text.toHtmlEscaped()); }

bool askItemFields(QWidget *parent, const QString &title, ItemFields &fields, const QString &choiceTitle,
                   const QList<QPair<QString, QString>> &choices)
{
    QDialog dialog(parent);
    QVBoxLayout *layout = prepare(dialog, title);
    const auto addCaption = [layout](const QString &text) {
        auto *label = new QLabel(text);
        setThemedStyle(label, QStringLiteral("font-size: 12px; color: @Caption;"));
        layout->addWidget(label);
    };
    addCaption(T("NAME"));
    auto *name = new QLineEdit(fields.name);
    layout->addWidget(name);
    addCaption(T("DESCRIPTION"));
    auto *description = new QPlainTextEdit(fields.description);
    description->setFixedHeight(70);
    description->setTabChangesFocus(true);
    layout->addWidget(description);

    auto *group = new QButtonGroup(&dialog);
    if (!choices.isEmpty())
        addCaption(choiceTitle);
    for (const auto [i, choice] : std::views::enumerate(choices)) {
        auto *radio = new QRadioButton;
        auto *label = new QLabel(choice.second);
        label->setBuddy(radio);
        auto *row = new QHBoxLayout;
        row->addWidget(radio);
        row->addWidget(label, 1);
        layout->addLayout(row);
        group->addButton(radio, i);
        radio->setChecked(fields.choice.isEmpty() ? i == 0 : choice.first == fields.choice);
    }
    addButtons(dialog, layout, T("SAVE"), T("CANCEL"));
    // a name is required, as in the original
    auto *save = dialog.findChildren<QPushButton *>().constLast();
    const auto validate = [save, name] { save->setEnabled(!name->text().trimmed().isEmpty()); };
    QObject::connect(name, &QLineEdit::textChanged, &dialog, validate);
    validate();
    name->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return false;
    fields.name = name->text().trimmed();
    fields.description = description->toPlainText();
    if (group->checkedId() >= 0)
        fields.choice = choices[group->checkedId()].first;
    return true;
}

bool saveFile(QWidget *parent, const QString &suggestedName, const QString &filter, const QByteArray &data)
{
    const QString path =
        QFileDialog::getSaveFileName(parent, T("SAVE"), QDir(lastDirectory()).filePath(suggestedName), filter);
    if (path.isEmpty())
        return false;
    lastDirectory() = QFileInfo(path).absolutePath();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        showError(parent, file.errorString());
        return false;
    }
    return true;
}

bool saveImage(QWidget *parent, const QString &suggestedName, const QImage &image)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return saveFile(parent, suggestedName, QStringLiteral("PNG (*.png)"), data);
}

QString fileNameFor(const QString &name)
{
    static const QRegularExpression forbidden(QStringLiteral(R"([\\/:*?"<>|\x00-\x1f])"));
    QString result = name;
    return result.replace(forbidden, QStringLiteral("_"));
}

} // namespace flaci::gui
