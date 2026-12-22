// The part of a generated parser that does not depend on the user's actions, calculated in C++.
#pragma once
#include "core/scanner.h"

#include <QByteArray>
#include <QString>
#include <memory>
#include <optional>

namespace flaci::generator {

class NativeParser {
public:
    /// The parts are texts of the generated code: "[…]" of the parser table and the productions, the bodies of the
    /// functions for parser and scanner actions and the list of the scanner rules "/…/,/…/". Nothing if one of them
    /// contains something that is not known here.
    static std::optional<NativeParser> create(QStringView table, QStringView productions, QStringView parserActions,
                                              QStringView scannerActions, QStringView scannerRules);

    /// What the program has to do for the text, as groups of four 32 bit integers:
    ///   Shift, start, end, line        the text of a token becomes the next value
    ///   production, length, shift, 0   calls the action; `shift` is the index of the last group of a token or -1
    ///   Copy, length, index, 0         the values are replaced by one of them (action "$$ = $n;")
    ///   Accept, 0, 0, 0
    ///   Problem, tokens, shift, count  unexpected token after this number of tokens; the states follow
    /// Empty if the program has to do everything itself.
    QByteArray plan(const QString &text) const;

    enum Step { Shift = 0, Accept = -1, Copy = -2, Problem = -3 };

private:
    struct Data;
    std::shared_ptr<const Data> d;
};

} // namespace flaci::generator
