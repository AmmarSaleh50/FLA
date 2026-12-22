#include "core/i18n.h"
#include "core/js.h"
#include "core/resources.h"
#include "core/storage.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

using namespace flaci;

class TestStorage : public QObject {
    Q_OBJECT
private slots:
    void init()
    {
        m_directory = std::make_unique<QTemporaryDir>();
        m_file = m_directory->filePath(QStringLiteral("sub/storage.json"));
        Storage::instance().setFile(m_file);
    }

    void itemsSurviveReload()
    {
        ItemStore store = ItemStore::automata();
        Item item;
        item.name = QStringLiteral("Größe \"1\"");
        item.json = QStringLiteral("{\"States\":[]}");
        item.setText("Type", QStringLiteral("DEA"));
        const QString first = store.add(item).id;
        const QString second = store.add(item).id;
        QVERIFY(first != second);

        Storage::instance().setFile(m_file); // forces reading the file again
        QCOMPARE(store.items().size(), 2);
        Item loaded;
        QVERIFY(store.find(first, loaded));
        QCOMPARE(loaded.name, item.name);
        QCOMPARE(loaded.json, item.json);
        QCOMPARE(loaded.text("Type"), QStringLiteral("DEA"));

        loaded.name = QStringLiteral("renamed");
        store.update(loaded);
        store.remove(second);
        Storage::instance().setFile(m_file);
        QCOMPARE(store.items().size(), 1);
        QCOMPARE(store.items()[0].name, QStringLiteral("renamed"));
        QVERIFY(ItemStore::grammars().items().isEmpty());
    }

    void damagedFileIsKept()
    {
        QDir().mkpath(m_directory->filePath(QStringLiteral("sub")));
        QFile file(m_file);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{ broken");
        file.close();
        Storage::instance().setValue(QStringLiteral("key"), QStringLiteral("value"));
        const QStringList copies = QDir(m_directory->filePath(QStringLiteral("sub")))
                                       .entryList({QStringLiteral("storage.json.damaged-*")});
        QCOMPARE(copies.size(), 1);
        QFile copy(m_directory->filePath(QStringLiteral("sub/") + copies[0]));
        QVERIFY(copy.open(QIODevice::ReadOnly));
        QCOMPARE(copy.readAll(), QByteArray("{ broken"));
    }

    void translations()
    {
        I18n &i18n = I18n::instance();
        i18n.setLanguage(QStringLiteral("EN"));
        QCOMPARE(T("CANCEL"), QStringLiteral("Cancel"));
        QCOMPARE(T("REGEXPEDIT.RAILROAD.GROUP", {{QStringLiteral("GROUP"), QStringLiteral("{{GROUP}}")}}).count(u'{'), 2);
        QCOMPARE(T("UNKNOWN.KEY"), QStringLiteral("UNKNOWN.KEY"));
    }

    /// Every text exists in both languages with the same placeholders.
    void translationsAreComplete()
    {
        QHash<QString, QString> texts[2];
        for (int i = 0; i < 2; ++i) {
            const QString name = i == 0 ? QStringLiteral("i18n/DE.json") : QStringLiteral("i18n/EN.json");
            collect(QJsonDocument::fromJson(readResource(name)).object(), QString(), texts[i]);
        }
        QVERIFY(texts[0].size() > 400);
        QCOMPARE(QSet<QString>(texts[0].keyBegin(), texts[0].keyEnd()),
                 QSet<QString>(texts[1].keyBegin(), texts[1].keyEnd()));
        for (auto it = texts[0].cbegin(); it != texts[0].cend(); ++it) {
            QVERIFY2(!texts[1][it.key()].isEmpty(), qPrintable(it.key()));
            QVERIFY2(placeholders(it.value()) == placeholders(texts[1][it.key()]), qPrintable(it.key()));
        }
    }

private:
    static void collect(const QJsonObject &object, const QString &prefix, QHash<QString, QString> &texts)
    {
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (it->isObject())
                collect(it->toObject(), prefix + it.key() + QLatin1Char('.'), texts);
            else
                texts.insert(prefix + it.key(), it->toString());
        }
    }
    static QStringList placeholders(const QString &text)
    {
        static const QRegularExpression expression(QStringLiteral(R"(\{\{\s*(\w+)\s*\}\})"));
        QStringList names;
        auto matches = expression.globalMatch(text);
        while (matches.hasNext())
            names.append(matches.next().captured(1));
        names.sort();
        return names;
    }

    std::unique_ptr<QTemporaryDir> m_directory;
    QString m_file;
};

QTEST_GUILESS_MAIN(TestStorage)
#include "test_storage.moc"
