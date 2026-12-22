// Compares the generators with recorded results of the original (generate_fixtures.js) and tests ScriptRunner.
#include "core/scanner.h"
#include "generator/generator.h"

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJSEngine>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QThread>
#include <cmath>

using namespace flaci;
using namespace flaci::generator;

namespace {

/// Random numbers in the names of LL(1) functions differ.
QString withoutNumbers(QString code)
{
    static const QRegularExpression names(QStringLiteral("(rule_[A-Za-z_]+)[0-9]+"));
    return code.replace(names, QStringLiteral("\\1#"));
}

/// Position and surroundings of the first difference.
QString difference(const QString &actual, const QString &expected)
{
    qsizetype i = 0;
    while (i < actual.size() && i < expected.size() && actual[i] == expected[i])
        ++i;
    return QStringLiteral("at %1\n  actual:   %2\n  expected: %3")
        .arg(i).arg(actual.mid(std::max<qsizetype>(0, i - 60), 160), expected.mid(std::max<qsizetype>(0, i - 60), 160));
}

/// Object from JSON with single quotes (moc does not understand raw strings with quotes).
QJsonObject json(const char *text) { return QJsonDocument::fromJson(QByteArray(text).replace('\'', '"')).object(); }

} // namespace

class GeneratorTest : public QObject {
    Q_OBJECT

private:
    QJsonArray m_cases;
    QString m_parserRuntime, m_lexerRuntime;

    /// Runs `code` for all inputs of a case; returns the first deviation.
    static QString compareRuns(const QString &code, const QJsonObject &test, const QJsonArray &results, int &count)
    {
        ScriptRunner runner;
        for (qsizetype i = 0; i < results.size(); ++i) {
            const QString input = test["inputs"].toArray()[i].toString();
            const QJsonObject expected = results[i].toObject();
            QJsonObject actual;
            try {
                actual = {{"value", runner.parse(code, input)}};
            } catch (const Error &error) {
                actual = {{"error", error.text}};
            }
            ++count;
            // Messages of the JavaScript engine itself have other words in V8.
            const QString kind = expected["error"].toString().section(':', 0, 0);
            if ((kind == "TypeError" || kind == "RangeError") && actual["error"].toString().startsWith(kind))
                continue;
            if (actual != expected)
                return QStringLiteral("input %1: %2 instead of %3")
                    .arg(input, QString::fromUtf8(QJsonDocument(actual).toJson()),
                         QString::fromUtf8(QJsonDocument(expected).toJson()));
        }
        return {};
    }

private slots:
    void initTestCase()
    {
        QFile file(qEnvironmentVariable("FLACI_FIXTURES"));
        QVERIFY2(file.open(QIODevice::ReadOnly), "FLACI_FIXTURES must name tests/generator/fixtures.json");
        const QJsonObject fixtures = QJsonDocument::fromJson(file.readAll()).object();
        m_cases = fixtures["cases"].toArray();
        m_parserRuntime = fixtures["parserRuntime"].toString();
        m_lexerRuntime = fixtures["lexerRuntime"].toString();
        QVERIFY(m_cases.size() > 400);
    }

    void lalrMatchesOriginal()
    {
        int generated = 0, runs = 0;
        for (qsizetype i = 0; i < m_cases.size(); ++i) {
            const QJsonObject test = m_cases[i].toObject();
            const QByteArray label = "case " + QByteArray::number(i) + ' '
                + QJsonDocument(test["definition"].toObject()).toJson(QJsonDocument::Compact).left(1500) + '\n';
            Result result;
            QString error;
            try {
                result = generateLALR(test["definition"].toObject());
            } catch (const Error &e) {
                error = e.text;
            }
            // Only the kind of the error, the text after it is up to the JavaScript engine.
            QVERIFY2(error.section(':', 0, 0) == test["error"].toString().section(':', 0, 0), label + error.toUtf8());
            ++generated;
            if (!error.isEmpty())
                continue;
            QString code = test["code"].toString();
            code.replace("@PARSER@", m_parserRuntime).replace("@LEXER@", m_lexerRuntime);
            QVERIFY2(result.code == code, label + difference(result.code, code).toUtf8());
            QVERIFY2(result.log == test["log"].toString(), label + difference(result.log, test["log"].toString()).toUtf8());
            QCOMPARE(result.conflicts, test["conflicts"].toInt());
            if (!test["table"].isNull())
                QVERIFY2(result.parseTableHtml == test["table"].toString(),
                         label + difference(result.parseTableHtml, test["table"].toString()).toUtf8());
            const QString deviation = compareRuns(result.code, test, test["results"].toArray(), runs);
            QVERIFY2(deviation.isEmpty(), label + deviation.toUtf8());
        }
        qInfo("%d LALR definitions and %d parses identical", generated, runs);
    }

    /// Programs run with a faster parser than the one of Jison they contain. Changing a comment of the latter keeps it.
    void fastRuntimeMatchesJison()
    {
        QRandomGenerator random(1);
        const auto below = [&random](qsizetype limit) { return qsizetype(random.bounded(quint32(limit))); };
        int parses = 0, accepted = 0;
        for (qsizetype i = 0; i < m_cases.size(); ++i) {
            const QJsonObject test = m_cases[i].toObject();
            const QJsonArray known = test["inputs"].toArray();
            if (!test["error"].toString().isEmpty() || known.isEmpty())
                continue;
            QJsonArray inputs = known;
            for (int n = 0; n < 30; ++n) { // mixtures of the known ones
                QString text;
                for (qsizetype parts = 1 + below(6); parts > 0; --parts) {
                    const QString part = known[below(known.size())].toString().left(300);
                    const qsizetype from = below(3) ? 0 : below(part.size() + 1);
                    text += part.mid(from, below(3) ? -1 : below(part.size() + 1));
                    text += QStringList({"", "", " ", "\n", QString(QChar(0x20ac))}).at(below(5));
                }
                inputs.append(text);
            }
            const QString code = generateLALR(test["definition"].toObject()).code;
            QString original = code;
            original.remove("//print('RECOVER!!');");
            QVERIFY(original != code);
            const QString tail = "\nreturn JSON.stringify(JSON.parse(input).map(function (text) {"
                                 "try { return [parser.parse(text)]; }"
                                 "catch (e) { return e instanceof TypeError || e instanceof RangeError ? e.name : '' + e; } }));";
            const auto run = [&](const QString &program) {
                try {
                    return ScriptRunner().run(program, QJsonDocument(inputs).toJson());
                } catch (const Error &error) {
                    return error.text;
                }
            };
            const QString expected = run(original + tail);
            const QByteArray label = "case " + QByteArray::number(i) + ' ';
            const QString native = run(code + tail);
            QVERIFY2(native == expected, label + difference(native, expected).toUtf8());
            const QString script = run(code + "\n// uses the lexer" + tail); // no part of it is calculated in C++
            QVERIFY2(script == expected, label + "script " + difference(script, expected).toUtf8());
            parses += int(inputs.size());
            accepted += int(expected.count(QLatin1String("[")));
        }
        qInfo("%d parses, %d accepted", parses, accepted);
        QVERIFY(accepted > 1000);
    }

    void scannerRulesMatchJavaScript()
    {
        QRandomGenerator random(2);
        const auto one = [&random](const QStringList &list) { return list.at(qsizetype(random.bounded(quint32(list.size())))); };
        const std::function<QString(int)> expression = [&](int depth) -> QString {
            static const QStringList atoms = {"a", "b", "c", "ab", ".", "\\d", "\\w", "\\s", "\\S", "\\W", "[ab]", "[^a]", "[a-c1]", "[^\\s\\d]",
                                              "\\n", "\\.", "\\u0061", "\\x62", "[\\]\\-x]", "$"};
            static const QStringList counts = {"", "", "", "*", "+", "?", "*?", "+?", "??", "{2}", "{1,2}", "{0,2}?", "{1,}"};
            QString result;
            for (int parts = 1 + random.bounded(3); parts > 0; --parts) {
                const QString atom = depth == 0 || random.bounded(3) ? one(atoms)
                    : one({"(", "(?:"}) + expression(depth - 1) + (random.bounded(2) ? "|" + expression(depth - 1) : "") + ")";
                result += atom + (atom == "$" ? "" : one(counts));
            }
            return result;
        };
        QJSEngine engine;
        QJSValue match = engine.evaluate("(function (source, text) { var m = new RegExp('^(?:' + source + ')').exec(text);"
                                         "return m ? m[0].length : -1; })");
        int compiled = 0, matches = 0;
        for (int i = 0; i < 6000; ++i) {
            const QString source = expression(2);
            const std::optional<ScannerRule> rule = ScannerRule::compile(source);
            if (!rule)
                continue;
            ++compiled;
            for (int n = 0; n < 6; ++n) {
                QString text;
                for (int length = random.bounded(9); length > 0; --length)
                    text += one({"a", "a", "b", "c", "1", " ", "\n", ".", "x", "]", "-", QString(QChar(0xe4)), QString(QChar(0x2028))});
                const int expected = match.call({source, text}).toInt();
                const QByteArray label = (source + " on " + text).toUtf8();
                const auto match = rule->match(text, 0);
                if (!match && match.error() == ScannerRule::Failure::TooLong)
                    continue;
                const qsizetype actual = match.value_or(-1);
                QVERIFY2(actual == expected, label + ": " + QByteArray::number(actual) + " instead of " + QByteArray::number(expected));
                QVERIFY2(expected < 0 || text.isEmpty() || text[0].unicode() > 127 || rule->first()[text[0].unicode()], label);
                matches += expected > 0;
            }
        }
        qInfo("%d expressions, %d matches", compiled, matches);
        QVERIFY(compiled > 3000 && matches > 3000);
    }

    void longInput()
    {
        const QJsonObject definition = json(
            "{'lex':{'rules':[{'expression':'[0-9]+','name':'n'},{'expression':'[+]','name':'+'}]},"
            "'bnf':[{'name':'E','rhs':[[[{'name':'E','type':'nt'},{'name':'+','type':'t'},{'name':'n','type':'t'}],"
            "'$$ = $1 + Number($3);'],[[{'name':'n','type':'t'}],'$$ = Number($1);']]}]}");
        ScriptRunner runner;
        const QString code = generateLALR(definition).code;
        QCOMPARE(runner.parse(code, QStringList(20000, "2").join('+')), "40000");
        // a parser that is used while another one is running
        QCOMPARE(runner.run(code + "return parser.parse('1+' + parser.parse('2+3')) + parser.parse('4');"), "10");
        // the program changes the scanner
        QCOMPARE(runner.run(code + "parser.lexer.rules[0] = /^([0-9])/; return parser.parse('1+2');"), "3");
    }

    void preparedEnginesAreIsolated()
    {
        for (int i = 0; i < 3; ++i) {
            ScriptRunner runner;
            QCOMPARE(runner.run("var before = [typeof mark, [].mark, typeof Object.prototype.mark, typeof $.mark].join();"
                                "mark = 1; Array.prototype.mark = 2; Object.prototype.mark = 3; $.mark = 4; JSON.parse = null; return before;"),
                     "undefined,,undefined,undefined");
        }
    }

    void ll1MatchesOriginal()
    {
        int generated = 0, runs = 0;
        for (qsizetype i = 0; i < m_cases.size(); ++i) {
            const QJsonObject test = m_cases[i].toObject();
            if (test["ll1"].isNull())
                continue;
            const QByteArray label = "case " + QByteArray::number(i) + ' '
                + QJsonDocument(test["definition"].toObject()).toJson(QJsonDocument::Compact).left(1500) + '\n';
            const QJsonObject expected = test["ll1"].toObject();
            QString code, error;
            try {
                code = generateLL1(test["definition"].toObject());
            } catch (const Error &e) {
                error = e.text;
            }
            ++generated;
            if (expected.contains("error")) {
                QVERIFY2(!error.isEmpty(), label + "expected " + expected["error"].toString().toUtf8());
                continue;
            }
            QVERIFY2(error.isEmpty(), label + error.toUtf8());
            const QString original = withoutNumbers(expected["code"].toString());
            QVERIFY2(withoutNumbers(code) == original, label + difference(withoutNumbers(code), original).toUtf8());
            const QString deviation = compareRuns(code, test, expected["results"].toArray(), runs);
            QVERIFY2(deviation.isEmpty(), label + deviation.toUtf8());
        }
        qInfo("%d LL(1) definitions and %d parses identical", generated, runs);
    }

    void ll1FixesOfTheOriginal()
    {
        // quotes and slashes in tokens, expressions matching the empty word
        const QJsonObject definition = json(
            "{'lex':{'rules':[{'expression':'','name':'new'},{'expression':'\\u0022','name':'\\u0022'},"
            "{'expression':'/','name':'a/\\u005c'}]},"
            "'bnf':[{'name':'S','rhs':[[[{'name':'\\u0022','type':'t'},{'name':'a/\\u005c','type':'t'}],'']]}]}");
        const QString code = generateLL1(definition);
        ScriptRunner runner;
        QCOMPARE(runner.parse(code, "\"/"), "\"/");
        QCOMPARE(runner.scan(code, "\"/"), "([\",\"\"\"], [a/\\,\"/\"])");
        QVERIFY_THROWS_EXCEPTION(Error, runner.parse(code, "x"));
    }

    void scan()
    {
        const QJsonObject definition = json(
            "{'lex':{'rules':[{'expression':'[0-9]+','name':'Num'},{'expression':'[+]','name':'it\\u0027s'},"
            "{'expression':' ','name':'IGNORE'}]},"
            "'bnf':[{'name':'S','rhs':[[[{'name':'Num','type':'t'}],'']]}]}");
        ScriptRunner runner;
        const QString lalr = generateLALR(definition).code;
        QCOMPARE(runner.scan(lalr, "12 +3"), "([Num,\"12\"], [it's,\"+\"], [Num,\"3\"])");
        QCOMPARE(runner.scan(lalr, ""), "()");
        QCOMPARE(runner.scan(lalr, "1 x"),
                 "([Num,\"1\"])\nError: Lexical error on line 1. Unrecognized text.\n1 x\n--^");
        const QString ll1 = generateLL1(definition);
        QCOMPARE(runner.scan(ll1, "12 3"), "([Num,\"12\"], [Num,\"3\"])");
        try {
            runner.scan(ll1, "x");
            QFAIL("no error");
        } catch (const Error &error) {
            QCOMPARE(error.text, "Error: Error: No matching Token for x");
        }
    }

    void run_data()
    {
        QTest::addColumn<QString>("body");
        QTest::addColumn<QString>("result"); ///< "!" marks an exception
        QTest::newRow("arguments") << "return input + '|' + argument;" << "in|arg";
        QTest::newRow("object") << "return {a: [1, 'x']};" << "{\"a\":[1,\"x\"]}";
        QTest::newRow("number") << "return 0.1 + 0.2;" << "0.30000000000000004";
        QTest::newRow("undefined") << "" << "undefined";
        QTest::newRow("null") << "return null;" << "null";
        QTest::newRow("trim") << "return '[' + $.trim(' \\u00a0x y\\n') + ']';" << "[x y]";
        QTest::newRow("base64") << "return btoa('\\u00ff\\u0000a') + atob('SGk=');" << "/wBhHi";
        QTest::newRow("btoa error") << "return btoa('\\u20ac');" << "!Error: InvalidCharacterError";
        QTest::newRow("btoa empty") << "return btoa('') + atob('');" << "";
        QTest::newRow("console") << "console.log('text', {a: 1}); return 1;" << "1";
        QTest::newRow("error") << "throw new Error('message');" << "!Error: message";
        QTest::newRow("string thrown") << "throw 'message';" << "!message";
        QTest::newRow("object thrown") << "throw {toString: function () { return 'custom'; }};" << "!custom";
        QTest::newRow("syntax") << "return (;" << "!SyntaxError";
        QTest::newRow("reference") << "return nothing;" << "!ReferenceError: nothing is not defined";
        QTest::newRow("global this") << "leak = 1; return window.leak + typeof document;" << "1object";
        QTest::newRow("isolated") << "return typeof leak;" << "undefined";
        QTest::newRow("recursion") << "function f(n) { return n ? 1 + f(n - 1) : 0; } return f(5000);" << "5000";
        QTest::newRow("endless recursion") << "function f() { return 1 + f(); } return f();" << "!RangeError";
        QTest::newRow("index read before") << "var i = 0, a = [], b = [7, 8]; a[i] = b[i++]; a[i] = '#' + (++i); a[0] += 1;"
                                              "a[i] = i; return JSON.stringify(a);" << "[8,\"#2\",2]";
        QTest::newRow("object read before") << "var p = {}, first = p; p.next = p = {v: 1}; p.next = p = {v: 2};"
                                               "return JSON.stringify(first);" << "{\"next\":{\"v\":1,\"next\":{\"v\":2}}}";
        // objects and libraries of the original page
        QTest::newRow("elements") << "var e = $('<div class=\"a\"><p id=\"q\">x &amp; y<br></p></div>'); $('body').append(e);"
                                     "$('#q').css('color', 'red').text('1<2'); return $('.a > p').length + $('body').html();"
                                  << "1<div class=\"a\"><p id=\"q\" style=\"color: red;\">1&lt;2</p></div>";
        QTest::newRow("selectors") << "document.body.innerHTML = '<ul><li class=\"x y\">1<li title=\"t\">2</ul><b>3</b>';"
                                      "return ['li', '.y.x', '[title=t]', 'ul b', 'b, .x'].map(function (s) {"
                                      "return document.querySelectorAll(s).length; }).join();" << "2,1,1,0,2";
        QTest::newRow("d3") << "var s = d3.select(document.createElement('div')).append('svg');"
                               "s.selectAll('circle').data([1, 2]).enter().append('circle').attr('r', function (d) { return d * 2; });"
                               "return s.node().outerHTML + d3.schemeBrBG.length + d3.schemeBrBG[3].length;"
                            << "<svg><circle r=\"2\"></circle><circle r=\"4\"></circle></svg>123"; // 12 and 3
        QTest::newRow("d3 projection") << "return d3.geoEquirectangular().scale(180 / Math.PI).translate([0, 0])([10, 20])"
                                          ".map(Math.round).join();" << "10,-20";
        QTest::newRow("jsPDF") << "var p = new jsPDF('p', 'pt', 'A4'); p.line(1, 2, 30, 40); p.text('Text', 20, 20);"
                                  "var o = p.output(); return o.slice(0, 8) + /1.000 839.890 m \\n30.000 801.890 l/.test(o) + /\\(Text\\) Tj/.test(o);"
                               << "%PDF-1.3truetrue";
        QTest::newRow("Pablo") << "return Pablo.circle({r: 3})[0].outerHTML;" << "<circle r=\"3\"></circle>";
        QTest::newRow("moment") << "return moment('2020-02-28').add(2, 'days').format('YYYY-MM-DD');" << "2020-03-01";
        QTest::newRow("md5") << "return md5('abc');" << "900150983cd24fb0d6963f7d28e17f72";
        QTest::newRow("own names") << "var d3 = 1; function md5() { return 2; } return d3 + md5();" << "3";
        QTest::newRow("pixels") << "var c = document.createElement('canvas'); c.width = 4; c.height = 3; var x = c.getContext('2d');"
                                   "x.fillStyle = '#f00'; x.fillRect(1, 1, 2, 1); var d = x.getImageData(0, 0, 4, 3);"
                                   "var e = x.createImageData(1, 1); e.data[2] = e.data[3] = 255; x.putImageData(e, 0, 0);"
                                   "return [d.width, d.height, d.data.length, d.data[20], d.data[23], d.data[0]]"
                                   ".concat(Array.from(x.getImageData(0, 0, 1, 1).data)).join();"
                                << "4,3,48,255,255,0,0,0,255,255";
        QTest::newRow("images") << "var c = document.createElement('canvas'); c.width = c.height = 2; c.getContext('2d').fillRect(0, 0, 1, 2);"
                                   "var i = new Image(); i.onload = function () { var d = document.createElement('canvas'),"
                                   "x = d.getContext('2d'); x.imageSmoothingEnabled = false; x.drawImage(i, 0, 0, 20, 20);"
                                   "alert([i.width, x.getImageData(5, 15, 1, 1).data[3], x.getImageData(15, 15, 1, 1).data[3]].join()); };"
                                   "i.src = c.toDataURL(); return i.width;" << "2";
        QTest::newRow("events") << "var r = [], e = $('<div><button>x</button></div>'); $('body').append(e);"
                                   "e.on('click', 'button', function () { r.push(this.localName); }); e.click(function () { r.push('div'); });"
                                   "e.find('button').click(); e.off('click'); e.find('button').click(); return r.join();"
                                << "button,div";
        QTest::newRow("jQuery UI") << "var s = $('<div>').slider({value: 3, max: 9}); s.slider('option', 'max', 8);"
                                      "return '' + s.slider('value') + s.slider('option', 'max') + s.draggable().hasClass('ui-draggable');"
                                   << "38true";
        QTest::newRow("nul") << "return 'a\\u0000b'.length;" << "3";
    }
    void run()
    {
        QFETCH(QString, body);
        QFETCH(QString, result);
        QString actual;
        try {
            actual = ScriptRunner().run(body, "in", "arg");
        } catch (const Error &error) {
            actual = '!' + error.text;
        }
        if (result.startsWith('!'))
            QVERIFY2(actual.startsWith(result), qPrintable(actual));
        else
            QCOMPARE(actual, result);
    }

    /// Loudest frequency (multiple of 10 Hz) in the tenth of a second starting at `time`, 0 if it is silent.
    static int pitch(const QByteArray &wav, double time)
    {
        const auto *samples = reinterpret_cast<const qint16 *>(wav.constData() + 44) + qsizetype(time * 44100);
        double best = 1e10;
        int result = 0;
        for (int frequency = 100; frequency < 1000; frequency += 10) {
            double a = 0, b = 0;
            for (int i = 0; i < 4410; ++i) {
                a += samples[i] * std::cos(2 * M_PI * frequency * i / 44100);
                b += samples[i] * std::sin(2 * M_PI * frequency * i / 44100);
            }
            if (a * a + b * b > best) {
                best = a * a + b * b;
                result = frequency;
            }
        }
        return result;
    }

    void sound()
    {
        ScriptRunner runner;
        QCOMPARE(runner.run("var i = new Instrument('square'); i.play('X:1\\nK:C\\nL:1/4\\nCDEF', function () { alert('end'); });"
                            "return 'ok';"), "ok");
        QCOMPARE(runner.alerts(), QStringList("end"));
        QVERIFY(runner.sound().startsWith("RIFF"));
        QCOMPARE(pitch(runner.sound(), 0.4), 260);
        QCOMPARE(pitch(runner.sound(), 0.9), 290);
        QCOMPARE(pitch(runner.sound(), 1.4), 330);
        QCOMPARE(pitch(runner.sound(), 1.9), 350);
        runner.run("Synth.createInstrument('piano').play('A', 4, 1); return 1;");
        QCOMPARE(pitch(runner.sound(), 0.1), 440);
        runner.run("var c = new AudioContext(), o = c.createOscillator(); o.frequency.value = 500; o.connect(c.destination);"
                   "o.start(0.5); o.stop(1); return 1;");
        QCOMPARE(pitch(runner.sound(), 0.2), 0);
        QCOMPARE(pitch(runner.sound(), 0.7), 500);
        runner.run("return 1;");
        QVERIFY(runner.sound().isEmpty());
    }

    void promises()
    {
        ScriptRunner runner;
        runner.run("Promise.resolve(1).then(function (v) { alert(v); return new Promise(function (ok) { setTimeout(ok, 5, 2); }); })"
                   ".then(function (v) { alert(v); }); $(function () { alert('ready'); }); return 1;");
        QCOMPARE(runner.alerts(), QStringList({"1", "ready", "2"}));
        runner.run("var n = 0; (function step() { if (++n < 500) return Promise.resolve().then(step); alert(n); })(); return 1;");
        QCOMPARE(runner.alerts(), QStringList("500"));
    }

    void outputs()
    {
        ScriptRunner runner;
        runner.run("saveAs(new Blob(['a\u00e4', new Uint8Array([0, 255])]), 'x.bin'); saveAs('data:text/plain,b%20c', 'y.txt');"
                   "var a = $('<a download=\"z.txt\">z</a>'); a.attr('href', URL.createObjectURL(new Blob(['z']))); a[0].click();"
                   "$('body').append('<button class=\"c\" data-clipboard-text=\"copied\">c</button>');"
                   "new Clipboard('.c').on('success', function (e) { alert(e.text); }); $('.c').click(); return 1;");
        QCOMPARE(runner.files().size(), 3);
        QCOMPARE(runner.files()[0].name, "x.bin");
        QCOMPARE(runner.files()[0].data, QByteArray("a\xc3\xa4\0\xff", 5));
        QCOMPARE(runner.files()[1].data, "b c");
        QCOMPARE(runner.files()[2].name, "z.txt");
        QCOMPARE(runner.files()[2].data, "z");
        QCOMPARE(runner.copiedText(), "copied");
        QCOMPARE(runner.alerts(), QStringList("copied"));
        runner.run("return 1;");
        QVERIFY(runner.files().isEmpty());
        QVERIFY(runner.copiedText().isNull());
    }

    void pictureOfHtml()
    {
        ScriptRunner runner;
        runner.run("var e = $('<div style=\"width: 200px\"><svg width=\"50\" height=\"40\"><rect width=\"50\" height=\"40\" fill=\"red\"/>"
                   "</svg><p>text</p></div>'); html2canvas(e).then(function (c) { saveAs(c.toDataURL(), 'p.png'); }); return 1;");
        QCOMPARE(runner.files().size(), 1);
        const QImage image = QImage::fromData(runner.files()[0].data);
        QCOMPARE(image.width(), 200);
        QVERIFY(image.height() > 50);
        QCOMPARE(image.pixelColor(20, 20), QColor(255, 0, 0));
        QCOMPARE(image.pixelColor(150, 20), QColor(255, 255, 255));
    }

    void network()
    {
        QTcpServer server; // answers with the request
        QStringList received;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [&received, socket, data = QByteArray()]() mutable {
                data += socket->readAll();
                const qsizetype end = data.indexOf("\r\n\r\n");
                if (end < 0 || (data.startsWith("POST") && data.size() == end + 4))
                    return;
                const QByteArray path = data.split(' ').value(1), body = data.mid(end + 4);
                received.append(path);
                if (path == "/slow")
                    return;
                const QByteArray answer = "{\"path\":\"" + path + "\",\"body\":\"" + body + "\"}";
                socket->write(QByteArray(path == "/missing" ? "HTTP/1.1 404 Not Found" : "HTTP/1.1 200 OK")
                              + (path == "/private" ? "" : "\r\nAccess-Control-Allow-Origin: *")
                              + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                              + QByteArray::number(answer.size()) + "\r\n\r\n" + answer);
                socket->disconnectFromHost();
            });
        });
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QString base = QStringLiteral("var base = 'http://127.0.0.1:%1';").arg(server.serverPort());
        // the server needs the event loop of this thread
        const auto run = [&](const QString &body, int limit = 10000) {
            QStringList alerts;
            const std::unique_ptr<QThread> thread(QThread::create([&] {
                ScriptRunner runner;
                runner.setTimeLimit(limit);
                try {
                    runner.run(base + body + QStringLiteral("return 1;"));
                    alerts = runner.alerts();
                } catch (const Error &error) {
                    alerts = QStringList(error.text);
                }
            }));
            QSignalSpy finished(thread.get(), &QThread::finished);
            thread->start();
            finished.wait(20000);
            thread->wait();
            return alerts;
        };
        QCOMPARE(run("$.get(base + '/a', {x: 'b c'}, function (d) { alert(d.path); });"), QStringList("/a?x=b+c"));
        QCOMPARE(run("$.ajax({url: base + '/p', type: 'POST', data: {x: 1}}).done(function (d) { alert(d.body); })"
                     ".always(function () { alert('always'); });"), QStringList({"x=1", "always"}));
        QCOMPARE(run("$.getJSON(base + '/missing').fail(function (x) { alert(x.status); });"), QStringList("404"));
        QCOMPARE(run("alert(JSON.parse($.ajax({url: base + '/sync', async: false, dataType: 'text'}).responseText).path);"),
                 QStringList("/sync"));
        QCOMPARE(run("fetch(base + '/f').then(function (r) { return r.json(); }).then(function (d) { alert(d.path); });"),
                 QStringList("/f"));
        QCOMPARE(run("var x = new XMLHttpRequest(); x.open('GET', base + '/x'); x.onload = function () { alert(x.status); }; x.send();"),
                 QStringList("200"));
        // no permission of the server, other schemes and requests a browser would ask for first
        QCOMPARE(run("$.get(base + '/private').fail(function (x) { alert(x.status + x.responseText); });"), QStringList("0"));
        QCOMPARE(run("$.get('file:///C:/Windows/win.ini').fail(function (x) { alert('failed'); });"), QStringList("failed"));
        received.clear();
        QCOMPARE(run("$.ajax(base + '/d', {type: 'DELETE'}).fail(function (x) { alert('failed'); });"), QStringList("failed"));
        QVERIFY(received.isEmpty());
        QElapsedTimer timer;
        timer.start();
        QVERIFY(run("$.get(base + '/slow');", 500).value(0).contains("stopped"));
        QVERIFY(timer.elapsed() < 5000);
    }

    void timers()
    {
        ScriptRunner runner;
        QCOMPARE(runner.run("setTimeout(function () { alert('second'); }, 20); setTimeout(function () { alert('first'); }, 10);"
                            "(function again() { setTimeout(again, 100); })(); return 'ok';"), "ok");
        QCOMPARE(runner.alerts(), QStringList({"first", "second"}));
    }

    void timeLimit_data()
    {
        QTest::addColumn<QString>("body");
        QTest::newRow("loop") << "while (true) {}";
        QTest::newRow("catch") << "while (true) { try { while (true) {} } catch (e) {} finally {} }";
        QTest::newRow("calls") << "function f() {} for (;;) f();";
    }
    void timeLimit()
    {
        QFETCH(QString, body);
        ScriptRunner runner;
        runner.setTimeLimit(300);
        QElapsedTimer timer;
        timer.start();
        QVERIFY_THROWS_EXCEPTION(Error, runner.run(body));
        QVERIFY(timer.elapsed() < 3000);
        QCOMPARE(runner.run("return 'alive';"), "alive");
    }

    // --- predefined compilers ---

    QJsonObject preset(const QString &part) const
    {
        for (const QJsonValue &test : m_cases)
            if (test["kind"] == "preset"
                && QJsonDocument(test["definition"].toObject()).toJson(QJsonDocument::Compact).contains(part.toUtf8()))
                return test["definition"].toObject();
        return {};
    }

    void tdlCompiler()
    {
        const QJsonObject definition = json(
            "{'globalCode':'var x = 1;','lex':{'rules':[{'expression':'a','name':'a'}]},'bnf':[{'name':'S','rhs':["
            "[[{'name':'S','type':'nt'},{'name':'S','type':'nt'}],''],[[{'name':'a','type':'t'}],'$$ = x;']]}]}");
        ScriptRunner runner;
        const QString compiler = generateLALR(preset("name\":\"TDL\"")).code;
        const QString text = QJsonDocument(definition).toJson(QJsonDocument::Compact);
        QCOMPARE(runner.parse(compiler, text), generateLALR(definition).code);
        const QJsonObject invalid = json("{'bnf':[{'name':'S','rhs':[[[],'(']]}],'lex':{'rules':[]}}");
        QVERIFY(runner.parse(compiler, QJsonDocument(invalid).toJson()).startsWith("ERROR"));
    }

    void postScriptCompiler()
    {
        ScriptRunner runner;
        const QString compiler = generateLALR(preset("temp_gc")).code;
        const QString program = "1 0 0 setrgbcolor newpath 50 50 moveto 150 50 lineto 150 150 lineto 50 150 lineto closepath fill\n"
                                "0 0 1 setrgbcolor 10 setlinewidth newpath 200 200 moveto 280 200 lineto stroke\n"
                                "0 1 0 setrgbcolor newpath 230 80 30 0 360 arcn fill";
        const QImage image = QImage::fromData(runner.parse(compiler, program).toLatin1());
        QCOMPARE(image.size(), QSize(300, 300));
        QCOMPARE(image.pixelColor(100, 100), QColor(255, 0, 0));
        QCOMPARE(image.pixelColor(240, 200), QColor(0, 0, 255));
        QCOMPARE(image.pixelColor(230, 80), QColor(0, 255, 0));
        QCOMPARE(image.pixelColor(270, 80).alpha(), 0);
        QCOMPARE(image.pixelColor(10, 10).alpha(), 0);
        QCOMPARE(runner.parse(generateLALR(preset("image/png")).code, QString::fromLatin1("\xff\x01")),
                 "<img src=\"data:image/png;base64,/wE=\"/>");
    }

    void schemeInterpreter()
    {
        ScriptRunner runner;
        const QString interpreter = generateLALR(preset("SchemeCode")).code + "\nreturn parser.parse(input);";
        QCOMPARE(runner.run(interpreter, "(define (f n) (if (= n 0) 1 (* n (f (- n 1))))) (f 10)"), "3628800");
        QCOMPARE(runner.run(interpreter, "(string-append input \"!\")", "hello"), "\"hello!\"");
    }
};

QTEST_MAIN(GeneratorTest)
#include "generatortest.moc"
