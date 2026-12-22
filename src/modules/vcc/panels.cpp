#include "panels.h"
#include "codeeditor.h"
#include "core/i18n.h"
#include "gui/theme.h"

#include <QCheckBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace flaci::gui {

// --- tool bar ---------------------------------------------------------------------------------------

ToolBar::ToolBar(const QColor &color, int height, QWidget *parent) : QWidget(parent), m_layout(new QHBoxLayout(this))
{
    setObjectName(QStringLiteral("toolBar"));
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(height);
    setStyleSheet(QStringLiteral("#toolBar { background: %1; }"
                                 "QLabel { color: white; font-size: 13px; font-weight: 500; }"
                                 "QPushButton { color: white; padding: 6px 8px; }"
                                 "QPushButton:hover { background: rgba(255,255,255,0.18); }"
                                 "QPushButton:disabled { color: rgba(255,255,255,0.4); }"
                                 "QComboBox { color: white; background: transparent; border: none; padding: 4px; }"
                                 "QComboBox:disabled { color: rgba(255,255,255,0.6); }"
                                 "QComboBox QAbstractItemView { color: #212121; background: white; }")
                      .arg(color.name()));
    m_layout->setContentsMargins(8, 0, 4, 0);
    m_layout->setSpacing(2);
}

QLabel *ToolBar::addLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    m_layout->addWidget(label);
    return label;
}

QPushButton *ToolBar::addButton(char16_t glyph, const QString &text)
{
    QPushButton *button = textButton(text);
    button->setIcon(icon(glyph, Qt::white));
    button->setIconSize({18, 18});
    button->setAutoDefault(false);
    m_layout->addWidget(button);
    return button;
}

void ToolBar::addWidget(QWidget *widget) { m_layout->addWidget(widget); }
void ToolBar::addStretch() { m_layout->addStretch(1); }

// --- panels -----------------------------------------------------------------------------------------

SidePanel::SidePanel(const char *titleKey, QWidget *parent) : QWidget(parent), m_titleKey(titleKey)
{
    setObjectName(QStringLiteral("sidePanel"));
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(QStringLiteral("#sidePanel { background: white; }"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *bar = new ToolBar(color::Primary, 48);
    m_title = bar->addLabel();
    bar->addStretch();
    QPushButton *close = bar->addButton(fa::Times);
    close->setObjectName(QStringLiteral("closePanel"));
    connect(close, &QPushButton::clicked, this, &SidePanel::closed);
    layout->addWidget(bar);
    m_content = new QVBoxLayout;
    layout->addLayout(m_content, 1);
}

void SidePanel::retranslate() { m_title->setText(T(m_titleKey)); }

TestPanel::TestPanel(const char *titleKey, const char *runKey, bool html, QWidget *parent)
    : SidePanel(titleKey, parent), m_runKey(runKey)
{
    const auto framed = [](QWidget *widget) {
        auto *frame = new QFrame;
        frame->setObjectName(QStringLiteral("frame"));
        frame->setStyleSheet(QStringLiteral("#frame { border: 1px solid #999; }"));
        auto *layout = new QVBoxLayout(frame);
        layout->setContentsMargins(1, 1, 1, 1);
        layout->addWidget(widget);
        return frame;
    };
    content()->setContentsMargins(20, 12, 20, 16);
    content()->setSpacing(6);

    m_inputLabel = new QLabel;
    content()->addWidget(m_inputLabel);
    m_input = new CodeEditor(CodeEditor::Language::Text);
    m_input->setObjectName(QStringLiteral("testInput"));
    content()->addWidget(framed(m_input), 1);
    connect(m_input, &QPlainTextEdit::textChanged, this, &TestPanel::inputEdited);

    m_run = textButton(QString(), true);
    m_run->setObjectName(QStringLiteral("runTest"));
    m_run->setIcon(icon(fa::Play, Qt::white));
    connect(m_run, &QPushButton::clicked, this, &TestPanel::run);
    content()->addWidget(m_run, 0, Qt::AlignHCenter);

    m_outputLabel = new QLabel;
    content()->addWidget(m_outputLabel);
    m_output = new CodeEditor(CodeEditor::Language::Text);
    m_output->setObjectName(QStringLiteral("testOutput"));
    m_output->setReadOnly(true);
    m_browser = new QTextBrowser;
    m_browser->setOpenLinks(false);
    m_browser->setStyleSheet(QStringLiteral("border: none;"));
    m_pages = new QStackedWidget;
    m_pages->addWidget(m_output);
    m_pages->addWidget(m_browser);
    content()->addWidget(framed(m_pages), 1);
    if (html) {
        m_html = new QCheckBox;
        content()->addWidget(m_html);
        connect(m_html, &QCheckBox::toggled, this, &TestPanel::showOutput);
    }
    retranslate();
}

QString TestPanel::input() const { return m_input->toPlainText(); }

void TestPanel::setInput(const QString &text) { m_input->showText(text); }

void TestPanel::setOutput(const QString &text)
{
    m_text = text;
    showOutput();
}

void TestPanel::showOutput()
{
    const bool html = m_html && m_html->isChecked();
    m_output->showText(m_text);
    m_browser->setHtml(html ? m_text : QString());
    m_pages->setCurrentWidget(html ? static_cast<QWidget *>(m_browser) : m_output);
}

void TestPanel::retranslate()
{
    SidePanel::retranslate();
    m_inputLabel->setText(T("TDIAG.INPUT"));
    m_outputLabel->setText(T("TDIAG.OUTPUT"));
    m_run->setText(T(m_runKey));
    if (m_html)
        m_html->setText(T("TDIAG.SHOWASHTML"));
}

ParseTablePanel::ParseTablePanel(QWidget *parent) : SidePanel("TDIAG.PARSERTABLE", parent)
{
    m_table = new QTableWidget;
    m_table->setObjectName(QStringLiteral("parseTable"));
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->horizontalHeader()->setMinimumSectionSize(36);
    m_table->verticalHeader()->setDefaultSectionSize(28);
    m_table->verticalHeader()->setDefaultAlignment(Qt::AlignCenter);
    m_table->setStyleSheet(QStringLiteral("QTableWidget { gridline-color: #bbb; }"
                                          "QHeaderView::section { background: #f5f5f5; border: none; padding: 4px;"
                                          " border-right: 1px solid #bbb; border-bottom: 1px solid #bbb; font-weight: bold; }"
                                          "QTableCornerButton::section { background: #f5f5f5; border: none; }"));
    content()->setContentsMargins(10, 10, 10, 10);
    content()->addWidget(m_table);
    retranslate();
}

void ParseTablePanel::setTable(const generator::ParseTable &table)
{
    const QStringList columns = table.terminals + table.nonterminals;
    m_table->setUpdatesEnabled(false);
    m_table->clear();
    m_table->setRowCount(int(table.rows.size()));
    m_table->setColumnCount(int(columns.size()));
    m_table->setHorizontalHeaderLabels(columns);
    for (int row = 0; row < table.rows.size(); ++row) {
        m_table->setVerticalHeaderItem(row, new QTableWidgetItem(QString::number(row)));
        for (int column = 0; column < columns.size(); ++column) {
            const QString &text = table.rows[row][column];
            if (text.isEmpty())
                continue;
            auto *item = new QTableWidgetItem(text);
            item->setTextAlignment(Qt::AlignCenter);
            if (text == QLatin1String("a"))
                item->setBackground(QColor(0xdd, 0xff, 0xdd));
            m_table->setItem(row, column, item);
        }
    }
    m_table->resizeColumnsToContents();
    m_table->setUpdatesEnabled(true);
}

} // namespace flaci::gui
