// Records what a script plays with the Web Audio API or with Audio elements. The sound is calculated after the script
// has finished, see generator/audio.h. `clock` returns the virtual time in seconds.
(function (host, clock) {
    'use strict';
    var nodes = [];

    function bytesOf(part) {
        if (part instanceof Blob) return part.bytes;
        if (part instanceof ArrayBuffer) return new Uint8Array(part);
        if (part && part.buffer instanceof ArrayBuffer) return new Uint8Array(part.buffer, part.byteOffset, part.byteLength);
        var text = unescape(encodeURIComponent(String(part))), bytes = new Uint8Array(text.length);
        for (var i = 0; i < text.length; i++) bytes[i] = text.charCodeAt(i);
        return bytes;
    }

    // --- files ---
    var blobs = {}, blobCount = 0;
    function Blob(parts, options) {
        var all = Array.prototype.map.call(parts || [], bytesOf), size = 0, position = 0;
        all.forEach(function (bytes) { size += bytes.length; });
        this.bytes = new Uint8Array(size);
        all.forEach(function (bytes) { this.bytes.set(bytes, position); position += bytes.length; }, this);
        this.size = size;
        this.type = options && options.type || '';
    }
    var URL = {
        createObjectURL: function (blob) { var url = 'blob:' + ++blobCount; blobs[url] = blob; return url; },
        revokeObjectURL: function (url) { delete blobs[url]; }
    };
    function Audio(source) {
        this.src = source || '';
        this.volume = 1;
        this.currentTime = 0;
        this.paused = true;
    }
    Audio.prototype.play = function () {
        var blob = blobs[this.src];
        this.paused = false;
        if (blob) host.playFile(clock(), blob.bytes.buffer, this.volume);
        else host.playAddress(clock(), String(this.src), this.volume);
        return {then: function (done) { if (done) done(); return this; }, catch: function () { return this; }};
    };
    Audio.prototype.load = Audio.prototype.pause = Audio.prototype.addEventListener = function () {};

    // --- nodes ---
    function Param(value) {
        this._value = value;
        this.defaultValue = value;
        this.events = [];
    }
    function schedule(type) {
        return function (value, time, constant) {
            this.events.push({type: type, value: Number(value), time: Number(time) || 0, constant: constant || 0});
            return this;
        };
    }
    Param.prototype.setValueAtTime = schedule('set');
    Param.prototype.linearRampToValueAtTime = schedule('linear');
    Param.prototype.exponentialRampToValueAtTime = schedule('exponential');
    Param.prototype.setTargetAtTime = schedule('target');
    Param.prototype.cancelScheduledValues = function (time) {
        this.events = this.events.filter(function (event) { return event.time < time; });
        return this;
    };
    Object.defineProperty(Param.prototype, 'value', {
        get: function () { return this._value; },
        set: function (value) {
            this._value = Number(value);
            this.events.push({type: 'set', value: this._value, time: clock(), constant: 0});
        }
    });
    Param.prototype.toJSON = function () { return {initial: this.defaultValue, events: this.events}; };

    function node(context, kind, properties) {
        var self = {context: context, kind: kind, id: nodes.length, connections: []};
        for (var name in properties) self[name] = properties[name];
        self.connect = function (target) {
            if (target instanceof Param) return undefined; // modulation of parameters is not supported
            self.connections.push({to: target.id, from: clock(), until: null});
            return target;
        };
        self.disconnect = function (target) {
            self.connections.forEach(function (connection) {
                if (connection.until === null && (!target || connection.to === target.id)) connection.until = clock();
            });
        };
        nodes.push(self);
        return self;
    }
    function source(context, kind, properties) {
        var self = node(context, kind, properties);
        self.startTime = self.stopTime = null;
        self.start = self.noteOn = function (time) { self.startTime = Math.max(time || 0, clock()); };
        self.stop = self.noteOff = function (time) { self.stopTime = Math.max(time || 0, clock()); };
        self.addEventListener = function () {};
        return self;
    }

    function AudioContext() {
        this.sampleRate = 44100;
        this.state = 'running';
        this.destination = node(this, 'destination', {});
        this.listener = {};
    }
    AudioContext.prototype = {
        get currentTime() { return clock(); },
        createGain: function () { return node(this, 'gain', {gain: new Param(1)}); },
        createBiquadFilter: function () {
            return node(this, 'filter', {type: 'lowpass', frequency: new Param(350), Q: new Param(1), gain: new Param(0)});
        },
        createDynamicsCompressor: function () {
            return node(this, 'compressor', {threshold: new Param(-24), knee: new Param(30), ratio: new Param(12),
                                             attack: new Param(0.003), release: new Param(0.25)});
        },
        createAnalyser: function () { return node(this, 'analyser', {}); },
        createOscillator: function () {
            var self = source(this, 'oscillator', {type: 'sine', frequency: new Param(440), detune: new Param(0)});
            self.setPeriodicWave = function (wave) { self.wave = wave; };
            return self;
        },
        createPeriodicWave: function (real, imag) {
            return {real: Array.prototype.slice.call(real), imag: Array.prototype.slice.call(imag)};
        },
        createBuffer: function (channels, length, rate) {
            var data = [];
            for (var i = 0; i < channels; i++) data.push(new Float32Array(length));
            return {length: length, sampleRate: rate, duration: length / rate, numberOfChannels: channels,
                    getChannelData: function (channel) { return data[channel]; }};
        },
        createBufferSource: function () {
            return source(this, 'buffer', {buffer: null, loop: false, playbackRate: new Param(1)});
        },
        resume: function () {}, suspend: function () {}, close: function () {}
    };

    /// Passes the recording to the host.
    function finish() {
        var samples = [];
        host.setAudioGraph(JSON.stringify(nodes.map(function (n) {
            var result = {};
            for (var name in n) {
                if (name === 'context' || name === 'buffer' || typeof n[name] === 'function') continue;
                result[name] = n[name];
            }
            if (n.buffer && n.startTime !== null) {
                var known = samples.filter(function (entry) { return entry.buffer === n.buffer; })[0];
                if (!known) {
                    known = {buffer: n.buffer, id: host.addSamples(n.buffer.getChannelData(0).buffer, n.buffer.sampleRate)};
                    samples.push(known);
                }
                result.samples = known.id;
            }
            return result;
        })));
    }
    /// ArrayBuffer with the content of a Blob or its address, otherwise null.
    function contentOf(source) {
        var blob = source instanceof Blob ? source : blobs[source];
        return blob ? blob.bytes.buffer : null;
    }
    return {contentOf: contentOf, AudioContext: AudioContext, webkitAudioContext: AudioContext, Audio: Audio, Blob: Blob, URL: URL,
            webkitURL: URL, finish: finish};
})
