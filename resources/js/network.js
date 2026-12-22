// XMLHttpRequest, fetch and $.ajax. `request` waits for the answer; scripts get it later like in a browser.
(function (request, later, $) {
    'use strict';
    function XMLHttpRequest() {
        this.readyState = this.status = 0;
        this.statusText = this.responseText = this.responseType = '';
        this.response = null;
        this._sent = {};
        this._received = {};
        this._listeners = {};
    }
    XMLHttpRequest.prototype = {
        UNSENT: 0, OPENED: 1, HEADERS_RECEIVED: 2, LOADING: 3, DONE: 4,
        open: function (method, address, async) {
            this._method = String(method).toUpperCase();
            this._address = String(address);
            this._async = async !== false;
            this.readyState = 1;
        },
        setRequestHeader: function (name, value) { this._sent[String(name).toLowerCase()] = String(value); },
        overrideMimeType: function () {},
        addEventListener: function (type, listener) { (this._listeners[type] = this._listeners[type] || []).push(listener); },
        removeEventListener: function (type, listener) {
            this._listeners[type] = (this._listeners[type] || []).filter(function (l) { return l !== listener; });
        },
        getResponseHeader: function (name) {
            var value = this._received[String(name).toLowerCase()];
            return value === undefined ? null : value;
        },
        getAllResponseHeaders: function () {
            return Object.keys(this._received).map(function (name) { return name + ': ' + this._received[name] + '\r\n'; }, this).join('');
        },
        abort: function () { this._aborted = true; },
        send: function (body) {
            var self = this, answer = request(this._method, this._address, body === undefined || body === null ? '' : String(body), this._sent);
            function finish() {
                if (self._aborted) return;
                self.readyState = 4;
                if (!answer.error) {
                    self.status = answer.status;
                    self.statusText = answer.statusText;
                    self._received = answer.headers;
                    self.responseText = answer.text;
                    self.response = self.responseType === 'arraybuffer' ? answer.data : answer.text;
                    if (self.responseType === 'json') try { self.response = JSON.parse(answer.text); } catch (e) { self.response = null; }
                }
                if (self._async) ['readystatechange', answer.error ? 'error' : 'load', 'loadend'].forEach(function (type) {
                    var handlers = (self._listeners[type] || []).slice();
                    if (typeof self['on' + type] === 'function') handlers.unshift(self['on' + type]);
                    handlers.forEach(function (handler) { handler.call(self, {type: type, target: self}); });
                });
            }
            if (this._async) return later(finish);
            finish();
            if (answer.error) throw new Error('NetworkError: ' + answer.error);
        }
    };

    function fetch(address, options) {
        options = options || {};
        return new Promise(function (resolve, reject) {
            var x = new XMLHttpRequest();
            x.open(options.method || 'GET', address);
            for (var name in options.headers || {}) x.setRequestHeader(name, options.headers[name]);
            x.responseType = 'arraybuffer';
            x.onerror = function () { reject(new TypeError('Failed to fetch')); };
            x.onload = function () {
                resolve({ok: x.status >= 200 && x.status < 300, status: x.status, statusText: x.statusText, url: String(address),
                         headers: {get: function (name) { return x.getResponseHeader(name); }},
                         text: function () { return Promise.resolve(x.responseText); },
                         json: function () { return new Promise(function (done) { done(JSON.parse(x.responseText)); }); },
                         arrayBuffer: function () { return Promise.resolve(x.response); }});
            };
            x.send(options.body);
        });
    }

    $.param = function (data) {
        return Object.keys(data).map(function (key) {
            return [].concat(data[key]).map(function (value) {
                return encodeURIComponent(key + (Array.isArray(data[key]) ? '[]' : '')) + '=' + encodeURIComponent(value === null || value === undefined ? '' : value);
            }).join('&');
        }).join('&').replace(/%20/g, '+');
    };
    $.ajax = function (address, options) {
        if (typeof address === 'object') { options = address; address = options.url; }
        options = options || {};
        var x = new XMLHttpRequest(), method = String(options.type || options.method || 'GET').toUpperCase(), data = options.data;
        var state = null, handlers = [];
        if (data && typeof data === 'object' && options.processData !== false) data = $.param(data);
        if (data && method === 'GET') { address += (address.indexOf('?') < 0 ? '?' : '&') + data; data = undefined; }
        x.open(method, address, options.async);
        if (data) x.setRequestHeader('Content-Type', options.contentType || 'application/x-www-form-urlencoded; charset=UTF-8');
        for (var name in options.headers || {}) x.setRequestHeader(name, options.headers[name]);
        function settle(ok, parameters) {
            state = {ok: ok, parameters: parameters};
            handlers.forEach(function (handler) { handler(); });
        }
        function when(wanted) {
            return function (action) {
                function call() {
                    if (action && (wanted === null || wanted === state.ok)) action.apply(options.context || options, state.parameters);
                }
                if (state) call(); else handlers.push(call);
                return x;
            };
        }
        x.done = x.success = when(true);
        x.fail = when(false);
        x.always = when(null);
        x.then = function (done, failed) {
            return new Promise(function (resolve, reject) {
                x.done(function (value) { resolve(value); });
                x.fail(function () { reject(x); });
            }).then(done, failed);
        };
        x.done(options.success);
        x.fail(options.error);
        x.always(function () { if (options.complete) options.complete.call(options, x, state.ok ? 'success' : 'error'); });
        function finish() {
            if (x.status < 200 || x.status >= 300) return settle(false, [x, 'error', x.statusText]);
            var type = options.dataType || (/\bjson\b/.test(x.getResponseHeader('content-type')) ? 'json' : 'text');
            var value = x.responseText;
            if (type === 'json') try {
                value = x.responseJSON = JSON.parse(value);
            } catch (e) { return settle(false, [x, 'parsererror', e]); }
            settle(true, [value, 'success', x]);
        }
        x.onloadend = finish;
        try { x.send(data); } catch (e) { if (options.async !== false) throw e; }
        if (options.async === false) finish();
        return x;
    };
    function shortcut(type, dataType) {
        return function (address, data, success, wanted) {
            if (typeof data === 'function') { wanted = success; success = data; data = undefined; }
            return $.ajax({url: address, type: type, data: data, success: success, dataType: dataType || wanted});
        };
    }
    $.get = shortcut('GET');
    $.post = shortcut('POST');
    $.getJSON = shortcut('GET', 'json');
    return {XMLHttpRequest: XMLHttpRequest, fetch: fetch};
})
