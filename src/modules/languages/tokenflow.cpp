#include "tokenflow.h"
#include "gui/theme.h"

#include <QCursor>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>

namespace flaci::gui {

namespace {

constexpr int LineHeight = 32;
constexpr int GroupSpacing = 5;
const QString IconPrefix = QStringLiteral("icon:");

QFont fontFor(const Token &token, const QFont &base)
{
    if (token.text.startsWith(IconPrefix))
        return iconFont(18);
    if (token.style == Token::Chip)
        return monoFont(16);
    QFont font = base;
    font.setPixelSize(token.style == Token::Superscript || token.style == Token::Subscript ? 11 : 16);
    font.setItalic(token.style == Token::Italic);
    font.setBold(token.style == Token::Bold);
    return font;
}

QString shown(const Token &token)
{
    return token.text.startsWith(IconPrefix) ? QString(QChar(token.text.mid(IconPrefix.size()).toUShort(nullptr, 16)))
                                             : token.text;
}

int widthOf(const Token &token, const QFont &base)
{
    const int text = QFontMetrics(fontFor(token, base)).horizontalAdvance(shown(token));
    return token.style == Token::Chip ? std::max(text, 9) + 13 : text;
}

} // namespace

TokenFlow::TokenFlow(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void TokenFlow::clear()
{
    m_groups.clear();
    m_hovered = -1;
    changed();
}

void TokenFlow::add(const QList<Token> &group, const std::function<void(int)> &clicked)
{
    m_groups.append({group, clicked, false});
    changed();
}

void TokenFlow::newLine()
{
    m_groups.append({{}, {}, true});
    changed();
}

void TokenFlow::changed()
{
    updateGeometry();
    update();
}

int TokenFlow::layout(int width, QList<Placed> *placed) const
{
    int x = 0, y = 0;
    for (int g = 0; g < m_groups.size(); ++g) {
        if (m_groups[g].lineBreak) {
            x = 0;
            y += LineHeight;
            continue;
        }
        int total = 0;
        for (const Token &token : m_groups[g].tokens)
            total += widthOf(token, font());
        if (x > 0 && x + total > width) {
            x = 0;
            y += LineHeight;
        }
        for (int t = 0; t < m_groups[g].tokens.size(); ++t) {
            const int w = widthOf(m_groups[g].tokens[t], font());
            if (x > 0 && x + w > width) { // a single word longer than the line
                x = 0;
                y += LineHeight;
            }
            if (placed)
                placed->append({QRect(x, y, w, LineHeight), g, t});
            x += w;
        }
        x += GroupSpacing;
    }
    return y + LineHeight;
}

QSize TokenFlow::sizeHint() const
{
    const int width = std::max(300, this->width());
    return {300, layout(width, nullptr)};
}

int TokenFlow::hit(const QPoint &position, int &token) const
{
    QList<Placed> placed;
    layout(width(), &placed);
    for (const Placed &item : std::as_const(placed)) {
        if (item.rect.contains(position) && m_groups[item.group].clicked) {
            token = item.token;
            return item.group;
        }
    }
    return -1;
}

void TokenFlow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QList<Placed> placed;
    layout(width(), &placed);
    for (const Placed &item : std::as_const(placed)) {
        const Token &token = m_groups[item.group].tokens[item.token];
        if (token.style == Token::Chip) {
            const QRectF chip = QRectF(item.rect).adjusted(1.5, 3.5, -1.5, -3.5);
            // a cell of a tape, the thicker lower edge makes it look like a key
            p.setPen(Qt::NoPen);
            p.setBrush(item.group == m_hovered ? color::Accent() : color::BorderStrong());
            p.drawRoundedRect(chip, 6, 6);
            p.setBrush(item.group == m_hovered ? color::SurfaceHover() : color::Surface());
            p.drawRoundedRect(chip.adjusted(1.5, 1.5, -1.5, -3), 5, 5);
        }
        p.setPen(color::Text());
        p.setFont(fontFor(token, font()));
        QRect rect = item.rect;
        if (token.style == Token::Superscript)
            rect.translate(0, -6);
        if (token.style == Token::Subscript)
            rect.translate(0, 5);
        p.drawText(rect, Qt::AlignCenter | Qt::TextDontClip, shown(token));
    }
}

void TokenFlow::mouseMoveEvent(QMouseEvent *event)
{
    int token = 0;
    const int group = hit(event->pos(), token);
    if (group == m_hovered)
        return;
    m_hovered = group;
    if (group >= 0)
        setCursor(Qt::PointingHandCursor);
    else
        unsetCursor();
    update();
}

void TokenFlow::leaveEvent(QEvent *)
{
    m_hovered = -1;
    update();
}

void TokenFlow::mouseReleaseEvent(QMouseEvent *event)
{
    int token = 0;
    const int group = hit(event->pos(), token);
    if (event->button() != Qt::LeftButton || group < 0)
        return;
    const auto clicked = m_groups[group].clicked; // the handler may rebuild the groups
    clicked(token);
}

QIcon characterIcon(const QString &character)
{
    return character.startsWith(IconPrefix) ? icon(character.mid(IconPrefix.size()).toUShort(nullptr, 16)) : QIcon();
}

void chooseCharacter(QWidget *parent, const QStringList &characters, const std::function<void(const QString &)> &chosen)
{
    QMenu menu(parent);
    for (const QString &character : characters) {
        const QIcon symbol = characterIcon(character);
        QAction *action = symbol.isNull() ? menu.addAction(QString(character).replace(QLatin1Char('&'), QStringLiteral("&&")))
                                          : menu.addAction(symbol, QString());
        action->setData(character);
    }
    if (const QAction *action = menu.exec(QCursor::pos()))
        chosen(action->data().toString());
}

} // namespace flaci::gui
