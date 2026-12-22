// A small document object model for scripts which build HTML or SVG, e.g. with d3 or Pablo.
// Nothing is displayed; scripts return the text of their elements.
(function (global, createCanvasContext, loadImage, later) {
    'use strict';
    var SVG = 'http://www.w3.org/2000/svg', HTML = 'http://www.w3.org/1999/xhtml';
    var VOID = /^(area|base|br|col|embed|hr|img|input|link|meta|source|track|wbr)$/i;

    function escapeText(text) {
        return String(text).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
    }
    function unescapeText(text) {
        var names = {amp: '&', lt: '<', gt: '>', quot: '"', apos: "'", nbsp: '\u00a0'};
        return text.replace(/&(#x[0-9a-f]+|#\d+|\w+);/gi, function (all, name) {
            if (name.charAt(0) !== '#') return names.hasOwnProperty(name) ? names[name] : all;
            return String.fromCodePoint(/^#x/i.test(name) ? parseInt(name.slice(2), 16) : parseInt(name.slice(1), 10));
        });
    }
    function getter(prototype, name, get, set) {
        Object.defineProperty(prototype, name, {get: get, set: set, configurable: true, enumerable: true});
    }

    var hooks = {download: function () {}};

    function Event(type, options) {
        this.type = type;
        this.bubbles = !!(options && options.bubbles);
        this.detail = options && options.detail;
        this.defaultPrevented = this.stopped = false;
    }
    Event.prototype.preventDefault = function () { this.defaultPrevented = true; };
    Event.prototype.stopPropagation = Event.prototype.stopImmediatePropagation = function () { this.stopped = true; };
    Event.prototype.initEvent = Event.prototype.initCustomEvent = function (type, bubbles, cancelable, detail) {
        Event.call(this, type, {bubbles: bubbles, detail: detail});
    };

    // --- nodes ---
    function Node() {}
    function init(node, type, name) {
        node.nodeType = type;
        node.nodeName = name;
        node.parentNode = null;
        node.childNodes = [];
        node.ownerDocument = document;
    }
    Node.prototype = {
        ELEMENT_NODE: 1, TEXT_NODE: 3,
        insertBefore: function (child, before) {
            if (child.nodeType === 11) {
                child.childNodes.slice().forEach(function (c) { this.insertBefore(c, before); }, this);
                return child;
            }
            if (child === before) return child;
            if (child.parentNode) child.parentNode.removeChild(child);
            var index = before ? this.childNodes.indexOf(before) : this.childNodes.length;
            if (index < 0) throw new Error('NotFoundError');
            this.childNodes.splice(index, 0, child);
            child.parentNode = this;
            return child;
        },
        appendChild: function (child) { return this.insertBefore(child, null); },
        removeChild: function (child) {
            var index = this.childNodes.indexOf(child);
            if (index < 0) throw new Error('NotFoundError');
            this.childNodes.splice(index, 1);
            child.parentNode = null;
            return child;
        },
        replaceChild: function (child, old) {
            this.insertBefore(child, old);
            return this.removeChild(old);
        },
        remove: function () { if (this.parentNode) this.parentNode.removeChild(this); },
        hasChildNodes: function () { return this.childNodes.length > 0; },
        contains: function (other) {
            for (; other; other = other.parentNode) if (other === this) return true;
            return false;
        },
        compareDocumentPosition: function (other) {
            if (other === this) return 0;
            if (this.contains(other)) return 20;
            if (other.contains(this)) return 10;
            var own = this, ancestors = [];
            for (var n = this; n; n = n.parentNode) ancestors.push(n);
            for (n = other; n.parentNode && ancestors.indexOf(n.parentNode) < 0;) n = n.parentNode;
            if (!n.parentNode) return 1;
            while (own.parentNode !== n.parentNode) own = own.parentNode;
            var siblings = n.parentNode.childNodes;
            return siblings.indexOf(own) < siblings.indexOf(n) ? 4 : 2;
        },
        cloneNode: function (deep) {
            var copy;
            if (this.nodeType === 3) return document.createTextNode(this.data);
            if (this.nodeType === 11) copy = document.createDocumentFragment();
            else {
                copy = document.createElementNS(this.namespaceURI, this.localName);
                for (var name in this._attributes) copy.setAttribute(name, this._attributes[name]);
                copy.setAttribute('style', this.getAttribute('style') || '');
            }
            if (deep) this.childNodes.forEach(function (child) { copy.appendChild(child.cloneNode(true)); });
            return copy;
        },
        addEventListener: function (type, listener) {
            if (!this._listeners) this._listeners = {};
            var list = this._listeners[type] = this._listeners[type] || [];
            if (list.indexOf(listener) < 0) list.push(listener);
        },
        removeEventListener: function (type, listener) {
            if (this._listeners && this._listeners[type])
                this._listeners[type] = this._listeners[type].filter(function (l) { return listener && l !== listener; });
        },
        dispatchEvent: function (event) {
            event.target = this;
            for (var n = this; n && !event.stopped; n = event.bubbles ? n.parentNode : null) {
                event.currentTarget = n;
                var list = (n._listeners && n._listeners[event.type] || []).slice();
                if (typeof n['on' + event.type] === 'function') list.unshift(n['on' + event.type]);
                list.forEach(function (listener) {
                    var result = (listener.handleEvent || listener).call(listener.handleEvent ? listener : n, event);
                    if (result === false) event.preventDefault();
                });
            }
            var link = event.type === 'click' && !event.defaultPrevented && this.closest && this.closest('a[download]');
            if (link) hooks.download(link.href, link.getAttribute('download'));
            return !event.defaultPrevented;
        },
        getElementsByTagName: function (name) { return this.querySelectorAll(name); },
        getElementsByClassName: function (name) { return this.querySelectorAll('.' + name.trim().split(/\s+/).join('.')); },
        querySelector: function (selector) { return this.querySelectorAll(selector)[0] || null; },
        querySelectorAll: function (selector) {
            var found = [], accept = compile(selector);
            (function visit(node) {
                node.childNodes.forEach(function (child) {
                    if (child.nodeType !== 1) return;
                    if (accept(child)) found.push(child);
                    visit(child);
                });
            })(this);
            found.item = function (index) { return found[index] || null; };
            return found;
        }
    };
    getter(Node.prototype, 'firstChild', function () { return this.childNodes[0] || null; });
    getter(Node.prototype, 'lastChild', function () { return this.childNodes[this.childNodes.length - 1] || null; });
    getter(Node.prototype, 'children', function () {
        return this.childNodes.filter(function (child) { return child.nodeType === 1; });
    });
    getter(Node.prototype, 'firstElementChild', function () { return this.children[0] || null; });
    function sibling(step, elements) {
        return function () {
            var siblings = this.parentNode ? this.parentNode[elements ? 'children' : 'childNodes'] : [];
            var index = siblings.indexOf(this);
            return index < 0 ? null : siblings[index + step] || null;
        };
    }
    getter(Node.prototype, 'nextSibling', sibling(1));
    getter(Node.prototype, 'previousSibling', sibling(-1));
    getter(Node.prototype, 'nextElementSibling', sibling(1, true));
    getter(Node.prototype, 'previousElementSibling', sibling(-1, true));
    getter(Node.prototype, 'parentElement', function () {
        return this.parentNode && this.parentNode.nodeType === 1 ? this.parentNode : null;
    });
    getter(Node.prototype, 'textContent', function () {
        return this.nodeType === 3 ? this.data
            : this.childNodes.map(function (child) { return child.textContent; }).join('');
    }, function (text) {
        if (this.nodeType === 3) { this.data = String(text); return; }
        while (this.firstChild) this.removeChild(this.firstChild);
        if (text !== null && text !== undefined && text !== '') this.appendChild(document.createTextNode(text));
    });

    // --- elements ---
    function Style() {}
    function dashed(name) { return name === 'cssFloat' ? 'float' : name.replace(/[A-Z]/g, function (c) { return '-' + c.toLowerCase(); }); }
    function camel(name) { return name.replace(/-([a-z])/g, function (all, c) { return c.toUpperCase(); }); }
    function hidden(prototype, functions) {
        for (var name in functions)
            Object.defineProperty(prototype, name, {value: functions[name], enumerable: false, writable: true});
    }
    hidden(Style.prototype, {
        setProperty: function (name, value) {
            if (value === null || value === '') delete this[camel(name)];
            else this[camel(name)] = String(value);
        },
        getPropertyValue: function (name) { var v = this[camel(name)]; return v === undefined ? '' : String(v); },
        removeProperty: function (name) { delete this[camel(name)]; }
    });
    // Not in the prototype: there this engine rejects setters which add properties to the object in strict mode.
    var cssText = {enumerable: false, get: function () {
        return Object.keys(this).filter(function (name) { return this[name] !== '' && this[name] !== null; }, this)
            .map(function (name) { return dashed(name) + ': ' + this[name] + ';'; }, this).join(' ');
    }, set: function (text) {
        Object.keys(this).forEach(function (name) { delete this[name]; }, this);
        String(text).split(';').forEach(function (part) {
            var colon = part.indexOf(':');
            if (colon > 0) this.setProperty(part.slice(0, colon).trim(), part.slice(colon + 1).trim());
        }, this);
    }};

    function Element() {}
    Element.prototype = Object.create(Node.prototype);
    function initElement(element, namespace, name) {
        var html = namespace === HTML;
        init(element, 1, html ? name.toUpperCase() : name);
        element.localName = html ? name.toLowerCase() : name;
        element.tagName = element.nodeName;
        element.namespaceURI = namespace;
        element._attributes = {};
        element.style = Object.defineProperty(new Style(), 'cssText', cssText);
    }
    hidden(Element.prototype, {
        setAttribute: function (name, value) {
            name = String(name);
            if (name === 'style') this.style.cssText = value;
            else this._attributes[name] = String(value);
        },
        getAttribute: function (name) {
            if (name === 'style') return this.style.cssText || null;
            return this._attributes.hasOwnProperty(name) ? this._attributes[name] : null;
        },
        hasAttribute: function (name) { return this.getAttribute(name) !== null; },
        removeAttribute: function (name) { if (name === 'style') this.style.cssText = ''; else delete this._attributes[name]; },
        setAttributeNS: function (space, name, value) { this.setAttribute(name, value); },
        getAttributeNS: function (space, name) {
            var value = this.getAttribute(name);
            return value === null ? this.getAttribute('xlink:' + name) : value;
        },
        removeAttributeNS: function (space, name) { this.removeAttribute(name); },
        matches: function (selector) { return compile(selector)(this); },
        closest: function (selector) {
            for (var n = this; n && n.nodeType === 1; n = n.parentNode) if (n.matches(selector)) return n;
            return null;
        },
        // nothing is laid out
        getBoundingClientRect: function () { return {left: 0, top: 0, right: 0, bottom: 0, x: 0, y: 0, width: 0, height: 0}; },
        getBBox: function () { return {x: 0, y: 0, width: 0, height: 0}; },
        focus: function () {}, blur: function () {},
        click: function () { this.dispatchEvent(new Event('click', {bubbles: true})); },
        insertAdjacentHTML: function (position, html) {
            var parts = parse(html, this), self = this;
            var inside = position === 'beforeend' || position === 'afterbegin', parent = inside ? this : this.parentNode;
            var before = position === 'beforebegin' ? this : position === 'afterbegin' ? this.firstChild
                : position === 'afterend' ? self.nextSibling : null;
            parts.forEach(function (part) { parent.insertBefore(part, before); });
        }
    });
    getter(Element.prototype, 'attributes', function () {
        var self = this;
        return Object.keys(this._attributes).map(function (name) { return {name: name, value: self._attributes[name]}; });
    });
    [['id'], ['className', 'class'], ['href'], ['src'], ['type'], ['value'], ['title'], ['name'], ['alt'],
     ['width'], ['height']].forEach(function (entry) {
        var attribute = entry[1] || entry[0];
        getter(Element.prototype, entry[0], function () { return this.getAttribute(attribute) || ''; },
               function (value) { this.setAttribute(attribute, value); });
    });
    getter(Element.prototype, 'classList', function () {
        var element = this;
        function names() { return element.className.split(/\s+/).filter(Boolean); }
        return {
            contains: function (name) { return names().indexOf(name) >= 0; },
            add: function () {
                var all = names();
                Array.prototype.forEach.call(arguments, function (name) { if (all.indexOf(name) < 0) all.push(name); });
                element.className = all.join(' ');
            },
            remove: function () {
                var gone = Array.prototype.slice.call(arguments);
                element.className = names().filter(function (name) { return gone.indexOf(name) < 0; }).join(' ');
            },
            toggle: function (name) { if (this.contains(name)) this.remove(name); else this.add(name); }
        };
    });
    getter(Element.prototype, 'innerHTML', function () { return this.childNodes.map(serialize).join(''); },
           function (html) {
               while (this.firstChild) this.removeChild(this.firstChild);
               parse(html, this).forEach(function (node) { this.appendChild(node); }, this);
           });
    getter(Element.prototype, 'outerHTML', function () { return serialize(this); });
    getter(Element.prototype, 'innerText', function () { return this.textContent; },
           function (text) { this.textContent = text; });

    function SVGElement() {}
    function HTMLElement() {}
    [SVGElement, HTMLElement].forEach(function (type) { type.prototype = Object.create(Element.prototype); });
    getter(SVGElement.prototype, 'ownerSVGElement', function () {
        for (var n = this.parentNode; n && n.namespaceURI === SVG; n = n.parentNode) if (n.localName === 'svg') return n;
        return null;
    });
    hidden(SVGElement.prototype, {
        createSVGRect: function () { return {x: 0, y: 0, width: 0, height: 0}; },
        getComputedTextLength: function () { return 0; }
    });

    function serialize(node) {
        if (node.nodeType === 3)
            return node.parentNode && /^(script|style)$/.test(node.parentNode.localName) ? node.data : escapeText(node.data);
        if (node.nodeType !== 1) return node.childNodes.map(serialize).join('');
        var text = '<' + node.localName, style = node.style.cssText;
        for (var name in node._attributes)
            text += ' ' + name + '="' + escapeText(node._attributes[name]).replace(/"/g, '&quot;') + '"';
        if (style) text += ' style="' + escapeText(style).replace(/"/g, '&quot;') + '"';
        if (node.namespaceURI === HTML && VOID.test(node.localName)) return text + '>';
        return text + '>' + node.childNodes.map(serialize).join('') + '</' + node.localName + '>';
    }

    /// Nodes for a piece of HTML. Unknown end tags are ignored, missing ones are added.
    function parse(html, context) {
        var root = document.createDocumentFragment(), open = [root], match;
        var spaces = [context && context.namespaceURI !== HTML && context.namespaceURI || HTML];
        var token = /<!--[\s\S]*?-->|<!\w[^>]*>|<\/([\w:-]+)\s*>|<([a-zA-Z][\w:-]*)((?:\s+[^\s=>\/]+(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^\s>]+))?)*)\s*(\/?)>|[^<]+|</g;
        html = String(html);
        while ((match = token.exec(html))) {
            var parent = open[open.length - 1];
            if (match[1]) {
                for (var i = open.length - 1; i > 0; i--)
                    if (open[i].localName.toLowerCase() === match[1].toLowerCase()) { open.length = spaces.length = i; break; }
            } else if (match[2]) {
                var space = /^svg$/i.test(match[2]) ? SVG : spaces[spaces.length - 1];
                var element = document.createElementNS(space, match[2]);
                var attribute = /([^\s=>\/]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g, part;
                while ((part = attribute.exec(match[3])))
                    element.setAttribute(part[1], unescapeText(part[2] || part[3] || part[4] || ''));
                parent.appendChild(element);
                if (/^(script|style)$/i.test(match[2]) && !match[4]) {
                    var rest = html.slice(token.lastIndex), end = rest.search(new RegExp('</' + match[2], 'i'));
                    if (end < 0) end = rest.length;
                    if (end) element.appendChild(document.createTextNode(rest.slice(0, end)));
                    token.lastIndex += end;
                }
                if (!match[4] && !(space === HTML && VOID.test(match[2]))) { open.push(element); spaces.push(space); }
            } else if (match[0].slice(0, 2) !== '<!') {
                parent.appendChild(document.createTextNode(unescapeText(match[0])));
            }
        }
        return root.childNodes.slice();
    }

    // --- selectors: tag, #id, .class, [name], [name=value], descendants, ">" and "," ---
    function compile(selector) {
        var choices = String(selector).split(',').map(function (choice) {
            var steps = choice.replace(/\s*>\s*/g, ' > ').trim().split(/\s+/);
            return steps.map(function (step) { return step === '>' ? step : simple(step); });
        });
        function matches(steps, last, node) {
            if (!steps[last](node)) return false;
            if (last === 0) return true;
            var direct = steps[last - 1] === '>', next = last - (direct ? 2 : 1);
            for (var n = node.parentNode; n && n.nodeType === 1; n = n.parentNode) {
                if (matches(steps, next, n)) return true;
                if (direct) return false;
            }
            return false;
        }
        return function (node) {
            return choices.some(function (steps) { return matches(steps, steps.length - 1, node); });
        };
    }
    function simple(step) {
        var tests = [], pattern = /([#.]?)((?:[\w-]|[^\x00-\x7f]|\\.)+)|\*|\[([\w:-]+)(?:=["']?([^"'\]]*)["']?)?\]/g, match, end = 0;
        while ((match = pattern.exec(step)) && match.index === end) {
            end = pattern.lastIndex;
            (function (kind, name, attribute, value) {
                if (attribute !== undefined) tests.push(function (n) {
                    return value === undefined ? n.hasAttribute(attribute) : n.getAttribute(attribute) === value;
                });
                else if (kind === '#') tests.push(function (n) { return n.id === name; });
                else if (kind === '.') tests.push(function (n) { return n.classList.contains(name); });
                else if (name) tests.push(function (n) { return n.localName.toLowerCase() === name.toLowerCase(); });
            })(match[1], match[2], match[3], match[4]);
        }
        if (end !== step.length || !step) throw new Error("SyntaxError: '" + step + "' is not a valid selector");
        return function (node) { return tests.every(function (test) { return test(node); }); };
    }

    // --- canvas and pictures ---
    function initCanvas(canvas) {
        var size = {width: 300, height: 150}, context = null;
        ['width', 'height'].forEach(function (side) {
            Object.defineProperty(canvas, side, {enumerable: true, get: function () { return size[side]; },
                set: function (value) {
                    size[side] = Math.max(0, Math.floor(Number(value)) || 0);
                    canvas._attributes[side] = String(size[side]);
                    if (context) context.resize(size.width, size.height);
                }});
        });
        canvas.getContext = function (type) {
            if (type !== '2d') return null;
            if (!context) {
                context = createCanvasContext(size.width, size.height);
                context.canvas = canvas;
            }
            return context;
        };
        canvas.toDataURL = function () { return this.getContext('2d').toDataURL(); };
    }
    function initImage(image) {
        var size = {width: 0, height: 0};
        ['width', 'height'].forEach(function (side) {
            Object.defineProperty(image, side, {enumerable: true, get: function () { return size[side]; },
                set: function (value) { size[side] = Number(value) || 0; image._attributes[side] = String(value); }});
        });
        image.complete = false;
        Object.defineProperty(image, 'src', {enumerable: true, get: function () { return image.getAttribute('src') || ''; },
            set: function (address) {
                image._attributes.src = String(address);
                var picture = loadImage(String(address));
                if (picture) {
                    image.getContext = function () { return picture; };
                    image.naturalWidth = size.width = picture.pixelWidth();
                    image.naturalHeight = size.height = picture.pixelHeight();
                    image.complete = true;
                }
                later(function () {
                    var handler = picture ? image.onload : image.onerror;
                    if (typeof handler === 'function') handler.call(image, {type: picture ? 'load' : 'error', target: image});
                });
            }});
    }

    // --- document ---
    var document = new Node();
    init(document, 9, '#document');
    document.ownerDocument = null;
    document.createElementNS = function (namespace, name) {
        var html = namespace === HTML || !namespace;
        var element = html ? new HTMLElement() : namespace === SVG ? new SVGElement() : new Element();
        name = String(name).replace(/^svg:/, '');
        initElement(element, namespace || HTML, name);
        if (html && element.localName === 'canvas') initCanvas(element);
        if (html && element.localName === 'img') initImage(element);
        return element;
    };
    document.createElement = function (name) { return document.createElementNS(HTML, name); };
    document.createTextNode = function (text) {
        var node = new Node();
        init(node, 3, '#text');
        node.data = String(text);
        return node;
    };
    document.createDocumentFragment = function () {
        var node = new Node();
        init(node, 11, '#document-fragment');
        return node;
    };
    document.createEvent = function () { return new Event(''); };
    document.importNode = function (node, deep) { return node.cloneNode(deep); };
    document.getElementById = function (id) {
        var found = null;
        (function visit(node) {
            node.childNodes.forEach(function (child) {
                if (found || child.nodeType !== 1) return;
                if (child.id === String(id)) found = child;
                else visit(child);
            });
        })(document);
        return found;
    };
    document.documentElement = document.appendChild(document.createElement('html'));
    document.head = document.documentElement.appendChild(document.createElement('head'));
    document.body = document.documentElement.appendChild(document.createElement('body'));
    document.defaultView = global;
    document.implementation = {createHTMLDocument: function () { return document; }, hasFeature: function () { return true; }};
    document.readyState = 'complete';
    document.cookie = '';

    function Document() {}
    Document.prototype = Node.prototype;
    function DOMParser() {}
    DOMParser.prototype.parseFromString = function (text) {
        var result = document.createDocumentFragment();
        parse(String(text).replace(/^\s*<\?[^>]*\?>\s*/, '')).forEach(function (node) { result.appendChild(node); });
        getter(result, 'documentElement', function () { return result.firstElementChild; });
        return result;
    };
    function XMLSerializer() {}
    XMLSerializer.prototype.serializeToString = function (node) {
        var text = serialize(node);
        if (node.namespaceURI === SVG && !node.hasAttribute('xmlns')) text = text.replace(/^<[^\s>]+/, '$& xmlns="' + SVG + '"');
        return text;
    };

    return {
        document: document, parse: parse, hooks: hooks,
        classes: {Event: Event, CustomEvent: Event, MouseEvent: Event, Node: Node, Element: Element, SVGElement: SVGElement, HTMLElement: HTMLElement, Document: Document,
                  HTMLDocument: Document, NodeList: function NodeList() {}, DOMParser: DOMParser, XMLSerializer: XMLSerializer},
        Image: function (width, height) {
            var image = document.createElement('img');
            if (width !== undefined) image.width = width;
            if (height !== undefined) image.height = height;
            return image;
        }
    };
})
