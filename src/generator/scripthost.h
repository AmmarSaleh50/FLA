// Native functions behind the browser objects offered to scripts.
#pragma once
#include "audio.h"
#include "generator.h"
#include "nativeparser.h"

#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QVariant>

namespace flaci::generator {

class ScriptHost : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE void log(const QString &text) { qInfo("%s", qUtf8Printable(text)); }
    Q_INVOKABLE void alert(const QString &text) { m_alerts.append(text); }
    // undefined if the text cannot be converted
    Q_INVOKABLE QVariant btoa(const QString &text) const;
    Q_INVOKABLE QString md5(QString text) const;
    Q_INVOKABLE QVariant atob(const QString &text) const;
    Q_INVOKABLE QObject *createContext(int width, int height) const;
    Q_INVOKABLE QString repaired(QString code) const; ///< works around an error of the JavaScript engine
    Q_INVOKABLE QString prepared(const QString &code, bool usesScanner); ///< program as it is run
    Q_INVOKABLE QString page() const;                        ///< the part of the prelude that is loaded on demand
    // see fastruntime.cpp
    Q_INVOKABLE QString fastRuntime() const;
    Q_INVOKABLE QString firstCharacters(const QString &source) const;
    Q_INVOKABLE QByteArray plan(int parser, const QString &text) const; ///< see NativeParser
    Q_INVOKABLE QString library(const QString &name) const; ///< text of a file in resources/js
    Q_INVOKABLE QObject *loadImage(const QString &address) const; ///< from a data URL, otherwise null
    // see resources/js/webaudio.js
    Q_INVOKABLE void saveFile(const QString &name, const QByteArray &data) { m_files.append({name, data}); }
    Q_INVOKABLE void saveAddress(const QString &name, const QString &address); ///< data URL
    Q_INVOKABLE void copyText(const QString &text) { m_copied = text.isNull() ? QStringLiteral("") : text; }
    /// Picture of the HTML text, laid out by Qt.
    Q_INVOKABLE QObject *renderHtml(const QString &html, int width) const;
    /// Waits for the answer: {status, statusText, headers, text, data} or {error}. Like in a browser only answers of
    /// servers which permit it can be read (CORS), so programs of others cannot spy on the local network.
    Q_INVOKABLE QVariantMap request(const QString &method, const QString &address, const QString &body,
                                    const QVariantMap &headers);
    Q_INVOKABLE void runReactions() const; ///< of promises
    Q_INVOKABLE int addSamples(const QByteArray &floats, double rate) { return m_audio.addSamples(floats, rate); }
    Q_INVOKABLE void playFile(double time, const QByteArray &file, double volume);
    Q_INVOKABLE void playAddress(double time, const QString &address, double volume);
    Q_INVOKABLE void setAudioGraph(const QString &nodes);
    /// Jison grammar with "bnf" as list of [name, alternatives] -> {code, conflicts, log} or {error}.
    Q_INVOKABLE QVariantMap generate(const QString &grammarJson) const;

    const QStringList &alerts() const { return m_alerts; }
    const AudioRecording &audio() const { return m_audio; }
    const QList<ScriptFile> &files() const { return m_files; }
    const QString &copiedText() const { return m_copied; }

private:
    QList<NativeParser> m_parsers;
    QStringList m_alerts;
    AudioRecording m_audio;
    QList<ScriptFile> m_files;
    QString m_copied;
};

extern const char *const ScriptPrelude; ///< defines window, document, $, Jison, … and `flaciCall`

} // namespace flaci::generator
