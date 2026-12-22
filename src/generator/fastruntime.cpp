// Replacements for the constant parts of Jison's parsers, used only while a program runs. They behave like the originals
// in jisonruntime.cpp, but need time proportional to the length of the input: the originals copy the rest of the input
// for every token. Generated code keeps the originals, because users see and save it.
#include "jison.h"
#include "nativeparser.h"

#include <QRegularExpression>

namespace flaci::generator {

namespace {

/// Parts of the code of a parser written by LalrGenerator::module().
struct GeneratedCode {
    QStringView head; ///< code of the user up to the parser object
    QStringView productions, parserActions, table, runtime, scannerActions, scannerRules;
    QStringView tail; ///< after the definition of `parser`

    static std::optional<GeneratedCode> find(const QString &code);
    /// The program calls parser.parse(), but does not use other parts of the parser or its scanner.
    bool isIndependent() const;
};

} // namespace

const char *const FastRuntime = R"JS(
(function (host) {

// This engine escapes slashes in `source` once more, even if they are escaped already.
function source(rule) { return rule.source.replace(/\\\//g, '/'); }

/// program: number of its part in C++, or -1
/// usesToken: the actions use the text or position of the last token
function parserFunction(program, usesToken) {
    return function parse(input) {
        var lexer = this.lexer, yy = this.yy, table = this.table, productions = this.productions_, names = this.symbols_,
            states = [0], values = [null], state = 0, row = table[0], symbol, preErrorSymbol = null, action, kind,
            production, length, r, yyval = {}, yytext = '', yylineno = 0, yyleng = 0, shifts = 0, reductions = 0,
            recovering = 0, expected, i = 0, p, plan = null;

        // The usual case: C++ has scanned and parsed everything and only the actions are left. If there is an error,
        // the scanner and parser of the program continue from there.
        if (program >= 0 && typeof input === 'string') {
            plan = host.plan(program, input);
            plan = plan.byteLength ? new Int32Array(plan) : null;
        }
        if (!plan) install(lexer).setInput(input);
        lexer.yy = yy;
        yy.lexer = lexer;
        var parseError = yy.parseError = typeof yy.parseError == 'function' ? yy.parseError : this.parseError;

        function next() {
            var symbol = lexer.lex() || 1;
            return typeof symbol === 'number' ? symbol : names[symbol];
        }
        function shifted(token) {
            if (token < 0) return;
            yytext = input.slice(plan[4*token+1], plan[4*token+2]);
            yyleng = yytext.length;
            yylineno = plan[4*token+3];
        }

        for (; plan; i += 4) {
            p = plan[i];
            if (p === 0) {
                values.push(input.slice(plan[i+1], plan[i+2]));
            } else if (p > 0) {
                length = plan[i+1];
                yyval.$ = values[values.length-length];
                if (usesToken) shifted(plan[i+2]);
                r = this.performAction.call(yyval, yytext, yyleng, yylineno, yy, p, values);
                if (r !== undefined) return r;
                if (length === 1) {
                    values[values.length-1] = yyval.$;
                } else {
                    values.length -= length;
                    values.push(yyval.$);
                }
            } else if (p === -2) {
                length = plan[i+1];
                yyval.$ = values[values.length-length+plan[i+2]-1];
                values.length -= length;
                values.push(yyval.$);
            } else if (p === -1) {
                return true;
            } else {
                shifted(plan[i+2]);
                states = Array.prototype.slice.call(plan, i+4, i+4+plan[i+3]);
                state = states[states.length-1];
                row = table[state];
                install(lexer).setInput(input);
                for (p = plan[i+1]; p > 0; p--) lexer.lex();
                plan = null;
            }
        }

        symbol = next();
        while (true) {
            action = row && row[symbol];
            if (action === undefined || !action.length || !action[0]) {
                if (!recovering) {
                    expected = [];
                    for (p in row) if (this.terminals_[p] && p > 2) expected.push("'"+this.terminals_[p]+"'");
                    parseError.call(this, 'Parse error on line '+(yylineno+1)+(lexer.showPosition
                            ? ":\n"+lexer.showPosition()+'\nExpecting '+expected.join(', ')
                            : ": Unexpected '"+this.terminals_[symbol]+"'"),
                        {text: lexer.match, token: this.terminals_[symbol] || symbol, line: lexer.yylineno, expected: expected});
                }
                if (recovering == 3) {
                    if (symbol == 1) throw 'Parsing halted.';
                    yyleng = lexer.yyleng;
                    yytext = lexer.yytext;
                    yylineno = lexer.yylineno;
                    symbol = next();
                }
                // back to a state with a rule for errors
                while (!row || row[2] === undefined) {
                    if (state == 0) throw 'Parsing halted.';
                    states.length--;
                    values.length--;
                    state = states[states.length-1];
                    row = table[state];
                }
                preErrorSymbol = symbol;
                symbol = 2;
                action = row[2];
                recovering = 3;
            }

            kind = action[0];
            if (kind === 2) { // reduce
                reductions++;
                p = action[1];
                production = productions[p];
                length = production[1];
                yyval.$ = values[values.length-length];
                r = this.performAction.call(yyval, yytext, yyleng, yylineno, yy, p, values);
                if (r !== undefined) return r;
                if (length) {
                    // tokens without a name make productions longer than their values
                    states.length = Math.max(states.length - length, 0);
                    values.length = Math.max(values.length - length, 0);
                }
                values.push(yyval.$);
                state = table[states[states.length-1]][production[0]];
                states.push(state);
                row = table[state];
            } else if (kind === 1) { // shift
                shifts++;
                state = action[1];
                states.push(state);
                row = table[state];
                values.push(lexer.yytext);
                if (!preErrorSymbol) {
                    yyleng = lexer.yyleng;
                    yytext = lexer.yytext;
                    yylineno = lexer.yylineno;
                    symbol = next();
                    if (recovering > 0) recovering--;
                } else {
                    symbol = preErrorSymbol;
                    preErrorSymbol = null;
                }
            } else if (kind === 3) { // accept
                this.reductionCount = reductions;
                this.shiftCount = shifts;
                return true;
            } else {
                throw new Error('Parse Error: multiple actions possible at state: '+state+', token: '+symbol);
            }
        }
    };
}

// Instead of cutting the input the scanner remembers its position. `_input` and `matches` are calculated on demand.
function newLexer() {
    return ({EOF:"",
parseError:function parseError(str, hash) {
        if (this.yy.parseError) {
            this.yy.parseError(str, hash);
        } else {
            throw new Error(str);
        }
    },
get _input() {
        return this._position && typeof this._source === 'string' ? this._source.slice(this._position) : this._source;
    },
set _input(input) { this._source = input instanceof String ? String(input) : input; this._position = 0; },
get matches() {
        var match = this._match;
        if (match && this._matchStart) {
            match.input = match.input.slice(this._matchStart);
            match.index = this._matchStart = 0;
        }
        return match;
    },
set matches(match) { this._match = match; this._matchStart = 0; },
_prepare: function () {
        var rules = this._rules = this.rules;
        this._all = [];
        this._sticky = [];
        this._first = [];
        this._candidates = [];
        for (var i = 0; i < rules.length; i++) {
            var first = rules[i].flags === '' ? host.firstCharacters(source(rules[i])) : '';
            this._all.push(i);
            this._first.push(first);
            this._sticky.push(first ? new RegExp(source(rules[i]).slice(1), 'y') : null);
        }
    },
_candidatesFor: function (code) {
        var first = this._first;
        return this._candidates[code] = this._all.filter(function (i) { return !first[i] || first[i].charCodeAt(code) === 49; });
    },
setInput:function (input) {
        this._rules = null;
        this._input = input;
        this._more = this._less = this.done = false;
        this.yylineno = this.yyleng = 0;
        this.yytext = this.matched = this.match = '';
        return this;
    },
input:function () {
        var ch = this._input[0];
        this.yytext+=ch;
        this.yyleng++;
        this.match+=ch;
        this.matched+=ch;
        var lines = ch.match(/\n/);
        if (lines) this.yylineno++;
        this._input = this._input.slice(1);
        return ch;
    },
unput:function (ch) {
        this._input = ch + this._input;
        return this;
    },
more:function () {
        this._more = true;
        return this;
    },
pastInput:function () {
        var past = this.matched.substr(0, this.matched.length - this.match.length);
        return (past.length > 20 ? '...':'') + past.substr(-20).replace(/\n/g, "");
    },
upcomingInput:function () {
        var next = this.match;
        if (next.length < 20) {
            next += this._input.substr(0, 20-next.length);
        }
        return (next.substr(0,20)+(next.length > 20 ? '...':'')).replace(/\n/g, "");
    },
showPosition:function () {
        var pre = this.pastInput();
        var c = new Array(pre.length + 1).join("-");
        return pre + this.upcomingInput() + "\n" + c+"^";
    },
next:function () {
        if (this.done) {
            return this.EOF;
        }
        if (this._rules !== this.rules || this._all.length !== this.rules.length) this._prepare();
        var source = this._source, start = this._position, plain = typeof source === 'string', code = 128;
        if (plain ? start >= source.length : !source) this.done = true;
        else if (plain) code = source.charCodeAt(start);

        if (!this._more) {
            this.yytext = '';
            this.match = '';
        }
        var candidates = code < 128 ? this._candidates[code] || this._candidatesFor(code) : this._all;
        for (var n = 0; n < candidates.length; n++) {
            var i = candidates[n], rule = plain ? this._sticky[i] : null, match;
            if (rule) {
                rule.lastIndex = start;
                match = rule.exec(source);
            } else {
                match = this._input.match(this.rules[i]);
            }
            if (match && (match[0] != "" || i == this.rules.length - 1)) {
                var text = match[0];
                if (text.indexOf('\n') >= 0) this.yylineno += text.match(/\n/g).length;
                this._match = match;
                this._matchStart = rule ? start : 0;
                if (this._more) {
                    this.yytext += text;
                    this.match += text;
                } else {
                    this.yytext = this.match = text;
                }
                this.yyleng = this.yytext.length;
                this._more = false;
                this._position = start + text.length;
                this.matched += text;
                return this.performAction.call(this, this.yy, this, i) || undefined;
            }
        }
        if (this._input == this.EOF) {
            return this.EOF;
        } else {
            this.parseError('Lexical error on line '+(this.yylineno+1)+'. Unrecognized text.\n'+this.showPosition(), 
                    {text: "", token: null, line: this.yylineno});
        }
    },
lex:function () {
        while (true) {
            var before = this._position, r = this.next();
            if (r !== undefined) return r;
            // an unknown character ignored by the user's parseError(): the original calls itself forever
            if (this._position === before && !this.done) throw new RangeError('Maximum call stack size exceeded.');
        }
    }});
}

/// Completes a scanner which was not expected to be used.
function install(lexer) {
    if (!lexer.lex) {
        var complete = newLexer();
        Object.getOwnPropertyNames(complete).forEach(function (name) {
            Object.defineProperty(lexer, name, Object.getOwnPropertyDescriptor(complete, name));
        });
    }
    return lexer;
}

return {flaciParser: parserFunction, flaciLexer: newLexer};
})
)JS";

std::optional<GeneratedCode> GeneratedCode::find(const QString &code)
{
    static const QString runtime = QString::fromUtf8(ParserRuntime) + QString::fromUtf8(LexerRuntime);
    const QStringView text(code);
    qsizetype at = code.indexOf(runtime);
    if (at < 0)
        return std::nullopt;
    GeneratedCode result;
    result.runtime = text.mid(at, runtime.size());

    // from the runtime towards the start …
    qsizetype end = at;
    const auto before = [&](QLatin1String start, QLatin1String after) {
        const qsizetype stop = end - after.size();
        const qsizetype from = stop < 0 || text.mid(stop, after.size()) != after ? -1 : text.left(stop).lastIndexOf(start);
        if (from < 0) {
            end = -1;
            return QStringView();
        }
        end = from;
        return text.mid(from + start.size(), stop - from - start.size());
    };
    result.table = before(QLatin1String("\n},\ntable: "), QLatin1String(",\n"));
    result.parserActions =
        before(QLatin1String("],\nperformAction: function anonymous(yytext,yyleng,yylineno,yy\n) {\n"), QLatin1String());
    result.productions = before(QLatin1String("},\nproductions_: "), QLatin1String());
    before(QLatin1String("\nvar parser = {trace: function trace () { },\nyy: {},\nsymbols_: {"), QLatin1String());
    if (end < 0)
        return std::nullopt;
    result.head = text.left(end);
    result.productions = text.mid(result.productions.data() - text.data(), result.productions.size() + 1); // with "]"

    // … and towards the end
    at += runtime.size();
    const auto after = [&](QLatin1String start, QLatin1String stop) {
        const qsizetype to = at < 0 || !text.mid(at).startsWith(start) ? -1 : text.indexOf(stop, at + start.size());
        const QStringView part = to < 0 ? QStringView() : text.mid(at + start.size(), to - at - start.size());
        at = to < 0 ? -1 : to;
        return part;
    };
    result.scannerActions =
        after(QLatin1String("lexer.performAction = function anonymous(yy,yy_\n) {\n"), QLatin1String("\n};\nlexer.rules = ["));
    const QLatin1String finish("];return lexer;})()\nparser.lexer = lexer;\nreturn parser;\n})();");
    result.scannerRules = after(QLatin1String("\n};\nlexer.rules = ["), finish);
    if (at < 0)
        return std::nullopt;
    result.tail = text.mid(at + finish.size());
    return result;
}

bool GeneratedCode::isIndependent() const
{
    static const QRegularExpression access(QStringLiteral("lexer|eval|Function|\\bparser\\b(?!\\s*\\.\\s*parse\\s*\\()"));
    static const QLatin1String start("/* Jison generated parser */\nvar parser = (function(){");
    const qsizetype at = head.indexOf(start);
    return at >= 0 && !head.left(at).contains(access) && !head.mid(at + start.size()).contains(QLatin1String("parser"))
        && !head.mid(at + start.size()).contains(access) && !parserActions.contains(QLatin1String("parser"))
        && !parserActions.contains(access) && !tail.contains(access);
}

QString withFastRuntime(const QString &code, const std::function<int(const NativeParser &)> &add)
{
    const std::optional<GeneratedCode> parts = GeneratedCode::find(code);
    if (!parts) // changed by hand or from another program: leave everything as it is
        return code;
    int number = -1;
    if (add && parts->isIndependent()) {
        if (const auto parser = NativeParser::create(parts->table, parts->productions, parts->parserActions,
                                                     parts->scannerActions, parts->scannerRules))
            number = add(*parser);
    }
    static const QRegularExpression position(QStringLiteral("yytext|yyleng|yylineno"));
    const qsizetype start = parts->runtime.data() - code.constData();
    QString result = code.left(start) + QLatin1String("parseError: function parseError (str, hash) {\n    throw new Error(str);\n},\nparse: flaciParser(")
        + QString::number(number) + (parts->parserActions.contains(position) || parts->parserActions.count(QLatin1String("arguments")) != 3
                                         ? QLatin1String(", true") : QLatin1String(", false"))
        + (number >= 0 ? QLatin1String(")};\nvar lexer = (function(){var lexer = {};\n")
                       : QLatin1String(")};\nvar lexer = (function(){var lexer = flaciLexer();\n"))
        + code.mid(start + parts->runtime.size());

    // parameters are faster than the object `arguments`
    static const QLatin1String slowHead("yy\n) {\nif(!this.$) this.$ = \"\";\n\nvar $$ = arguments[5],$0=arguments[5].length;\nswitch(arguments[4]) {\n");
    static const QLatin1String fastHead("yy,$flaci,$$\n) {\nif(!this.$) this.$ = \"\";\n\nvar $0=$$.length;\nswitch($flaci) {\n");
    const qsizetype actions = parts->parserActions.data() - code.constData() - QLatin1String("yy\n) {\n").size();
    if (QStringView(result).mid(actions).startsWith(slowHead))
        result.replace(actions, slowHead.size(), fastHead);
    return result;
}

/// "^(…)" without anything that looks at the text before the match.
static bool canStartAnywhere(QStringView source)
{
    if (!source.startsWith(QLatin1String("^(")))
        return false;
    int depth = 0;
    bool inSet = false;
    for (qsizetype i = 1; i < source.size(); ++i) {
        const QChar c = source[i];
        if (c == u'\\') {
            ++i;
            if (!inSet && i < source.size() && (source[i] == u'b' || source[i] == u'B'))
                return false;
        } else if (inSet) {
            inSet = c != u']';
        } else if (c == u'[') {
            inSet = true;
        } else if (c == u'^' || source.mid(i).startsWith(QLatin1String("(?<"))) {
            return false;
        } else if (c == u'(') {
            ++depth;
        } else if (c == u')' && --depth == 0) {
            return i == source.size() - 1;
        }
    }
    return false;
}

QString firstCharacters(const QString &source)
{
    if (!canStartAnywhere(source))
        return {};
    QString result(128, u'1');
    if (const std::optional<ScannerRule> rule = ScannerRule::compile(QStringView(source).mid(1)))
        for (size_t i = 0; i < 128; ++i)
            if (!rule->first()[i])
                result[qsizetype(i)] = u'0';
    return result;
}

} // namespace flaci::generator
