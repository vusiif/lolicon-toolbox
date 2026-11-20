#pragma once
#include <QHash>
#include <QString>
#include <algorithm>

namespace ai {
// Conservative evidence of degeneration, not a token budget or proof of an
// infinite loop. Only exact repeated long lines before the answer are checked.
class ReasoningGuard {
public:
    static constexpr qsizetype Window = 16384, Minimum = 8192, CheckStep = 1024;
    static constexpr int MinimumCopies = 12;
    bool append(const QString& delta) {
        m_total += delta.size(); m_tail += delta;
        if (m_tail.size() > Window + CheckStep) m_tail.remove(0, m_tail.size() - Window);
        if (m_repeated || m_total < Minimum || m_total < m_nextCheck) return m_repeated;
        m_nextCheck = m_total + CheckStep;
        const auto window = tail();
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
        m_repeated = maximum >= MinimumCopies && redundant >= 1024 && redundant * 5 >= window.size();
        return m_repeated;
    }
    QString tail() const { return m_tail.right(Window); }
    void reset() { m_tail.clear(); m_total = m_nextCheck = 0; m_repeated = false; }
private:
    QString m_tail;
    qsizetype m_total = 0, m_nextCheck = 0;
    bool m_repeated = false;
};
}
