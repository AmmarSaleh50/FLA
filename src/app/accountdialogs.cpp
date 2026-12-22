#include "accountdialogs.h"
#include "core/account.h"
#include "core/i18n.h"
#include "core/js.h"
#include "gui/dialogs.h"
#include "gui/theme.h"

#include <QApplication>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <ranges>

namespace flaci::gui {

namespace {

struct Field {
    const char *label;
    QString value;
    bool password = false;
};

/// Dialog with text fields. It stays open until `action` succeeds, the text of an Error is shown.
class Form : public QDialog {
public:
    Form(QWidget *parent, const char *name, const QString &title, const QList<Field> &fields, const QString &accept,
         const std::function<void(const QStringList &)> &action)
        : QDialog(parent)
    {
        setObjectName(QString::fromLatin1(name));
        setWindowTitle(title);
        setMinimumWidth(340);
        auto *column = new QVBoxLayout(this);
        column->setContentsMargins(24, 20, 24, 16);
        column->setSpacing(8);
        auto *caption = new QLabel(title);
        setThemedStyle(caption, QStringLiteral("font-family: @DisplayFont; font-size: 21px;"));
        column->addWidget(caption);
        QList<QLineEdit *> edits;
        for (const Field &field : fields) {
            auto *label = new QLabel(T(field.label));
            setThemedStyle(label, QStringLiteral("font-size: 12px; color: @Caption;"));
            column->addWidget(label);
            auto *edit = new QLineEdit(field.value);
            edit->setObjectName(QString::fromLatin1(field.label));
            if (field.password)
                edit->setEchoMode(QLineEdit::Password);
            label->setBuddy(edit);
            column->addWidget(edit);
            edits.append(edit);
        }
        links = new QVBoxLayout;
        column->addLayout(links);
        auto *error = new QLabel;
        error->setObjectName(QStringLiteral("error"));
        error->setTextFormat(Qt::PlainText);
        error->setWordWrap(true);
        error->setAlignment(Qt::AlignCenter);
        setThemedStyle(error, QStringLiteral("color: @Error;"));
        error->hide();
        column->addWidget(error);

        auto *row = new QHBoxLayout;
        row->addStretch();
        QPushButton *cancel = textButton(T("CANCEL"));
        cancel->setAutoDefault(false);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        row->addWidget(cancel);
        QPushButton *ok = textButton(accept, true);
        ok->setObjectName(QStringLiteral("ok"));
        ok->setDefault(true);
        row->addWidget(ok);
        column->addLayout(row);

        const auto validate = [edits, ok] { // everything is required, as in the original
            ok->setEnabled(std::none_of(edits.cbegin(), edits.cend(),
                                        [](const QLineEdit *edit) { return edit->text().trimmed().isEmpty(); }));
        };
        for (QLineEdit *edit : std::as_const(edits))
            connect(edit, &QLineEdit::textChanged, this, validate);
        validate();
        for (QLineEdit *edit : std::as_const(edits)) {
            if (edit->text().isEmpty()) {
                edit->setFocus();
                break;
            }
        }
        connect(ok, &QPushButton::clicked, this, [this, edits, fields, action, error, ok] {
            QStringList values;
            for (const auto [edit, field] : std::views::zip(edits, fields))
                values.append(field.password ? edit->text() : edit->text().trimmed());
            QString problem;
            ok->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            try {
                action(values);
            } catch (const Error &exception) {
                problem = exception.text;
            }
            QApplication::restoreOverrideCursor();
            ok->setEnabled(true);
            error->setText(problem);
            error->setVisible(!problem.isEmpty());
            if (problem.isEmpty())
                QDialog::accept();
        });
    }

    QVBoxLayout *links;
};

void checkRepetition(const QString &password, const QString &repetition)
{
    if (password != repetition)
        throw Error(T("ERRORS.PASSWORDSNOMATCH"));
}

bool showRegistration(QWidget *parent)
{
    Form form(parent, "registerDialog", T("REGISTERNEW"),
              {{"NAME", {}},
               {"SURNAME", {}},
               {"EMAIL", Account::lastEmail()},
               {"PASSWORD", {}, true},
               {"PASSWORDREPEAT", {}, true}},
              T("REGISTER"), [](const QStringList &values) {
                  checkRepetition(values[3], values[4]);
                  Account::instance().registerUser(values[2], values[3], values[0], values[1]);
              });
    return form.exec() == QDialog::Accepted;
}

bool showForgotten(QWidget *parent)
{
    Form form(parent, "forgotDialog", T("FORGOTPASSWORD"), {{"EMAIL", Account::lastEmail()}}, T("RESETPASSWORD"),
              [](const QStringList &values) { Account::instance().requestPassword(values[0]); });
    if (form.exec() != QDialog::Accepted)
        return false;
    showMessage(parent, T("HINT"), T("SENDCONFIRM"));
    return showResetPassword(parent);
}

} // namespace

bool isResetLink(const QString &address)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"(^(https?://)?(www\.)?flaci\.com/(#!?/)?resetPassword/?\?\S+$)"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(address.trimmed()).hasMatch();
}

bool showResetPassword(QWidget *parent, const QString &link)
{
    Form form(parent, "resetDialog", T("RESETPASSWORD"),
              {{"RESETLINK", link}, {"NEWPASSWORD", {}, true}, {"PASSWORDREPEAT", {}, true}}, T("SAVEPASSWORD"),
              [](const QStringList &values) {
                  QString query = values[0].section(QLatin1Char('?'), 1);
                  query.replace(QLatin1Char('+'), QLatin1String("%2B")); // may be part of the address
                  const QUrlQuery data(query);
                  const QString email = data.queryItemValue(QStringLiteral("email"), QUrl::FullyDecoded);
                  const QString salt = data.queryItemValue(QStringLiteral("GUID"), QUrl::FullyDecoded);
                  if (!isResetLink(values[0]) || email.isEmpty() || salt.isEmpty())
                      throw Error(T("ERRORS.WEBLINKNOTFOUND"));
                  checkRepetition(values[1], values[2]);
                  Account::instance().resetPassword(email, salt, values[1]);
              });
    return form.exec() == QDialog::Accepted;
}

void showLogin(QWidget *parent)
{
    Form form(parent, "loginDialog", T("LOGIN"), {{"EMAIL", Account::lastEmail()}, {"PASSWORD", {}, true}},
              T("LOGIN"), [](const QStringList &values) { Account::instance().login(values[0], values[1]); });
    const auto addLink = [&form](const char *key, const char *name) {
        QPushButton *button = textButton(T(key));
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoDefault(false);
        form.links->addWidget(button, 0, Qt::AlignHCenter);
        return button;
    };
    QObject::connect(addLink("FORGOTPASSWORD", "forgot"), &QPushButton::clicked, &form,
                     [&form] {
                         if (showForgotten(&form))
                             form.accept();
                     });
    QObject::connect(addLink("REGISTERNEW", "register"), &QPushButton::clicked, &form, [&form] {
        if (showRegistration(&form))
            form.accept();
    });
    form.exec();
}

void showAccount(QWidget *parent, const std::function<void()> &logout)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("accountDialog"));
    dialog.setWindowTitle(T("USERACCOUNT"));
    dialog.setMinimumWidth(320);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(10);
    auto *caption = new QLabel(T("USERACCOUNT"));
    setThemedStyle(caption, QStringLiteral("font-family: @DisplayFont; font-size: 21px;"));
    layout->addWidget(caption);
    const Account::User &user = Account::instance().user();
    auto *who = new QLabel;
    who->setTextFormat(Qt::PlainText);
    const auto describe = [who, &user] {
        who->setText(QStringLiteral("%1 %2\n%3").arg(user.name, user.surname, user.email));
    };
    describe();
    layout->addWidget(who);
    const auto addButton = [&](const char *key, const std::function<void()> &action) {
        QPushButton *button = textButton(T(key));
        button->setObjectName(QString::fromLatin1(key));
        button->setAutoDefault(false);
        QObject::connect(button, &QPushButton::clicked, &dialog, action);
        layout->addWidget(button);
    };
    addButton("CHANGEEMAIL", [&] {
        Form(&dialog, "emailDialog", T("CHANGEEMAIL"), {{"EMAIL", user.email}}, T("SAVE"),
             [](const QStringList &values) { Account::instance().changeEmail(values[0]); })
            .exec();
        describe();
    });
    addButton("CHANGEPROFILE", [&] {
        Form(&dialog, "nameDialog", T("CHANGEPROFILE"), {{"NAME", user.name}, {"SURNAME", user.surname}}, T("SAVE"),
             [](const QStringList &values) { Account::instance().changeName(values[0], values[1]); })
            .exec();
        describe();
    });
    addButton("CHANGEPASSWORD", [&] {
        Form(&dialog, "passwordDialog", T("CHANGEPASSWORD"),
             {{"PASSWORDNOW", {}, true}, {"PASSWORD", {}, true}, {"PASSWORDREPEAT", {}, true}}, T("SAVE"),
             [](const QStringList &values) {
                 checkRepetition(values[1], values[2]);
                 Account::instance().changePassword(values[0], values[1]);
             })
            .exec();
    });
    bool leaving = false;
    addButton("LOGOUT", [&] {
        leaving = true;
        dialog.accept();
    });
    dialog.exec();
    if (leaving)
        logout();
}

} // namespace flaci::gui
