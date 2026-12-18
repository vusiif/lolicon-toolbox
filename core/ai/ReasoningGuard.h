#pragma once
#include <QHash>
#include <QString>
#include <algorithm>

namespace ai {
// Conservative evidence of degeneration, not a token budget or proof of an
// infinite loop. Checks exact repeated long lines, repeated full clauses
// (preserving digits so numbered iteration never trips), and periodic
// multi-line block cycles inside the rolling window.
class ReasoningGuard {
public:
    static constexpr qsizetype Window = 16384, Minimum = 8192, CheckStep = 1024;
    static constexpr int MinimumCopies = 12;
    static constexpr int MinimumClauseCopies = 10;
    static constexpr qsizetype BlockSize = 96, BlockStep = 32;
    static constexpr int MinimumBlockCopies = 6;
    bool append(const QString& delta) {
        m_total += delta.size(); m_tail += delta;
        if (m_tail.size() > Window + CheckStep) m_tail.remove(0, m_tail.size() - Window);
        if (m_repeated || m_total < Minimum || m_total < m_nextCheck) return m_repeated;
        m_nextCheck = m_total + CheckStep;
        const auto window = tail();
        if (hasRepeatedLines(window) || hasRepeatedClauses(window) || hasPeriodicBlocks(window))
            m_repeated = true;
        return m_repeated;
    }
    QString tail() const { return m_tail.right(Window); }
    void reset() { m_tail.clear(); m_total = m_nextCheck = 0; m_repeated = false; }
private:
    static bool hasRepeatedLines(const QString& window) {
        const auto lines = window.split('\n');
        QHash<QString, int> copies;
        qsizetype redundant = 0;
        int maximum = 0;
        // Edge lines may have been cut by the rolling window or network frame.
        for (qsizetype i = 1; i + 1 < lines.size(); ++i) {
            const auto line = lines[i].trimmed();
            if (line.size() < 48 || line.size() > 1024) continue;
            const int count = ++copies[line];
            if (count > 1) redundant += line.size();
            maximum = std::max(maximum, count);
        }
        return maximum >= MinimumCopies && redundant >= 1024 && redundant * 5 >= window.size();
    }
    static bool isClauseBreak(const QChar c) {
        switch (c.unicode()) {
        case '\n': case '.': case '!': case '?': case ';':
        case 0x3002: case 0xff01: case 0xff1f: case 0xff1b: // 。！？；
            return true;
        default:
            return false;
        }
    }
    static bool hasRepeatedClauses(const QString& window) {
        QHash<QString, int> copies;
        qsizetype redundant = 0;
        int maximum = 0;
        qsizetype start = 0;
        bool seenFirstBreak = false;
        for (qsizetype i = 0; i < window.size(); ++i) {
            if (!isClauseBreak(window[i])) continue;
            if (seenFirstBreak) {
                const auto clause = window.mid(start, i - start).trimmed();
                if (clause.size() >= 24 && clause.size() <= 512) {
                    const int count = ++copies[clause];
                    if (count > 1) redundant += clause.size();
                    maximum = std::max(maximum, count);
                }
            }
            seenFirstBreak = true;
            start = i + 1;
        }
        return maximum >= MinimumClauseCopies && redundant >= 2048 && redundant * 10 >= window.size() * 3;
    }
    static bool hasPeriodicBlocks(const QString& window) {
        if (window.size() < BlockSize * MinimumBlockCopies) return false;
        QHash<QStringView, int> copies;
        const QStringView view(window);
        qsizetype redundant = 0;
        int maximum = 0;
        for (qsizetype pos = 0; pos + BlockSize <= view.size(); pos += BlockStep) {
            const QStringView block = view.mid(pos, BlockSize);
            if (!block.contains(u'\n')) continue;
            const int count = ++copies[block];
            if (count > 1) redundant += BlockStep;
            maximum = std::max(maximum, count);
        }
        return maximum >= MinimumBlockCopies && redundant >= 3072 && redundant * 100 >= window.size() * 35;
    }
    QString m_tail;
    qsizetype m_total = 0, m_nextCheck = 0;
    bool m_repeated = false;
};
}
