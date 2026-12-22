#include "uitools.h"
#include "core/i18n.h"
#include "core/js.h"
#include "gui/theme.h"

#include <QClipboard>
#include <QDialog>
#include <QEventLoop>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <memory>
#include <optional>

namespace flaci::automata {

void runInBackground(QWidget *parent, const std::function<void()> &work)
{
    constexpr int DialogDelay = 300;
    std::optional<QString> error;
    const std::unique_ptr<QThread> thread(QThread::create([&] {
        try {
            work();
        } catch (const Error &e) {
            error = e.text;
        } catch (const std::exception &e) {
            error = QString::fromUtf8(e.what());
        }
    }));
    QEventLoop loop;
    QObject::connect(thread.get(), &QThread::finished, &loop, &QEventLoop::quit);
    QTimer delay;
    delay.setSingleShot(true);
    QObject::connect(&delay, &QTimer::timeout, &loop, &QEventLoop::quit);
    delay.start(DialogDelay);
    thread->start();
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (!thread->isFinished()) {
        QProgressDialog dialog(parent);
        dialog.setWindowFlag(Qt::WindowCloseButtonHint, false);
        dialog.setWindowModality(Qt::ApplicationModal);
        dialog.setCancelButton(nullptr);
        dialog.setRange(0, 0);
        dialog.setMinimumDuration(0);
        dialog.setLabelText(QStringLiteral("…"));
        dialog.show();
        while (!thread->isFinished()) {
            QEventLoop waiting;
            QObject::connect(thread.get(), &QThread::finished, &waiting, &QEventLoop::quit);
            if (!thread->isFinished())
                waiting.exec();
            dialog.show(); // cannot be dismissed with Escape
        }
    }
    thread->wait();
    if (error)
        throw Error(*error);
}

bool showCopyDialog(QWidget *parent, const QString &title, const QString &html, const QString &text,
                    const QString &actionText)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setMinimumSize(560, 260);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(12);
    auto *caption = new QLabel(title);
    caption->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: bold;"));
    layout->addWidget(caption);
    auto *label = new QLabel(html);
    label->setWordWrap(true);
    label->setOpenExternalLinks(true);
    layout->addWidget(label);
    auto *edit = new QPlainTextEdit(text);
    edit->setReadOnly(true);
    edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(edit, 1);
    auto *row = new QHBoxLayout;
    QPushButton *copy = gui::textButton(T("COPYTOCLIPBOARD"));
    copy->setIcon(gui::icon(gui::fa::Copy, gui::color::Primary));
    copy->setAutoDefault(false);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [text] { QGuiApplication::clipboard()->setText(text); });
    row->addWidget(copy);
    bool used = false;
    if (!actionText.isEmpty()) {
        QPushButton *action = gui::textButton(actionText);
        action->setAutoDefault(false);
        QObject::connect(action, &QPushButton::clicked, &dialog, [&] {
            used = true;
            dialog.accept();
        });
        row->addWidget(action);
    }
    row->addStretch();
    QPushButton *ok = gui::textButton(T("OK"), true);
    ok->setDefault(true);
    QObject::connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    row->addWidget(ok);
    layout->addLayout(row);
    dialog.exec();
    return used;
}

} // namespace flaci::automata
