// Module "Abstract automata": cards, dialogs, import and export.
#include "atocc.h"
#include "automatondocument.h"
#include "automatoneditor.h"
#include "core/ea.h"
#include "core/i18n.h"
#include "core/js.h"
#include "gui/dialogs.h"
#include "gui/documentmodule.h"
#include "painter.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QPixmap>

namespace flaci::automata {

namespace {

constexpr AutomatonType AllTypes[] = {AutomatonType::DEA,   AutomatonType::NEA, AutomatonType::MEALY,
                                      AutomatonType::MOORE, AutomatonType::DKA, AutomatonType::NKA,
                                      AutomatonType::TM};

QString shortTypeName(const QString &type) { return T(QStringLiteral("AUTOEDIT.TYPE%1SHORT").arg(type)); }

class AutomataModule : public gui::DocumentModule {
public:
    explicit AutomataModule(QWidget *parent) : DocumentModule(ItemStore::automata(), parent) {}

    bool importFile(const QString &path) override
    {
        m_importedName = QFileInfo(path).completeBaseName(); // XML files do not contain a name
        return DocumentModule::importFile(path);
    }

protected:
    QString listTitle() const override { return T("AUTOEDIT.MYAUTOMATA"); }
    QString createHint() const override { return T("AUTOEDIT.CREATENEWAUTOMATON"); }
    gui::DocumentEditor *createEditor(const Item &item) override { return new AutomatonEditor(item, itemStore()); }

    QPixmap thumbnail(const Item &item, const QSize &size, qreal devicePixelRatio) override
    {
        const AutomatonType type = typeFromName(item.text("Type"));
        const AutomatonDocument document(item.json, type); // cleans up like the editor
        return renderThumbnail(document.automaton(), type, size, devicePixelRatio);
    }

    bool askNewItem(Item &item) override
    {
        QList<QPair<QString, QString>> types;
        for (AutomatonType type : AllTypes) {
            const QString name = typeName(type);
            types.append({name, QStringLiteral("<b>%1</b>: %2").arg(shortTypeName(name),
                                                                   T(QStringLiteral("AUTOEDIT.TYPE") + name))});
        }
        gui::ItemFields fields;
        fields.choice = types.first().first;
        if (!gui::askItemFields(this, T("AUTOEDIT.CREATENEWAUTOMATON"), fields, T("AUTOEDIT.TYPE"), types))
            return false;
        item.name = fields.name;
        item.description = fields.description;
        item.setText("Type", fields.choice);
        item.json = QStringLiteral("{}");
        return true;
    }

    bool askChange(Item &item) override
    {
        gui::ItemFields fields{item.name, item.description, {}};
        if (!gui::askItemFields(this, T("AUTOEDIT.EDITAUTOMATON"), fields))
            return false;
        item.name = fields.name;
        item.description = fields.description;
        return true;
    }

    bool askDelete(const Item &item) override
    {
        return gui::confirm(this, T("AUTOEDIT.DELETEAUTOMATON"),
                            T("AUTOEDIT.DELETEAUTOMATONASK", {{QStringLiteral("NAME"), item.name.toHtmlEscaped()}}),
                            T("DELETE"));
    }

    QString cardBadge(const Item &item) const override { return shortTypeName(item.text("Type")); }
    QString publishTitle() const override { return T("AUTOEDIT.PUBLISHTO"); }
    QString exportFileName(const Item &item) const override
    {
        return QStringLiteral("Automaton_%1.json").arg(item.name);
    }

    QJsonObject exportItem(const Item &item) const override
    {
        QJsonObject object{{QStringLiteral("name"), item.name},
                           {QStringLiteral("description"), item.description},
                           {QStringLiteral("type"), item.text("Type")},
                           {QStringLiteral("automaton"), QJsonDocument::fromJson(item.json.toUtf8()).object()}};
        if (item.extra.contains(QStringLiteral("GUID")))
            object.insert(QStringLiteral("GUID"), item.extra.value(QStringLiteral("GUID")));
        return object;
    }

    Item importItem(const QJsonObject &object) override
    {
        const QJsonValue content = object.value(QStringLiteral("automaton"));
        if (!content.isObject())
            throw Error(T("ERRORS.NOVALIDAUTOMATONFILE"));
        const QString type = object.value(QStringLiteral("type")).toString();
        if (typeName(typeFromName(type)) != type)
            throw Error(T("ERRORS.AUTOMATONTYPENOTSUPPORTED"));
        Item item;
        item.name = object.value(QStringLiteral("name")).toString();
        if (item.name.isEmpty())
            item.name = m_importedName;
        item.description = object.value(QStringLiteral("description")).toString();
        item.setText("Type", type);
        item.json = QString::fromUtf8(QJsonDocument(content.toObject()).toJson(QJsonDocument::Compact));
        const AutomatonDocument validated(item.json, typeFromName(type)); // throws if damaged
        return item;
    }

    bool importOther(const QByteArray &data, Item &item) override
    {
        if (!isAtoccFile(data))
            return false;
        const AtoccAutomaton imported = parseAtocc(data);
        item.name = m_importedName;
        item.setText("Type", typeName(imported.type));
        item.json = autoLayout(imported.automaton).toJsonString();
        return true;
    }

    QString importFilter() const override
    {
        return QStringLiteral("FLACI, AtoCC (*.json *.xml);;JSON (*.json);;XML (*.xml)");
    }

private:
    QString m_importedName;
};

} // namespace

} // namespace flaci::automata

namespace flaci::gui {

Module *createAutomataModule(QWidget *parent) { return new automata::AutomataModule(parent); }

} // namespace flaci::gui
