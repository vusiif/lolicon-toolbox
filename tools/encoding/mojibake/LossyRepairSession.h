#pragma once
#include "LossyGbkRecovery.h"
#include <QStringList>
#include <vector>

namespace mojibake {
// The tools of an AI that repairs lossy GBK text step by step, shaped like the
// ones coding agents use: read a paragraph, search for words, replace a quoted
// piece. The model never computes bytes: every write is checked here against
// the damage of its paragraph, and certain characters cannot change.
// Results are plain English for the model, not interface text.
class LossyRepairSession {
public:
    static constexpr char16_t PartialMark = 0x25c7;  // ◇: one byte survived
    static constexpr char16_t LostMark = LossyGbkRecovery::UnknownMark;
    explicit LossyRepairSession(LossyRecovery local);
    [[nodiscard]] bool valid() const { return m_valid; }
    // Non-empty paragraphs, numbered from 1.
    [[nodiscard]] int paragraphs() const { return static_cast<int>(m_paragraphs.size()); }
    [[nodiscard]] QString display(int paragraph) const;
    // Text index where the paragraph starts.
    [[nodiscard]] qsizetype paragraphBegin(int paragraph) const { return m_paragraphs[paragraph - 1].begin; }
    // Paragraphs first..last: current text, the raw damaged text and what is left.
    [[nodiscard]] QString read(int first, int last) const;
    // Words and characters that fit the blanks of quote, each accepted by edit().
    [[nodiscard]] QString search(int paragraph, const QString& quote) const;
    struct Edit { bool ok = false; int accepted = 0, rejected = 0; QString message; };
    // Replace oldText, which must occur once, by newText of the same length.
    // Characters that fit are kept; the others stay as they were.
    Edit edit(int paragraph, const QString& oldText, const QString& newText);
    // Text indexes the model has not filled.
    [[nodiscard]] QList<qsizetype> blanks() const;
    // Replace every blank and fill by text, which has the length of text(), as
    // far as it fits; returns how many characters did not.
    int adopt(const QString& text);
    [[nodiscard]] int remainingPartial() const;
    [[nodiscard]] int remainingLost() const;
    // The whole text: blanks hold the local guess where a byte survived, else □.
    [[nodiscard]] const QString& text() const { return m_recovery.text; }
    // The recovery with the current text and bytes. Its evidence is the original one.
    [[nodiscard]] const LossyRecovery& recovery() const { return m_recovery; }
    // The current bytes still reproduce the damaged text.
    [[nodiscard]] bool consistent() const;
private:
    struct Paragraph { qsizetype begin = 0, end = 0, byteBegin = 0, byteEnd = 0; };
    using Fill = std::vector<char16_t>;  // per character of a paragraph; 0 is blank
    [[nodiscard]] bool certain(qsizetype index) const;
    [[nodiscard]] Fill current(const Paragraph&) const;
    // Bytes of a paragraph or window with these fills that reproduce its damage, empty if there are none.
    [[nodiscard]] QByteArray solve(const Paragraph&, const Fill&) const;
    // The same for a small window around characters [from, to) of the paragraph; bytes start at byteBegin.
    [[nodiscard]] QByteArray solveWindow(const Paragraph&, qsizetype from, qsizetype to, const Fill&, qsizetype& byteBegin) const;
    [[nodiscard]] QString locate(int paragraph, const QString& quote, qsizetype& at) const;  // an error, or empty
    [[nodiscard]] QString left(const Paragraph&) const;
    void store(const Paragraph&, const Fill&);
    LossyRecovery m_recovery;
    QString m_fills;  // the model's characters by text index; U+0000 where there is none
    std::vector<Paragraph> m_paragraphs;
    bool m_valid = false;
};
// One recovery from several independent ones of the same damaged text: each
// character that lacks a byte is the one most of them chose, the earlier on a
// tie. Where no byte survived, at least VotesForLost must agree, else it is □:
// a lone guess was right for only 13% of such characters. The choice is checked
// against the damage; a contradicting one is dropped. Recoveries of another
// length are aligned first. attempts must not be empty; one alone is returned
// as it is.
constexpr int VotesForLost = 2;
// Lost characters with this many votes are marked Agreed: 88% of them were
// right, against 48% with two votes.
constexpr int VotesForAgreed = 3;
LossyRecovery combineAttempts(const std::vector<LossyRecovery>& attempts);
}