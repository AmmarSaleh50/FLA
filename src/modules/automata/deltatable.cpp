#include "deltatable.h"
#include "core/i18n.h"
#include "gui/theme.h"
#include "uitools.h"

#include <QClipboard>
#include <QGridLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QScreen>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>
#include <ranges>

namespace flaci::automata {

using namespace flaci::gui;

namespace {

QList<const State *> sortedByName(const Automaton &automaton)
{
    QList<const State *> states;
    for (const State &state : automaton.states)
        states.append(&state);
    std::stable_sort(states.begin(), states.end(),
                     [](const State *a, const State *b) { return a->name < b->name; });
    return states;
}

QString columnTitle(const QString &symbol) { return symbol.isEmpty() ? QStringLiteral("ε") : symbol; }

QLabel *headCell(const QString &text, const char *border)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setAlignment(Qt::AlignCenter);
    setThemedStyle(label, QStringLiteral("QLabel { font-weight: bold; padding: 8px; %1 }").arg(QLatin1String(border)));
    return label;
}

} // namespace

DeltaTable::DeltaTable(AutomatonDocument *document, QWidget *parent) : QDialog(parent), m_document(document)
{
    setWindowTitle(T("AUTOEDIT.DELTATABLE"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *bar = new QWidget;
    bar->setObjectName(QStringLiteral("dialogBar"));
    setThemedStyle(bar, QStringLiteral("#dialogBar { background: @Header; } QLabel { color: white; font-family: @DisplayFont; font-size: 19px; }"));
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(16, 8, 8, 8);
    row->addWidget(new QLabel(windowTitle()), 1);
    QToolButton *copyButton = iconButton(fa::Copy, T("AUTOEDIT.COPYTRANSITIONTABLE"));
    copyButton->setIcon(icon(fa::Copy, Qt::white));
    connect(copyButton, &QToolButton::clicked, this, &DeltaTable::copy);
    row->addWidget(copyButton);
    QToolButton *close = iconButton(fa::Times, QString());
    close->setIcon(icon(fa::Times, Qt::white));
    connect(close, &QToolButton::clicked, this, &QDialog::accept);
    row->addWidget(close);
    layout->addWidget(bar);
    m_area = new QScrollArea;
    m_area->setFrameShape(QFrame::NoFrame);
    setThemedStyle(m_area, QStringLiteral("QScrollArea, #deltaTable { background: @Surface; }"));
    layout->addWidget(m_area);
    rebuild();
}

QStringList DeltaTable::symbols() const
{
    QStringList result = m_document->automaton().alphabet;
    if (m_document->type() == AutomatonType::NEA)
        result.prepend(QString());
    return result;
}

QString DeltaTable::cellText(int state, const QString &symbol) const
{
    QStringList names;
    for (int target : m_document->targets(state, symbol))
        names.append(m_document->automaton().stateById(target)->name);
    const QString text = names.join(QStringLiteral(", "));
    if (m_document->type() != AutomatonType::NEA)
        return text;
    return names.isEmpty() ? QStringLiteral("∅") : QLatin1Char('{') + text + QLatin1Char('}');
}

void DeltaTable::rebuild()
{
    const QStringList columns = symbols();
    const QList<const State *> states = sortedByName(m_document->automaton());
    m_table = new QWidget;
    m_table->setObjectName(QStringLiteral("deltaTable"));
    auto *grid = new QGridLayout(m_table);
    grid->setContentsMargins(16, 16, 16, 16);
    grid->setSpacing(0);
    grid->addWidget(headCell(QStringLiteral("δ"), "border: 0px solid @Strong; border-right-width: 1px; border-bottom-width: 1px;"),
                    0, 0);
    for (const auto [c, column] : std::views::enumerate(columns))
        grid->addWidget(headCell(columnTitle(column), "border: 0px solid @Strong; border-bottom-width: 1px;"), 0, c + 1);
    for (const auto [r, state] : std::views::enumerate(states)) {
        const int source = state->id;
        grid->addWidget(headCell(state->name, "border: 0px solid @Strong; border-right-width: 1px;"), r + 1, 0);
        for (const auto [c, symbol] : std::views::enumerate(std::as_const(columns))) {
            const QList<int> current = m_document->targets(source, symbol);
            auto *cell = new QToolButton;
            cell->setObjectName(QStringLiteral("cell_%1_%2").arg(source).arg(symbol));
            cell->setText(buttonText(cellText(source, symbol)));
            cell->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            cell->setMinimumSize(44, 40);
            cell->setPopupMode(QToolButton::InstantPopup);
            setThemedStyle(cell, QStringLiteral(
                "QToolButton { border-right: 1px solid @Border; border-bottom: 1px solid @Border; border-radius: 0; }"));
            auto *menu = new QMenu(cell);
            for (const State *target : states) {
                const int id = target->id;
                QAction *action = menu->addAction(buttonText(target->name));
                action->setCheckable(true);
                action->setChecked(current.contains(id));
                // queued: the table including this menu is replaced
                connect(action, &QAction::triggered, this, [this, source, symbol, id] {
                    m_document->toggleTarget(source, symbol, id);
                    rebuild();
                }, Qt::QueuedConnection);
            }
            cell->setMenu(menu);
            grid->addWidget(cell, r + 1, c + 1);
        }
    }
    constexpr char16_t PlusCircle = 0xf055;
    QToolButton *add = iconButton(PlusCircle, T("AUTOEDIT.CREATENEWSTATE"));
    add->setObjectName(QStringLiteral("addState"));
    connect(add, &QToolButton::clicked, this, [this] {
        m_newStates.append(m_document->addState());
        rebuild();
    }, Qt::QueuedConnection);
    grid->addWidget(add, int(states.size()) + 1, 0, Qt::AlignCenter);

    m_table->adjustSize();
    const QSize limit = parentWidget() ? parentWidget()->window()->size() * 0.9 : QSize(1000, 700);
    m_area->setMinimumSize((m_table->size() + QSize(12, 12)).expandedTo({260, 120}).boundedTo(limit));
    m_area->setWidget(m_table); // deletes the previous table
    adjustSize();
}

QString DeltaTable::toHtml() const
{
    const QStringList columns = symbols();
    const QString cell = QStringLiteral("<td style='text-align:center;white-space:nowrap;%1'>%2</td>");
    const auto bold = [](const QString &text) { return QStringLiteral("<b>%1</b>").arg(text.toHtmlEscaped()); };
    QString html = QStringLiteral("<table cellspacing='0' cellpadding='8'><tr>");
    html += cell.arg(QStringLiteral("border-bottom:1px solid gray;border-right:1px solid gray"), bold(QStringLiteral("δ")));
    for (const QString &symbol : columns)
        html += cell.arg(QStringLiteral("border-bottom:1px solid gray"), bold(columnTitle(symbol)));
    html += QStringLiteral("</tr>");
    for (const State &state : m_document->automaton().states) {
        html += QStringLiteral("<tr>") + cell.arg(QStringLiteral("border-right:1px solid gray"), bold(state.name));
        for (const QString &symbol : columns)
            html += cell.arg(QString(), cellText(state.id, symbol).toHtmlEscaped());
        html += QStringLiteral("</tr>");
    }
    return html + QStringLiteral("</table>");
}

void DeltaTable::copy() const
{
    const QStringList columns = symbols();
    QStringList line{QStringLiteral("δ")};
    for (const QString &symbol : columns)
        line.append(columnTitle(symbol));
    QString text = line.join(QLatin1Char('\t'));
    for (const State &state : m_document->automaton().states) {
        line = {state.name};
        for (const QString &symbol : columns)
            line.append(cellText(state.id, symbol));
        text += QLatin1Char('\n') + line.join(QLatin1Char('\t'));
    }
    auto *data = new QMimeData;
    data->setHtml(toHtml());
    data->setText(text);
    QGuiApplication::clipboard()->setMimeData(data);
}

} // namespace flaci::automata
