#include "theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QGraphicsDropShadowEffect>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QToolButton>

namespace flaci::gui {

namespace {

QString &iconFamily()
{
    static QString family;
    return family;
}

/// Draws a glyph of the icon font at any size, so icons stay sharp on scaled displays.
class GlyphEngine : public QIconEngine {
public:
    GlyphEngine(char16_t glyph, const QColor &color) : m_glyph(glyph), m_color(color) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        painter->save();
        QColor color = m_color;
        if (mode == QIcon::Disabled)
            color.setAlphaF(0.3f);
        painter->setPen(color);
        painter->setFont(iconFont(int(rect.height() * 0.86)));
        painter->drawText(rect, Qt::AlignCenter, QString(QChar(m_glyph)));
        painter->restore();
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::TextAntialiasing);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }
    QIconEngine *clone() const override { return new GlyphEngine(m_glyph, m_color); }

private:
    char16_t m_glyph;
    QColor m_color;
};

const char *StyleSheet = R"(
QWidget { font-family: "Roboto", "Segoe UI", sans-serif; font-size: 14px; color: #212121; }
QLabel[caption="true"] { font-size: 12px; color: rgba(0,0,0,0.54); }
QLabel[error="true"] { font-size: 12px; color: red; }
QLabel[card="true"] { background: white; padding: 16px 20px; border: 1px solid #ddd; }
QToolTip { background: #616161; color: white; border: none; padding: 4px 8px; }
QToolButton { background: transparent; border: none; border-radius: 4px; padding: 5px; }
QToolButton:hover { background: rgba(0,0,0,0.08); }
QToolButton:checked { background: rgba(2,136,209,0.20); }
QToolButton::menu-indicator { image: none; }
QPushButton { background: transparent; border: none; border-radius: 3px; padding: 7px 12px; color: rgb(2,136,209); font-weight: 500; }
QPushButton:hover { background: rgba(2,136,209,0.10); }
QPushButton:disabled { color: rgba(0,0,0,0.30); }
QPushButton[raised="true"] { background: rgb(2,136,209); color: white; }
QPushButton[raised="true"]:hover { background: rgb(2,119,189); }
QPushButton[raised="true"]:disabled { background: rgba(0,0,0,0.12); color: rgba(0,0,0,0.30); }
QToolButton[floating="true"] { background: rgb(255,171,0); border-radius: 28px; }
QToolButton[floating="true"]:hover { background: rgb(255,196,0); }
QLineEdit { background: transparent; border: none; border-bottom: 1px solid rgba(0,0,0,0.25); padding: 4px 2px; selection-background-color: rgb(2,136,209); }
QLineEdit:focus { border-bottom: 2px solid rgb(2,136,209); padding-bottom: 3px; }
QPlainTextEdit, QTextEdit { background: white; border: 1px solid rgba(0,0,0,0.15); selection-background-color: rgb(2,136,209); }
QMenu { background: white; border: 1px solid #ccc; padding: 6px 0; }
QMenu::item { padding: 8px 24px 8px 12px; }
QMenu::item:selected { background: rgba(2,136,209,0.12); }
QMenu::item:disabled { color: rgba(0,0,0,0.35); }
QTabWidget::pane { border: none; border-top: 1px solid #ddd; }
QTabBar { background: white; }
QTabBar::tab { background: white; padding: 12px 16px; border-bottom: 2px solid transparent; color: rgba(0,0,0,0.6); }
QTabBar::tab:selected { color: rgb(2,136,209); border-bottom: 2px solid rgb(255,171,0); }
QScrollBar:vertical { background: transparent; width: 10px; }
QScrollBar:horizontal { background: transparent; height: 10px; }
QScrollBar::handle { background: rgba(0,0,0,0.25); border-radius: 5px; min-height: 24px; min-width: 24px; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; border: none; width: 0; height: 0; }
QDialog { background: white; }
QSlider::groove:horizontal { height: 2px; background: #bbb; }
QSlider::handle:horizontal { background: rgb(2,136,209); width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; }
)";

} // namespace

void applyTheme()
{
    const int id = QFontDatabase::addApplicationFont(QStringLiteral(":/flaci/fonts/fontawesome-webfont.ttf"));
    if (id >= 0)
        iconFamily() = QFontDatabase::applicationFontFamilies(id).value(0);
    QApplication::setStyle(QStringLiteral("Fusion"));
    QPalette palette;
    palette.setColor(QPalette::Window, color::Background);
    palette.setColor(QPalette::Base, Qt::white);
    palette.setColor(QPalette::Button, Qt::white);
    palette.setColor(QPalette::Text, QColor(0x21, 0x21, 0x21));
    palette.setColor(QPalette::WindowText, QColor(0x21, 0x21, 0x21));
    palette.setColor(QPalette::ButtonText, QColor(0x21, 0x21, 0x21));
    palette.setColor(QPalette::PlaceholderText, QColor(0, 0, 0, 97));
    palette.setColor(QPalette::Highlight, color::Primary);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Link, color::Primary);
    palette.setColor(QPalette::LinkVisited, color::Primary);
    palette.setColor(QPalette::Accent, color::Primary);
    QApplication::setPalette(palette);
    qApp->setStyleSheet(QString::fromLatin1(StyleSheet));
}

QFont iconFont(int pixelSize)
{
    QFont font(iconFamily());
    font.setPixelSize(std::max(1, pixelSize));
    return font;
}

QIcon icon(char16_t glyph, const QColor &color) { return QIcon(new GlyphEngine(glyph, color)); }

QToolButton *iconButton(char16_t glyph, const QString &toolTip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setIcon(icon(glyph));
    button->setIconSize({20, 20});
    button->setToolTip(toolTip);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QPushButton *textButton(const QString &text, bool raised, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setProperty("raised", raised);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QToolButton *floatingButton(char16_t glyph, const QString &toolTip, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setProperty("floating", true);
    button->setFixedSize(56, 56);
    button->setIcon(icon(glyph, Qt::white));
    button->setIconSize({24, 24});
    button->setToolTip(toolTip);
    button->setCursor(Qt::PointingHandCursor);
    auto *shadow = new QGraphicsDropShadowEffect(button);
    shadow->setBlurRadius(12);
    shadow->setOffset(0, 3);
    shadow->setColor(QColor(0, 0, 0, 90));
    button->setGraphicsEffect(shadow);
    return button;
}

} // namespace flaci::gui
