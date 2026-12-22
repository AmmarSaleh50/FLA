#include "ll1dialog.h"
#include "core/i18n.h"
#include "gui/theme.h"

#include <QDialog>
#include <QHBoxLayout>
#include <QPushButton>
#include <QTextBrowser>

namespace flaci::gui {

namespace {

const QString Epsilon = QStringLiteral("ɛ"); // as in the sets returned by checkLL1()

QString coloured(const QString &text, bool nonterminal)
{
    return QStringLiteral("<span style='color:%1'>%2</span>")
        .arg(nonterminal ? color::Nonterminal().name() : color::Terminal().name(), text.toHtmlEscaped());
}

QString symbolsHtml(const QList<Symbol> &symbols)
{
    if (symbols.isEmpty())
        return QStringLiteral("ε");
    QStringList parts;
    for (const Symbol &symbol : symbols)
        parts.append(coloured(symbol.name, symbol.nonterminal));
    return parts.join(QLatin1Char(' '));
}

QString setHtml(const QStringList &set)
{
    return set.isEmpty() ? QStringLiteral("∅")
                         : QStringLiteral("{ ") + coloured(set.join(QStringLiteral(", ")), false) + QStringLiteral(" }");
}

QString function(const char *name, const QString &argument)
{
    return QStringLiteral("<b>%1</b>( %2 )").arg(QLatin1String(name), argument);
}

QString glyph(char16_t code, const ThemeColor &colour)
{
    return QStringLiteral("<span style=\"font-family:'%1'; color:%2\">%3</span>&nbsp;")
        .arg(iconFont(14).family(), colour().name(), QString(QChar(code)));
}
QString failure() { return glyph(0xf0e7, color::Error); }

/// Elements occurring in both lists, in sorted order.
QStringList intersection(const QStringList &first, const QStringList &second)
{
    QStringList result;
    for (const QString &name : first)
        if (second.contains(name) && !result.contains(name))
            result.append(name);
    js::sort(result);
    return result;
}

QString line(const QString &content, int indent = 0)
{
    return QStringLiteral("<div style='margin-left:%1px'>%2</div>").arg(indent).arg(content);
}

QString firstRequirement(const LL1Rule &rule)
{
    QString html = line(T("KFGEDIT.LL1.F1") + QLatin1Char(' ')
                        + T(rule.f1 ? "KFGEDIT.LL1.TRUE" : "KFGEDIT.LL1.FALSE") + QLatin1Char(':'));
    for (const bool empty : {false, true}) {
        for (const LL1Alternative &alternative : rule.alternatives) {
            if (alternative.first.isEmpty() != empty)
                continue;
            const QString first = function("FIRST", symbolsHtml(alternative.symbols));
            html += empty ? line(failure() + first + QStringLiteral(" = ∅, ") + T("KFGEDIT.LL1.EMPTYFIRST"))
                          : line(first + QStringLiteral(" = ") + setHtml(alternative.first), 20);
        }
    }
    for (int i = 0; i < rule.alternatives.size(); ++i) {
        for (int k = i + 1; k < rule.alternatives.size(); ++k) {
            const QStringList common = intersection(rule.alternatives[i].first, rule.alternatives[k].first);
            if (!common.isEmpty())
                html += line(failure() + function("FIRST", symbolsHtml(rule.alternatives[i].symbols))
                             + QStringLiteral(" ∩ ") + function("FIRST", symbolsHtml(rule.alternatives[k].symbols))
                             + QStringLiteral(" = ") + setHtml(common));
        }
    }
    return html;
}

QString secondRequirement(const LL1Rule &rule)
{
    const QString first = function("FIRST", coloured(rule.name, true));
    const QString follow = function("FOLLOW", coloured(rule.name, true));
    const bool nullable = rule.first.contains(Epsilon);
    QString html = line(T("KFGEDIT.LL1.F2") + QLatin1Char(' ')
                        + T(rule.f2 ? "KFGEDIT.LL1.TRUE" : "KFGEDIT.LL1.FALSE") + QLatin1Char(':'));
    html += line(first + QStringLiteral(" = ") + setHtml(rule.first) + QStringLiteral(", ")
                     + (nullable ? follow + QStringLiteral(" = ") + setHtml(rule.follow) + QLatin1Char(',')
                                 : T("KFGEDIT.LL1.NOEPSILON")),
                 20);
    if (nullable) {
        const QStringList common = intersection(rule.first, rule.follow);
        const QString both = first + QStringLiteral(" ∩ ") + follow + QStringLiteral(" = ") + setHtml(common);
        html += common.isEmpty() ? line(both, 20) : line(failure() + both);
    }
    return html;
}

} // namespace

QString ll1Html(const LL1Result &result)
{
    static const ThemeColor HeadColor{{0xC3, 0xE0, 0xF1}, {0x2B, 0x44, 0x55}};
    const auto summary = [](bool ok, const char *yes, const char *no) {
        return QStringLiteral("<h4 style='margin:4px 0'>%1%2</h4>")
            .arg(ok ? glyph(fa::Check, color::Success) : failure(), T(ok ? yes : no));
    };
    QString html = summary(result.f1, "KFGEDIT.LL1.F1OK", "KFGEDIT.LL1.F1NOTOK")
        + summary(result.f2, "KFGEDIT.LL1.F2OK", "KFGEDIT.LL1.F2NOTOK");
    for (const LL1Rule &rule : result.rules) {
        QStringList alternatives;
        for (const LL1Alternative &alternative : rule.alternatives)
            alternatives.append(symbolsHtml(alternative.symbols));
        html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='8' border='1' "
                               "style='border-collapse:collapse; border-color:%5; margin-top:16px'>"
                               "<tr><td style='background:%6'>%1 → %2</td></tr>"
                               "<tr><td>%3</td></tr><tr><td>%4</td></tr></table>")
                    .arg(coloured(rule.name, true), alternatives.join(QStringLiteral(" | ")), firstRequirement(rule),
                         secondRequirement(rule), color::Border().name(), HeadColor().name());
    }
    return html;
}

void showLL1Dialog(QWidget *parent, const LL1Result &result)
{
    showHtmlDialog(parent, T("KFGEDIT.LL1.TITLE"), ll1Html(result), parent->window()->size() * 0.8);
}

void showHtmlDialog(QWidget *parent, const QString &title, const QString &html, const QSize &size)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.resize(size);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 20, 20, 12);
    auto *browser = new QTextBrowser;
    browser->setFrameShape(QFrame::NoFrame);
    browser->setStyleSheet(QStringLiteral("border: none;"));
    browser->setHtml(QStringLiteral("<h3>%1</h3>%2").arg(title.toHtmlEscaped(), html));
    layout->addWidget(browser);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    QPushButton *ok = textButton(T("OK"), true);
    ok->setDefault(true);
    QObject::connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    buttons->addWidget(ok);
    layout->addLayout(buttons);
    dialog.exec();
}

} // namespace flaci::gui
