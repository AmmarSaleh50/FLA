// T-diagrams: list of the stored diagrams.
#include "core/i18n.h"
#include "core/js.h"
#include "diagrameditor.h"
#include "diagramio.h"
#include "diagrampainter.h"
#include "gui/dialogs.h"
#include "gui/documentmodule.h"

#include <QJsonDocument>
#include <QPainter>

namespace flaci::gui {

namespace {

constexpr double ThumbnailScale = 0.5;
constexpr double ThumbnailMargin = 10;

class CompilersModule : public DocumentModule {
public:
    explicit CompilersModule(QWidget *parent) : DocumentModule(ItemStore::diagrams(), parent) {}

protected:
    QString listTitle() const override { return T("TDIAG.MYDIAGRAMS"); }
    QString createHint() const override { return T("TDIAG.CREATENEWDIAGRAM"); }
    DocumentEditor *createEditor(const Item &item) override
    {
        m_library.refresh(tdiag::usedCompilers(item.json));
        return new DiagramEditor(item, itemStore());
    }

    QPixmap thumbnail(const Item &item, const QSize &size, qreal devicePixelRatio) override
    {
        QPixmap pixmap(size * devicePixelRatio);
        pixmap.setDevicePixelRatio(devicePixelRatio);
        pixmap.fill(QColor(0xee, 0xee, 0xee));
        QList<tdiag::Element> elements;
        QPointF origin(100000, 100000);
        for (const QJsonValue &value : QJsonDocument::fromJson(item.json.toUtf8()).array()) {
            const tdiag::Element element = tdiag::Element::fromJson(value.toObject());
            origin = {std::min(origin.x(), element.x), std::min(origin.y(), element.y)};
            elements.append(element);
        }
        QPainter painter(&pixmap);
        painter.scale(ThumbnailScale, ThumbnailScale);
        for (const tdiag::Element &element : std::as_const(elements)) {
            painter.save();
            painter.translate(QPointF(element.x + ThumbnailMargin, element.y + ThumbnailMargin) - origin);
            drawElement(painter, element);
            painter.restore();
        }
        return pixmap;
    }

    bool askNewItem(Item &item) override
    {
        item.json = QStringLiteral("[]");
        return askFields(T("TDIAG.CREATEDIAGRAM"), item);
    }
    bool askChange(Item &item) override { return askFields(T("TDIAG.EDITDIAGRAM"), item); }
    bool askDelete(const Item &item) override
    {
        return confirm(this, T("TDIAG.DELETEDIAGRAM"),
                       T("TDIAG.DELETEDIAGRAMASK", {{"NAME", item.name.toHtmlEscaped()}}), T("DELETE"), T("CANCEL"));
    }

    void prepareDuplicate(Item &copy) override { tdiag::cloneCompilers(copy, m_library); }
    QString publishTitle() const override { return T("TDIAG.PUBLISHTO"); }
    QString exportFileName(const Item &item) const override
    {
        return QStringLiteral("Diagram_%1.json").arg(item.name);
    }
    QJsonObject exportItem(const Item &item) const override { return tdiag::exportDiagram(item, m_library); }
    Item importItem(const QJsonObject &object) override { return tdiag::importDiagram(object, m_library); }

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

    tdiag::CompilerLibrary m_library;
};

} // namespace

Module *createCompilersModule(QWidget *parent) { return new CompilersModule(parent); }

} // namespace flaci::gui
