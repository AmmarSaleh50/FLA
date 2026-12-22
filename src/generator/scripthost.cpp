#include "scripthost.h"
#include "canvas.h"
#include "core/resources.h"
#include "jison.h"

#include <QCryptographicHash>
#include <QEventLoop>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJSEngine>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QRegularExpression>
#include <QTextDocument>
#include <QTimer>
#include <cmath>
#include <memory>

namespace flaci::generator {

/// Document, jQuery and the libraries of the web page. Most programs do not need them, so this is loaded on first use.
static const char *const PagePrelude = R"JS(
(function (host, global, shared) {
    'use strict';
    var define = shared.define, text = shared.text, lazily = shared.lazily;

    // --- document ---
    var dom = (0, eval)(host.library('dom'))(global,
        function (width, height) { return host.createContext(width, height); },
        function (address) { return host.loadImage(address); },
        function (action) { global.setTimeout(action, 0); });
    var document = dom.document;

    /// The part of jQuery that is useful without a page.
    function $(selector) {
        if (typeof selector === 'function') { // when the document is ready
            global.setTimeout(selector, 0);
            selector = document;
        }
        var found = selector === undefined || selector === null ? []
            : typeof selector !== 'string' ? (Array.isArray(selector) ? selector : [selector])
            : /^\s*</.test(selector) ? dom.parse(selector) : document.querySelectorAll(selector).slice();
        var list = Object.create($.fn);
        found.forEach(function (element, index) { list[index] = element; });
        list.length = found.length;
        return list;
    }
    function content(child) {
        return typeof child === 'string' ? dom.parse(child)
            : child && child.length !== undefined && !child.nodeType ? Array.prototype.slice.call(child) : [child];
    }
    function property(get, set) {
        return function (value) {
            if (value === undefined) return this[0] ? get(this[0]) : undefined;
            return this.each(function () { set(this, value); });
        };
    }
    $.fn = {
        get: function (index) { return index === undefined ? Array.prototype.slice.call(this) : this[index]; },
        each: function (action) {
            for (var i = 0; i < this.length; i++) if (action.call(this[i], i, this[i]) === false) break;
            return this;
        },
        append: function (child) {
            if (this[0]) content(child).forEach(function (node) { this[0].appendChild(node); }, this);
            return this;
        },
        appendTo: function (target) { $(target).append(this); return this; },
        remove: function () { return this.each(function () { this.remove(); }); },
        empty: function () { return this.each(function () { this.textContent = ''; }); },
        find: function (selector) {
            var all = [];
            this.each(function () { all = all.concat(this.querySelectorAll(selector)); });
            return $(all);
        },
        attr: function (name, value) {
            if (typeof name === 'object') {
                for (var key in name) this.attr(key, name[key]);
                return this;
            }
            if (value === undefined) return this[0] && this[0].hasAttribute(name) ? this[0].getAttribute(name) : undefined;
            return this.each(function () { this.setAttribute(name, value); });
        },
        css: function (name, value) {
            if (typeof name === 'object') {
                for (var key in name) this.css(key, name[key]);
                return this;
            }
            if (value === undefined) return this[0] ? this[0].style.getPropertyValue(name) : undefined;
            return this.each(function () { this.style.setProperty(name, typeof value === 'number' ? value + 'px' : value); });
        },
        addClass: function (name) { return this.each(function () { this.classList.add(name); }); },
        removeClass: function (name) { return this.each(function () { this.classList.remove(name); }); },
        html: property(function (e) { return e.innerHTML; }, function (e, value) { e.innerHTML = value; }),
        text: property(function (e) { return e.textContent; }, function (e, value) { e.textContent = value; }),
        val: property(function (e) { return e.value; }, function (e, value) { e.value = value; })
    };
    // --- more functions of the elements ---
    function gather(action) { // action returns one element or a list for each element
        return function (argument) {
            var all = [];
            this.each(function () {
                [].concat(action(this, argument) || []).forEach(function (e) { if (all.indexOf(e) < 0) all.push(e); });
            });
            return $(all);
        };
    }
    var more = {
        parent: gather(function (e) { return e.parentElement; }),
        children: gather(function (e, s) { return e.children.filter(function (c) { return !s || c.matches(s); }); }),
        closest: gather(function (e, s) { return e.closest(s); }),
        next: gather(function (e) { return e.nextElementSibling; }),
        prev: gather(function (e) { return e.previousElementSibling; }),
        filter: gather(function (e, s) { return (typeof s === 'function' ? s.call(e, 0, e) : e.matches(s)) ? e : null; }),
        clone: gather(function (e) { return e.cloneNode(true); }),
        eq: function (index) { return $(this[index < 0 ? this.length + index : index]); },
        first: function () { return this.eq(0); },
        last: function () { return this.eq(-1); },
        is: function (s) { return this.filter(s).length > 0; },
        hasClass: function (name) { return Array.prototype.some.call(this, function (e) { return e.classList.contains(name); }); },
        toggleClass: function (name) { return this.each(function () { this.classList.toggle(name); }); },
        removeAttr: function (name) { return this.each(function () { this.removeAttribute(name); }); },
        prop: function (name, value) {
            if (value === undefined) return this[0] && this[0][name];
            return this.each(function () { this[name] = value; });
        },
        data: function (name, value) {
            if (value !== undefined) return this.each(function () { (this._data = this._data || {})[name] = value; });
            if (!this[0]) return undefined;
            if (this[0]._data && this[0]._data[name] !== undefined) return this[0]._data[name];
            value = this[0].getAttribute('data-' + name);
            return value === null ? undefined : value;
        },
        show: function () { return this.css('display', ''); },
        hide: function () { return this.css('display', 'none'); },
        prepend: function (child) {
            if (this[0]) content(child).reverse().forEach(function (node) { this[0].insertBefore(node, this[0].firstChild); }, this);
            return this;
        },
        before: function (child) {
            if (this[0]) content(child).forEach(function (node) { this[0].parentNode.insertBefore(node, this[0]); }, this);
            return this;
        },
        after: function (child) {
            if (this[0]) content(child).reverse().forEach(function (node) {
                this[0].parentNode.insertBefore(node, this[0].nextSibling);
            }, this);
            return this;
        },
        on: function (types, selector, handler) {
            if (typeof selector === 'function') { handler = selector; selector = null; }
            return this.each(function () {
                var element = this;
                types.split(/\s+/).forEach(function (type) {
                    element.addEventListener(type.split('.')[0], selector ? function (event) {
                        var target = event.target.closest && event.target.closest(selector);
                        if (target) handler.call(target, event);
                    } : handler);
                });
            });
        },
        off: function (type, handler) { return this.each(function () { this.removeEventListener(type, handler); }); },
        trigger: function (type) {
            return this.each(function () {
                if (type === 'click') this.click();
                else this.dispatchEvent(new dom.classes.Event(type, {bubbles: true}));
            });
        }
    };
    Object.keys(more).forEach(function (name) { $.fn[name] = more[name]; });
    ['click', 'change', 'input', 'submit', 'keydown', 'keyup', 'mousedown', 'mouseup', 'mousemove'].forEach(function (type) {
        $.fn[type] = function (handler) { return handler ? this.on(type, handler) : this.trigger(type); };
    });

    // jQuery UI: the widgets keep their options, but nobody can operate them here
    $.ui = {version: '1.11.4'};
    ['accordion', 'autocomplete', 'button', 'buttonset', 'checkboxradio', 'controlgroup', 'datepicker', 'dialog', 'draggable',
     'droppable', 'menu', 'progressbar', 'resizable', 'selectable', 'selectmenu', 'slider', 'sortable', 'spinner', 'tabs',
     'tooltip'].forEach(function (name) {
        $.fn[name] = function (method, key, value) {
            var field = 'ui-' + name;
            if (typeof method !== 'string') return this.each(function () {
                $(this).data(field, $.extend({}, $(this).data(field) || {}, method)).addClass('ui-' + name);
            });
            var options = this.data(field) || {};
            if (method === 'option' && key === undefined) return options;
            if (method === 'option' && typeof key === 'object') return this[name](key);
            if (method === 'option' && value === undefined) return options[key];
            if (method === 'option') { options[key] = value; return this; }
            if (method === 'widget') return this;
            if (method === 'destroy') return this.data(field, {}).removeClass('ui-' + name);
            if (method === 'value' || method === 'values') {
                if (key === undefined) return options[method];
                options[method] = key;
            }
            return this;
        };
    });

    $.trim = function (value) {
        return value == null ? '' : String(value).replace(/^[\s\uFEFF\xA0]+|[\s\uFEFF\xA0]+$/g, '');
    };
    $.isArray = Array.isArray;
    $.isFunction = function (value) { return typeof value === 'function'; };
    $.parseJSON = JSON.parse;
    $.inArray = function (value, list) { return Array.prototype.indexOf.call(list, value); };
    $.each = function (list, action) {
        if (list && list.length !== undefined) {
            for (var i = 0; i < list.length; i++) if (action.call(list[i], i, list[i]) === false) break;
        } else {
            for (var key in list) if (action.call(list[key], key, list[key]) === false) break;
        }
        return list;
    };
    $.map = function (list, action) {
        var result = [];
        $.each(list, function (key, value) {
            var mapped = action(value, key);
            if (mapped !== null && mapped !== undefined) result = result.concat(mapped);
        });
        return result;
    };
    $.extend = function () {
        var deep = arguments[0] === true, target = arguments[deep ? 1 : 0] || {};
        for (var i = deep ? 2 : 1; i < arguments.length; i++)
            for (var key in arguments[i]) {
                var value = arguments[i][key];
                target[key] = deep && value && typeof value === 'object'
                    ? $.extend(true, Array.isArray(value) ? [] : {}, target[key], value) : value;
            }
        return target;
    };

    // The generator, used by the predefined TDL compiler.
    var Jison = {print: function () { host.log(text(arguments)); }};
    Jison.Generator = function(grammar) {
        var rules = grammar.bnf, copy = {actionInclude: grammar.actionInclude, lex: grammar.lex};
        copy.bnf = Object.keys(rules).map(function (name) { return [name, rules[name]]; });
        var result = host.generate(JSON.stringify(copy));
        if (result.error !== undefined) throw result.error;
        if (result.log) Jison.print(result.log);
        return {
            conflicts: result.conflicts,
            generate: function (options) {
                var head = 'var parser = (function(){', code = options && options.globalCode || '';
                return result.code.replace(head, function () { return head + code; });
            }
        };
    };

    define('document', document);
    for (var name in dom.classes) define(name, dom.classes[name]);
    define('Image', dom.Image);
    define('getComputedStyle', function (element) { return element.style; });
    define('ImageData', function ImageData(data, width, height) {
        if (typeof data === 'number') { height = width; width = data; data = new ArrayBuffer(4 * width * height); }
        this.data = data instanceof Uint8ClampedArray ? data : new Uint8ClampedArray(data);
        this.width = width;
        this.height = height === undefined ? this.data.length / 4 / width : height;
    });
    define('$', $);
    define('jQuery', $);
    define('Jison', Jison);
    function library(file, names, around) {
        lazily(names, around ? function () { return around(load); } : load);
        function load() {
            // the last lines return variables which are not properties of the window
            return new Function(host.library(file) + '\nreturn {' + names.map(function (name) {
                return name + ': typeof ' + name + ' === "undefined" ? undefined : ' + name;
            }).join(', ') + '};').call(global);
        }
    }
    library('d3.v6.min', ['d3'], function (load) {
        // d3 needs the gaps of sparse arrays, but the concat() of this engine fills them.
        var concat = Array.prototype.concat;
        Array.prototype.concat = function () {
            var gaps = [];
            for (var i = 0; i < this.length; i++) if (!(i in this)) gaps.push(i);
            var result = concat.apply(this, arguments);
            gaps.forEach(function (index) { delete result[index]; });
            return result;
        };
        try { return load(); } finally { Array.prototype.concat = concat; }
    });
    library('jspdf.min', ['jsPDF']);
    library('musical.min', ['Instrument', 'parseABCFile', 'musicaljs']);
    library('audiosynth', ['Synth', 'AudioSynth', 'AudioSynthInstrument']);
    library('pablo.min', ['Pablo']);
    library('moment.min', ['moment']);
    lazily(['AudioContext', 'webkitAudioContext', 'Audio', 'Blob', 'URL', 'webkitURL'], function () {
        return media();
    });
    function media() {
        if (!shared.audio) shared.audio = (0, eval)(host.library('webaudio'))(host, function () { return shared.now / 1000; });
        return shared.audio;
    }

    // --- network ---
    function network() {
        return (0, eval)(host.library('network'))(function (method, address, body, headers) {
            return host.request(method, address, body, headers);
        }, function (action) { global.setTimeout(action, 0); }, $);
    }
    lazily(['XMLHttpRequest', 'fetch'], network);
    ['ajax', 'get', 'post', 'getJSON', 'param'].forEach(function (name) {
        $[name] = function () { network(); return $[name].apply($, arguments); }; // replaced by network()
    });

    // --- files, clipboard and pictures of elements ---
    function saveAs(source, name) {
        var bytes = media().contentOf(source);
        name = String(name || source.name || 'download');
        if (bytes) host.saveFile(name, bytes);
        else host.saveAddress(name, String(source));
    }
    define('saveAs', saveAs);
    dom.hooks.download = saveAs;

    function Clipboard(target, options) {
        var self = this, handlers = {};
        options = options || {};
        this.on = function (type, handler) { (handlers[type] = handlers[type] || []).push(handler); return this; };
        this.destroy = function () { elements.forEach(function (e) { e.removeEventListener('click', copy); }); };
        function copy(event) {
            var trigger = event.currentTarget;
            var target = options.target ? options.target(trigger) : document.querySelector(trigger.getAttribute('data-clipboard-target') || 'none');
            var text = options.text ? options.text(trigger) : trigger.getAttribute('data-clipboard-text');
            if (text === null || text === undefined) text = target ? target.value || target.textContent : '';
            host.copyText(String(text));
            (handlers.success || []).forEach(function (handler) {
                handler.call(self, {action: 'copy', text: String(text), trigger: trigger, clearSelection: function () {}});
            });
        }
        var elements = typeof target === 'string' ? document.querySelectorAll(target)
            : target.length !== undefined ? Array.prototype.slice.call(target) : [target];
        elements.forEach(function (e) { e.addEventListener('click', copy); });
    }
    define('Clipboard', Clipboard);
    define('ClipboardJS', Clipboard);

    define('html2canvas', function (element, options) {
        element = element.nodeType ? element : element[0];
        options = options || {};
        var width = options.width || parseInt(element.style.width || element.getAttribute('width'), 10) || 800;
        var picture = host.renderHtml(element.outerHTML, width), canvas = document.createElement('canvas');
        canvas.width = picture.pixelWidth();
        canvas.height = picture.pixelHeight();
        canvas.getContext('2d').drawImage(picture, 0, 0);
        if (options.onrendered) options.onrendered(canvas);
        return Promise.resolve(canvas);
    });
})
)JS";

const char *const ScriptPrelude = R"JS(
(function (host, global) {
    'use strict';
    var timers = [], timerId = 0;

    function define(name, value) {
        Object.defineProperty(global, name, {value: value, writable: true, configurable: true, enumerable: false});
    }
    function text(parts) {
        return Array.prototype.map.call(parts, function (part) {
            return typeof part === 'object' && part !== null ? JSON.stringify(part) : String(part);
        }).join(' ');
    }
    function checked(result) {
        if (result === undefined) throw new Error('InvalidCharacterError');
        return result;
    }

    define('window', global);
    define('self', global);
    define('navigator', {userAgent: 'FLACI', language: 'de', languages: ['de', 'en'], platform: ''});
    define('location', {href: 'https://flaci.com/', protocol: 'https:', host: 'flaci.com', search: '', hash: ''});
    define('md5', function (value) { return host.md5(String(value)); });
    define('MD5', global.md5);
    define('alert', function (message) { host.alert(String(message)); });
    define('btoa', function (value) { return checked(host.btoa(String(value))); });
    define('atob', function (value) { return checked(host.atob(String(value))); });
    var print = function () { host.log(text(arguments)); };
    define('console', {log: print, info: print, warn: print, error: print, debug: print});

    var shared = {define: define, text: text, lazily: lazily, now: 0, audio: null};

    // Timers run in order of their delay after the script has returned.
    define('setTimeout', function (callback, delay) {
        timers.push({id: ++timerId, time: shared.now + Math.max(0, Number(delay) || 0), callback: callback,
                     parameters: Array.prototype.slice.call(arguments, 2)});
        return timerId;
    });
    define('clearTimeout', function (id) { timers = timers.filter(function (t) { return t.id !== id; }); });
    define('setInterval', function () { return ++timerId; });
    define('clearInterval', function () {});

    // Values are calculated when they are used for the first time.
    function lazily(names, load) {
        var assigned = {};
        names.forEach(function (name) {
            Object.defineProperty(global, name, {
                configurable: true, enumerable: false,
                get: function () {
                    var open = names.filter(function (other) { return !assigned[other]; }), values;
                    open.forEach(function (other) { define(other, undefined); });
                    values = load(assigned);
                    open.forEach(function (other) { if (values && values[other] !== undefined) define(other, values[other]); });
                    return global[name];
                },
                set: function (value) { assigned[name] = true; define(name, value); }
            });
        });
    }
    lazily(['document', '$', 'jQuery', 'Jison', 'Event', 'CustomEvent', 'MouseEvent', 'Node', 'Element', 'SVGElement',
            'HTMLElement', 'Document', 'HTMLDocument', 'NodeList', 'DOMParser', 'XMLSerializer', 'Image', 'ImageData',
            'getComputedStyle', 'd3', 'jsPDF', 'Instrument', 'parseABCFile', 'musicaljs', 'Synth', 'AudioSynth',
            'AudioSynthInstrument', 'Pablo', 'moment', 'AudioContext', 'webkitAudioContext', 'Audio', 'Blob', 'URL',
            'webkitURL', 'XMLHttpRequest', 'fetch', 'saveAs', 'Clipboard', 'ClipboardJS', 'html2canvas'], function (assigned) {
        // what the program has defined itself stays
        var own = Object.keys(assigned).map(function (name) { return [name, global[name]]; });
        (0, eval)(host.page())(host, global, shared);
        own.forEach(function (pair) { define(pair[0], pair[1]); });
    });

    lazily(['flaciParser', 'flaciLexer'], function () { return (0, eval)(host.fastRuntime())(host); });

    /// Time is virtual: it jumps to the next timer.
    function runTimers() {
        host.runReactions();
        for (var count = 0; timers.length && count < (shared.audio ? 100000 : 1000); count++) {
            timers.sort(function (a, b) { return a.time - b.time || a.id - b.id; });
            var timer = timers.shift();
            if (timer.time > 600000) break;
            shared.now = timer.time;
            try {
                if (typeof timer.callback === 'function') timer.callback.apply(global, timer.parameters);
            } catch (e) { host.log(String(e)); }
            host.runReactions();
        }
        if (shared.audio) shared.audio.finish();
    }

    function describe(value) {
        if (typeof value === 'object' && value !== null) value = JSON.stringify(value);
        return String(value);
    }
    function tokenText(tokens) {
        return '(' + tokens.map(function (t) { return '[' + t[0] + ',"' + t[1] + '"]'; }).join(', ') + ')';
    }

    /// Exceptions become [true, text].
    function guarded(action) {
        return function () {
            try {
                return [false, action.apply(null, arguments)];
            } catch (e) {
                return [true, String(e)];
            }
        };
    }

    return {
        run: guarded(function (body, input, argument) {
            var value = new Function('input', 'argument', host.prepared(body, false)).call({}, input, argument);
            runTimers();
            return describe(value);
        }),
        scan: guarded(function (code, input) {
            var parser = new Function(host.prepared(code, true) + '\nreturn parser;').call({}), tokens = [];
            if (typeof parser.lexer === 'function')
                return tokenText(parser.lexer(input).slice(0, -1)); // without EOF
            var lexer = parser.lexer.setInput(input);
            lexer.yy = parser.yy;
            try {
                while (true) {
                    var token = lexer.lex();
                    var name = parser.terminals_[typeof token === 'string' ? parser.symbols_[token] : token];
                    if (!name || name === 'EOF') return tokenText(tokens);
                    tokens.push([name, lexer.match]);
                }
            } catch (e) {
                return tokenText(tokens) + '\n' + e;
            }
        })
    };
})
)JS";

QVariant ScriptHost::btoa(const QString &text) const
{
    for (const QChar c : text)
        if (c.unicode() > 0xff)
            return {};
    return QString::fromLatin1(text.toLatin1().toBase64());
}

QString ScriptHost::md5(QString text) const
{
    // the original function changes the line ends as well
    const QByteArray data = text.replace(QLatin1String("\r\n"), QLatin1String("\n")).toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex());
}

QVariant ScriptHost::atob(const QString &text) const
{
    const auto result = QByteArray::fromBase64Encoding(QString(text).remove(QLatin1Char(' ')).toLatin1(),
                                                       QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    return result ? QVariant(QString::fromLatin1(*result)) : QVariant();
}

QString ScriptHost::repaired(QString code) const
{
    // Qt's engine reads a variable on the left of an assignment after the right side has been calculated, so
    // "a[i] = ++i" and "p.next = p = q" use its new value. An expression in place of the variable is read in time.
    static const QRegularExpression index(QStringLiteral(
        R"((?<=[\w$)\]])\[\s*([A-Za-z_$][\w$]*)\s*\](?=\s*(?:[-+*/%&|^]|<<|>>>?)?=(?![=>])[^;]{0,300}?)"
        R"((?:(?:\+\+|--)\s*\1(?![\w$])|(?<![\w$.])\1\s*(?:\+\+|--|(?:[-+*/%&|^]|<<|>>>?)?=(?![=>])))))"));
    static const QRegularExpression object(QStringLiteral(
        R"((^|[;{}(,=])(\s*)([A-Za-z_$][\w$]*)(?=\s*(?:\.\s*[A-Za-z_$][\w$]*|\[[^\[\]]{1,40}\])\s*=(?![=>])[^;{}]{0,300}?)"
        R"((?<![\w$.])\3\s*=(?![=>])))"));
    code.replace(index, QStringLiteral("[true&&\\1]"));
    return code.replace(object, QStringLiteral("\\1\\2(true&&\\3)"));
}

QString ScriptHost::library(const QString &name) const
{
    static QMutex mutex; // every program has its own thread
    static QHash<QString, QString> texts;
    const QMutexLocker lock(&mutex);
    QString &text = texts[name];
    if (text.isEmpty())
        text = repaired(QString::fromUtf8(readResource(QStringLiteral("js/%1.js").arg(name))));
    return text;
}

QString ScriptHost::page() const { return QString::fromUtf8(PagePrelude); }

QString ScriptHost::prepared(const QString &code, bool usesScanner)
{
    const auto add = [this](const NativeParser &parser) {
        m_parsers.append(parser);
        return int(m_parsers.size() - 1);
    };
    return repaired(withFastRuntime(code, usesScanner ? std::function<int(const NativeParser &)>() : add));
}

QString ScriptHost::fastRuntime() const { return QString::fromUtf8(FastRuntime); }

QString ScriptHost::firstCharacters(const QString &source) const { return generator::firstCharacters(source); }

QByteArray ScriptHost::plan(int parser, const QString &text) const { return m_parsers.at(parser).plan(text); }

static QByteArray dataFromAddress(const QString &address)
{
    const qsizetype comma = address.indexOf(QLatin1Char(','));
    if (!address.startsWith(QLatin1String("data:")) || comma < 0)
        return {};
    const QByteArray data = QByteArray::fromPercentEncoding(QStringView(address).mid(comma + 1).toUtf8());
    return address.left(comma).endsWith(QLatin1String(";base64")) ? QByteArray::fromBase64(data) : data;
}

void ScriptHost::saveAddress(const QString &name, const QString &address)
{
    if (address.startsWith(QLatin1String("data:")))
        saveFile(name, dataFromAddress(address));
    else
        log(QStringLiteral("saveAs: unsupported address ") + address.left(60));
}

QObject *ScriptHost::renderHtml(const QString &html, int width) const
{
    static const QRegularExpression drawing(QStringLiteral("<svg\\b.*?</svg>"), QRegularExpression::DotMatchesEverythingOption);
    QString content; // Qt shows drawings only as pictures
    qsizetype position = 0;
    for (auto it = drawing.globalMatch(html); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        QString svg = match.captured();
        if (!svg.contains(QLatin1String("xmlns=")))
            svg.insert(4, QStringLiteral(" xmlns=\"http://www.w3.org/2000/svg\""));
        content += QStringView(html).mid(position, match.capturedStart() - position);
        content += QStringLiteral("<img src=\"data:image/svg+xml;base64,%1\">").arg(QLatin1String(svg.toUtf8().toBase64()));
        position = match.capturedEnd();
    }
    content += QStringView(html).mid(position);
    QTextDocument document;
    document.setDocumentMargin(0);
    document.setHtml(content);
    document.setTextWidth(std::clamp(width, 1, 8192));
    QImage image(int(document.textWidth()), std::clamp(int(std::ceil(document.size().height())), 1, 8192),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    document.drawContents(&painter);
    painter.end();
    return new CanvasContext(image);
}

QVariantMap ScriptHost::request(const QString &method, const QString &address, const QString &body,
                                const QVariantMap &headers)
{
    const auto failed = [](const QString &text) { return QVariantMap{{QStringLiteral("error"), text}}; };
    static const QUrl page(QStringLiteral("https://flaci.com/"));
    const QUrl url = page.resolved(QUrl(address));
    if (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))
        return failed(QStringLiteral("unsupported address"));
    // browsers ask the server before they send anything else
    static const QStringList methods{QStringLiteral("GET"), QStringLiteral("HEAD"), QStringLiteral("POST")};
    static const QStringList simpleHeaders{QStringLiteral("accept"), QStringLiteral("accept-language"),
                                           QStringLiteral("content-language"), QStringLiteral("content-type")};
    static const QStringList simpleTypes{QStringLiteral("application/x-www-form-urlencoded"),
                                         QStringLiteral("multipart/form-data"), QStringLiteral("text/plain")};
    if (!methods.contains(method))
        return failed(QStringLiteral("only GET, HEAD and POST are supported"));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/plain;charset=UTF-8"));
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        const QString value = it.value().toString();
        if (!simpleHeaders.contains(it.key())
            || (it.key() == QLatin1String("content-type")
                && !simpleTypes.contains(value.section(QLatin1Char(';'), 0, 0).trimmed().toLower())))
            return failed(QStringLiteral("unsupported header ") + it.key());
        request.setRawHeader(it.key().toLatin1(), value.toUtf8());
    }
    const QByteArray origin = "https://flaci.com";
    request.setRawHeader("Origin", origin);
    const auto permitted = [&](const QNetworkReply &reply) {
        const QByteArray allowed = reply.rawHeader("Access-Control-Allow-Origin").trimmed();
        return allowed == "*" || allowed == origin;
    };

    QNetworkAccessManager manager;
    const std::unique_ptr<QNetworkReply> reply(method == QLatin1String("POST")  ? manager.post(request, body.toUtf8())
                                                   : method == QLatin1String("HEAD") ? manager.head(request)
                                                                                     : manager.get(request));
    QEventLoop loop;
    QTimer timer; // the time limit of scripts applies here as well
    QObject::connect(&timer, &QTimer::timeout, &loop, [this, &loop] {
        if (qjsEngine(this)->isInterrupted())
            loop.quit();
    });
    timer.start(50);
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (!reply->isFinished() || status == 0)
        return failed(reply->errorString());
    if (!permitted(*reply))
        return failed(QStringLiteral("the server does not permit access (CORS)"));
    QVariantMap received;
    for (const auto &[name, value] : reply->rawHeaderPairs())
        received.insert(QString::fromLatin1(name).toLower(), QString::fromUtf8(value));
    const QByteArray data = reply->readAll();
    return {{QStringLiteral("status"), status},
            {QStringLiteral("statusText"), reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString()},
            {QStringLiteral("headers"), received},
            {QStringLiteral("text"), QString::fromUtf8(data)},
            {QStringLiteral("data"), data}};
}

void ScriptHost::runReactions() const
{
    QEventLoop loop; // the engine posts them as events
    while (loop.processEvents()) {}
}

QObject *ScriptHost::loadImage(const QString &address) const
{
    const QImage image = QImage::fromData(dataFromAddress(address));
    return image.isNull() ? nullptr : new CanvasContext(image);
}

void ScriptHost::playAddress(double time, const QString &address, double volume)
{
    if (!m_audio.addFile(time, dataFromAddress(address), volume))
        log(QStringLiteral("Audio: unsupported source ") + address.left(60));
}

void ScriptHost::playFile(double time, const QByteArray &file, double volume)
{
    if (!m_audio.addFile(time, file, volume))
        log(QStringLiteral("Audio: unsupported format"));
}

void ScriptHost::setAudioGraph(const QString &nodes)
{
    m_audio.setGraph(QJsonDocument::fromJson(nodes.toUtf8()).array());
}

QObject *ScriptHost::createContext(int width, int height) const { return new CanvasContext(width, height); }

QVariantMap ScriptHost::generate(const QString &grammarJson) const
{
    const QJsonObject object = QJsonDocument::fromJson(grammarJson.toUtf8()).object();
    JisonGrammar grammar;
    grammar.actionInclude = object.value(QLatin1String("actionInclude")).toString();
    const QJsonObject lex = object.value(QLatin1String("lex")).toObject();
    for (const QJsonValue &name : lex.value(QLatin1String("tokennames")).toArray())
        grammar.tokenNames.append(name.toString());
    for (const QJsonValue &rule : lex.value(QLatin1String("rules")).toArray())
        grammar.lexRules.append({rule.toArray().at(0).toString(), rule.toArray().at(1).toString()});
    for (const QJsonValue &value : object.value(QLatin1String("bnf")).toArray()) {
        JisonGrammar::Rule rule{value.toArray().at(0).toString(), {}};
        for (const QJsonValue &alternative : value.toArray().at(1).toArray())
            rule.alternatives.append({alternative.toArray().at(0).toString(), alternative.toArray().at(1).toString()});
        // The predefined TDL compiler contains "return $1;" in a string, which Jison already replaced when
        // that compiler was generated. Without this repair its compilers always return "true".
        if (rule.name == QLatin1String("___#START#___") && !rule.alternatives.isEmpty())
            rule.alternatives.first().action = QStringLiteral("return $1;");
        grammar.rules.append(rule);
    }
    try {
        const Result result = generator::generate(grammar);
        return {{QStringLiteral("code"), result.code}, {QStringLiteral("conflicts"), result.conflicts},
                {QStringLiteral("log"), result.log}};
    } catch (const Error &error) {
        return {{QStringLiteral("error"), error.text}};
    }
}

} // namespace flaci::generator
