#include "translationdialog.h"
#include "core/i18n.h"
#include "gui/dialogs.h"
#include "gui/theme.h"

#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>

namespace flaci::gui {

void showTranslations(QWidget *parent)
{
    I18n &i18n = I18n::instance();
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("translationDialog"));
    dialog.setWindowTitle(T("TRANSLATION"));
    dialog.resize(1000, 640);
    auto *layout = new QVBoxLayout(&dialog);

    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(T("TRANSLATIONTO")));
    auto *language = new QComboBox;
    language->setObjectName(QStringLiteral("language"));
    for (const QString &name : I18n::allLanguages())
        if (name != QLatin1String("DE"))
            language->addItem(name);
    language->setCurrentText(i18n.language());
    row->addWidget(language);
    auto *section = new QComboBox; // texts without section first
    section->setObjectName(QStringLiteral("section"));
    section->addItem(T("TRANSLATIONGENERAL"), QString());
    for (const QString &key : i18n.keys()) {
        const qsizetype dot = key.indexOf(QLatin1Char('.'));
        if (dot > 0 && section->findData(key.left(dot)) < 0)
            section->addItem(key.left(dot), key.left(dot));
    }
    row->addWidget(section);
    row->addStretch();
    QPushButton *save = textButton(T("SAVE"));
    save->setObjectName(QStringLiteral("export"));
    save->setAutoDefault(false);
    row->addWidget(save);
    layout->addLayout(row);

    auto *table = new QTableWidget(0, 3);
    table->setObjectName(QStringLiteral("texts"));
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->setEditTriggers(QAbstractItemView::AllEditTriggers);
    layout->addWidget(table, 1);

    const auto fill = [=, &i18n] {
        const QSignalBlocker blocker(table);
        const QString prefix = section->currentData().toString();
        table->setHorizontalHeaderLabels({QString(), QStringLiteral("DE"), language->currentText()});
        table->setRowCount(0);
        for (const QString &key : i18n.keys()) {
            if (key.contains(QLatin1Char('.')) ? prefix.isEmpty() || !key.startsWith(prefix + QLatin1Char('.')) : !prefix.isEmpty())
                continue;
            const int index = table->rowCount();
            table->insertRow(index);
            const QString cells[] = {key, i18n.text(QStringLiteral("DE"), key), i18n.text(language->currentText(), key)};
            for (int column = 0; column < 3; ++column) {
                auto *item = new QTableWidgetItem(cells[column]);
                if (column < 2)
                    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                table->setItem(index, column, item);
            }
        }
        table->resizeRowsToContents();
    };
    QObject::connect(language, &QComboBox::currentTextChanged, table, fill);
    QObject::connect(section, &QComboBox::currentIndexChanged, table, fill);
    QObject::connect(table, &QTableWidget::itemChanged, table, [=, &i18n](const QTableWidgetItem *item) {
        if (item->column() == 2)
            i18n.setText(language->currentText(), table->item(item->row(), 0)->text(), item->text());
    });
    QObject::connect(save, &QPushButton::clicked, &dialog, [&, language] {
        saveFile(&dialog, language->currentText() + QStringLiteral(".json"), QStringLiteral("JSON (*.json)"),
                 i18n.toJson(language->currentText()));
    });
    fill();
    dialog.exec();
    i18n.refresh();
}

} // namespace flaci::gui
