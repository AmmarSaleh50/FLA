#include "core/i18n.h"
#include "grammareditor.h"
#include "gui/dialogs.h"
#include "gui/rulediagram.h"
#include "gui/chalk.h"
#include "gui/theme.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>

namespace flaci::gui {

namespace {

class GrammarsModule : public DocumentModule {
public:
    explicit GrammarsModule(QWidget *parent) : DocumentModule(ItemStore::grammars(), parent) { retranslate(); }

protected:
    QString listTitle() const override { return T("KFGEDIT.MYGRAMMARS"); }
    QString createHint() const override { return T("KFGEDIT.CREATENEWGRAMMAR"); }
    DocumentEditor *createEditor(const Item &item) override { return new GrammarEditor(item, itemStore()); }

    QPixmap thumbnail(const Item &item, const QSize &size, qreal devicePixelRatio) override
    {
        const QJsonObject content = QJsonDocument::fromJson(item.json.toUtf8()).object();
        QList<Rule> rules = Grammar::rulesFromJson(content.value(QStringLiteral("bnf")).toArray());
        if (rules.isEmpty()) {
            const QString text = content.value(QStringLiteral("inputText")).toString();
            rules = parseBNF(text.isEmpty() ? item.text("GrammarText") : text).rules;
        }
        constexpr int visibleRules = 8; // more do not fit into a card
        QPixmap pixmap(size * devicePixelRatio);
        pixmap.setDevicePixelRatio(devicePixelRatio);
        pixmap.fill(color::Background());
        QPainter painter(&pixmap);
        paintGrid(painter, QRectF(QPointF(), size), 12);
        painter.scale(0.5, 0.5);
        RuleDiagram::paintRules(painter, rules.first(std::min<qsizetype>(rules.size(), visibleRules)));
        return pixmap;
    }

    bool askNewItem(Item &item) override
    {
        if (!askFields(T("KFGEDIT.CREATENEWGRAMMAR"), item))
            return false;
        item.json = QStringLiteral("{}");
        item.setText("Language", QStringLiteral("L"));
        item.setText("GrammarText", QString());
        return true;
    }
    bool askChange(Item &item) override { return askFields(T("KFGEDIT.EDITGRAMMAR"), item); }
    bool askDelete(const Item &item) override
    {
        return confirm(this, T("KFGEDIT.DELETEGRAMMAR"),
                       T("KFGEDIT.DELETEGRAMMARASK", {{QStringLiteral("NAME"), item.name.toHtmlEscaped()}}), T("DELETE"));
    }

    QString publishTitle() const override { return T("KFGEDIT.PUBLISHTO"); }
    QString exportFileName(const Item &item) const override
    {
        return QStringLiteral("Grammar_") + item.name + QStringLiteral(".json");
    }
    QJsonObject exportItem(const Item &item) const override
    {
        return {{QStringLiteral("name"), item.name},
                {QStringLiteral("description"), item.description},
                {QStringLiteral("language"), item.text("Language")},
                {QStringLiteral("grammar"), QJsonDocument::fromJson(item.json.toUtf8()).object()},
                {QStringLiteral("text"), item.text("GrammarText")}};
    }
    Item importItem(const QJsonObject &object) override
    {
        const QJsonValue grammar = object.value(QStringLiteral("grammar"));
        if (!grammar.isObject())
            throw Error(T("ERRORS.NOVALIDGRAMMARFILE"));
        Item item;
        item.name = object.value(QStringLiteral("name")).toString();
        item.description = object.value(QStringLiteral("description")).toString();
        item.json = QString::fromUtf8(QJsonDocument(grammar.toObject()).toJson(QJsonDocument::Compact));
        item.setText("Language", object.value(QStringLiteral("language")).toString());
        item.setText("GrammarText", object.value(QStringLiteral("text")).toString());
        return item;
    }

private:
    bool askFields(const QString &title, Item &item)
    {
        ItemFields fields{item.name, item.description, {}};
        if (!askItemFields(this, title, fields))
            return false;
        item.name = fields.name;
        item.description = fields.description;
        return true;
    }
};

} // namespace

Module *createGrammarsModule(QWidget *parent) { return new GrammarsModule(parent); }

} // namespace flaci::gui
