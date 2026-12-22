// Data model of finite, pushdown and Turing automata (compatible with FLACI's JSON files).
#pragma once
#include "js.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QPointF>
#include <QString>
#include <QStringList>

namespace flaci {

enum class AutomatonType { DEA, NEA, MEALY, MOORE, DKA, NKA, TM };

QString typeName(AutomatonType type);
AutomatonType typeFromName(const QString &name);
inline bool isPushdown(AutomatonType t) { return t == AutomatonType::DKA || t == AutomatonType::NKA; }
inline bool isFinite(AutomatonType t) { return t == AutomatonType::DEA || t == AutomatonType::NEA; }

/// One label of a transition. The meaning of the fields depends on the shape:
///   Plain  "a"               read = a ("" is epsilon)
///   Mealy  ["a","x"]         read = a, write = x
///   Stack  ["$","a",["b"]]   top = $, read = a, push = [b]
///   Tape   ["a","b","R"]     read = a, write = b, move = R
struct Label {
    enum Shape { Plain, Mealy, Stack, Tape };

    Shape shape = Plain;
    QString read;
    QString write;
    QString top;
    QString move;
    QStringList push;

    static Label plain(const QString &read);
    static Label mealy(const QString &read, const QString &write);
    static Label stack(const QString &top, const QString &read, const QStringList &push);
    static Label tape(const QString &read, const QString &write, const QString &move);

    bool operator==(const Label &other) const = default;

    QJsonValue toJson() const;
    static Label fromJson(const QJsonValue &value);
    /// Text shown on the canvas: "a", "a / x", "($,a):ε" or "a:b,R".
    QString display() const;
};

struct Transition {
    int source = 0;
    int target = 0;
    double x = 0;
    double y = 0;
    QList<Label> labels;

    bool hasPlain(const QString &symbol) const;
    int indexOfPlain(const QString &symbol) const;
};

struct State {
    int id = 0;
    QString name;
    double x = 0;
    double y = 0;
    bool final = false;
    bool start = false;
    double radius = 30;
    QString output; ///< Moore machines only
    QList<Transition> transitions;
};

struct Automaton {
    QStringList alphabet;
    QStringList stackAlphabet;
    QList<State> states;
    QStringList simulationInput;
    QList<QStringList> lastInputs;
    QMap<QString, int> acceptCache; ///< word joined with "°" -> 1 accepted / -1 rejected
    bool allowPartial = false;

    State *stateById(int id);
    const State *stateById(int id) const;
    State *startState();
    const State *startState() const;
    int maxId() const;

    QJsonObject toJson() const;
    static Automaton fromJson(const QJsonObject &object);
    QString toJsonString() const;
    static Automaton fromJsonString(const QString &text);
};

} // namespace flaci
