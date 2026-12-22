#include "htmlview.h"

#include <QDesktopServices>
#include <QDir>
#include <QRegularExpression>
#include <QTemporaryFile>

namespace flaci::gui {

HtmlView::HtmlView(QWidget *parent) : QTextBrowser(parent)
{
    setOpenLinks(false);
    connect(this, &QTextBrowser::anchorClicked, this, &HtmlView::openLink);
}

void HtmlView::setContent(const QString &html)
{
    // embedded documents cannot be displayed here, a link opens them in the PDF viewer of the system
    static const QRegularExpression frame(
        QStringLiteral(R"re(<iframe[^>]*\bsrc=["'](data:application/pdf[^"']*)["'][^>]*>(\s*</iframe>)?)re"),
        QRegularExpression::CaseInsensitiveOption);
    QString content = html;
    content.replace(frame, QStringLiteral("<a href=\"\\1\">PDF</a>"));
    setHtml(QStringLiteral("<div style=\"white-space:pre-wrap\">%1</div>").arg(content));
}

void HtmlView::openLink(const QUrl &url)
{
    static const QString prefix = QStringLiteral("data:application/pdf;base64,");
    const QString text = url.toString(QUrl::FullyEncoded);
    if (text.startsWith(prefix)) {
        QTemporaryFile file(QDir::temp().filePath(QStringLiteral("flaci-XXXXXX.pdf")));
        file.setAutoRemove(false); // needed by the viewer
        if (!file.open())
            return;
        file.write(QByteArray::fromBase64(QByteArray::fromPercentEncoding(text.mid(prefix.size()).toLatin1())));
        file.close();
        QDesktopServices::openUrl(QUrl::fromLocalFile(file.fileName()));
    } else if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
        QDesktopServices::openUrl(url);
    }
}

} // namespace flaci::gui
