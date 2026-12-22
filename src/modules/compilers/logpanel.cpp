#include "logpanel.h"
#include "core/i18n.h"
#include "gui/theme.h"
#include "htmlview.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace flaci::gui {

namespace {
constexpr int MaxSize = 2;
constexpr char16_t CaretLeft = 0xf191;
constexpr char16_t CaretRight = 0xf152;
} // namespace

LogPanel::LogPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("logPanel"));
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(QStringLiteral("#logPanel { background: white; border-left: 1px solid #ccc; }"
                                 "#logPanel QPlainTextEdit, #logPanel QTextBrowser"
                                 " { font-family: Consolas, monospace; border: 1px solid #999; padding: 6px; }"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 8);
    auto *row = new QHBoxLayout;
    row->setSpacing(2);
    m_enlarge = iconButton(CaretLeft, QString());
    m_shrink = iconButton(CaretRight, QString());
    m_title = new QLabel;
    m_asHtml = new QCheckBox;
    m_asHtml->setObjectName(QStringLiteral("logAsHtml"));
    QToolButton *close = iconButton(fa::Times, QString());
    row->addWidget(m_enlarge);
    row->addWidget(m_shrink);
    row->addWidget(m_title);
    row->addStretch();
    row->addWidget(m_asHtml);
    row->addWidget(close);
    layout->addLayout(row);

    m_views = new QStackedWidget;
    m_text = new QPlainTextEdit;
    m_text->setObjectName(QStringLiteral("logText"));
    m_text->setReadOnly(true);
    m_html = new HtmlView;
    m_html->setObjectName(QStringLiteral("logHtml"));
    m_views->addWidget(m_text);
    m_views->addWidget(m_html);
    layout->addWidget(m_views, 1);

    connect(m_enlarge, &QToolButton::clicked, this, [this] { changeSize(1); });
    connect(m_shrink, &QToolButton::clicked, this, [this] { changeSize(-1); });
    connect(close, &QToolButton::clicked, this, &LogPanel::closeRequested);
    connect(m_asHtml, &QCheckBox::toggled, this, &LogPanel::updateView);
    updateButtons();
    retranslate();
}

int LogPanel::widthPercentage() { return 33 + 15 * s_size; }

void LogPanel::updateButtons()
{
    m_enlarge->setVisible(s_size < MaxSize);
    m_shrink->setVisible(s_size > 0);
}

void LogPanel::changeSize(int change)
{
    s_size = std::clamp(s_size + change, 0, MaxSize);
    updateButtons();
    emit resizeRequested();
}

void LogPanel::setLog(const QString &log)
{
    m_log = log;
    updateView();
}

void LogPanel::updateView()
{
    if (m_asHtml->isChecked()) {
        m_views->setCurrentWidget(m_html);
        m_html->setContent(m_log);
        m_html->verticalScrollBar()->setValue(m_html->verticalScrollBar()->maximum());
    } else {
        m_views->setCurrentWidget(m_text);
        m_text->setPlainText(m_log);
        m_text->verticalScrollBar()->setValue(m_text->verticalScrollBar()->maximum());
    }
}

void LogPanel::retranslate()
{
    m_title->setText(T("TDIAG.OUTPUT"));
    m_asHtml->setText(T("TDIAG.SHOWASHTML"));
}

} // namespace flaci::gui
