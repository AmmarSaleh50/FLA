// Dialogs and file export shared by the modules.
#pragma once
#include <QByteArray>
#include <QImage>
#include <QList>
#include <QPair>
#include <QString>

class QWidget;

namespace flaci::gui {

/// Yes/no question; `text` may contain HTML.
bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &yes = {},
             const QString &no = {});
/// The same with the choice not to be asked again, which is kept in the storage under `key` after "OK".
bool confirmOnce(QWidget *parent, const QString &title, const QString &text, const QString &key);
void showMessage(QWidget *parent, const QString &title, const QString &text);
void showError(QWidget *parent, const QString &text);

struct ItemFields {
    QString name;
    QString description;
    QString choice; ///< key of the selected option
};
/// Asks for name, description and optionally one of `choices` (key, HTML text). False if cancelled.
bool askItemFields(QWidget *parent, const QString &title, ItemFields &fields,
                   const QString &choiceTitle = {}, const QList<QPair<QString, QString>> &choices = {});

/// Asks where to save and writes the file; returns false if cancelled. Errors are shown.
bool saveFile(QWidget *parent, const QString &suggestedName, const QString &filter, const QByteArray &data);
bool saveImage(QWidget *parent, const QString &suggestedName, const QImage &image);
/// Replaces characters that are not allowed in file names.
QString fileNameFor(const QString &name);

} // namespace flaci::gui
