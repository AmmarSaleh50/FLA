#include "appicon.h"
#include "core/storage.h"

#include <QFile>
#include <QGuiApplication>
#include <QIconEngine>
#include <QPainter>
#include <QSvgRenderer>

namespace flaci::gui {

namespace {

const QString IconKey = QStringLiteral("appIcon");
constexpr int SmallSize = 24; ///< up to it "<name>-small.svg" is used if there is one

QString file(int index, const char *suffix = "")
{
    return QStringLiteral(":/flaci/icons/%1%2.svg").arg(QLatin1String(AppIcons[index].name), QLatin1String(suffix));
}

class SvgEngine : public QIconEngine {
public:
    explicit SvgEngine(int index) : m_index(index) {}
    QIconEngine *clone() const override { return new SvgEngine(m_index); }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode, QIcon::State) override
    {
        const int size = std::min(rect.width(), rect.height());
        const QString small = file(m_index, "-small");
        QSvgRenderer renderer(size * painter->device()->devicePixelRatio() <= SmallSize && QFile::exists(small) ? small : file(m_index));
        QRectF area(0, 0, size, size);
        area.moveCenter(QRectF(rect).center());
        renderer.render(painter, area);
    }

private:
    int m_index;
};

} // namespace

QIcon appIcon(int index) { return QIcon(new SvgEngine(index)); }

int currentAppIcon()
{
    const QString name = Storage::instance().value(IconKey);
    for (int i = 0; i < int(std::size(AppIcons)); ++i)
        if (name == QLatin1String(AppIcons[i].name))
            return i;
    return DefaultAppIcon;
}

void setAppIcon(int index)
{
    Storage::instance().setValue(IconKey, QString::fromLatin1(AppIcons[index].name));
    applyAppIcon();
}

void applyAppIcon() { QGuiApplication::setWindowIcon(appIcon(currentAppIcon())); }

} // namespace flaci::gui
