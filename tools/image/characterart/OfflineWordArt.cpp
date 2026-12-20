#include "OfflineWordArt.h"
#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace characterart {
namespace {
struct StepChoice {
    int prevPos = -1;
    int prevState = 0;
    int wordIdx = -1; // >= 0 for lexicon word, -2 for punctuation
    QChar punct;
    int charsSincePunct = 0;
};

double multiCharBonus(const int len) {
    switch (len) {
    case 1: return 0.16;
    case 2: return -0.09;
    case 3: return -0.06;
    case 4: return -0.14;
    default: return 0.0;
    }
}
} // namespace

OfflineWordResult generateOfflineWordArt(const ReadableGrid& grid, const DensityLexicon& lexicon,
                                         const OfflineWordOptions& options,
                                         const std::shared_ptr<std::atomic_bool>& cancel) {
    OfflineWordResult out;
    const auto fail = [&](const QString& error) {
        out.art.error = error;
        return out;
    };
    if (!grid.valid()) return fail(grid.error.isEmpty() ? QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid readable grid.") : grid.error);
    if (!lexicon.valid()) return fail(lexicon.error.isEmpty() ? QT_TRANSLATE_NOOP("CharacterArtErrors", "Density lexicon is not ready.") : lexicon.error);
    if (grid.foregroundCells <= 0 || grid.spans.isEmpty()) {
        return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "No foreground area detected. Adjust the blank threshold or invert the image."));
    }
    if (!std::isfinite(options.fluency) || !std::isfinite(options.repeatPenalty) ||
        options.fluency < 0.0 || options.fluency > 1.0 || options.repeatPenalty < 0.0) {
        return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid offline word mosaic options."));
    }

    QElapsedTimer timer;
    timer.start();

    const int totalCells = grid.rows * grid.columns;
    out.art.columns = grid.columns;
    out.art.rows = grid.rows;
    out.art.cells = QList<QString>(totalCells, QString(FullWidthSpace));
    out.foregroundCells = grid.foregroundCells;
    out.usedThreshold = grid.usedThreshold;

    const double fluency = options.fluency;
    const double fidelityWeight = 1.6 - 0.8 * fluency;
    const double repeatWeight = options.repeatPenalty;

    QHash<int, int> usedWordCount;
    QHash<QChar, int> usedCharCount;
    QSet<int> uniqueWordSet;

    double sumAbsErr = 0.0;
    double sumTarget = 0.0;
    double sumActual = 0.0;
    double sumTargetSq = 0.0;
    double sumActualSq = 0.0;
    double sumCross = 0.0;
    int metricCount = 0;

    constexpr double Inf = std::numeric_limits<double>::infinity();

    for (const Span& span : grid.spans) {
        if (cancel && cancel->load()) return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation cancelled."));
        if (timer.elapsed() > 5000) return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation timed out."));

        const int len = span.length;
        // State 0: previous token was a word (or start of span); State 1: previous token was punctuation.
        std::vector<std::array<double, 2>> dp(static_cast<std::size_t>(len + 1), {Inf, Inf});
        std::vector<std::array<StepChoice, 2>> back(static_cast<std::size_t>(len + 1));
        dp[0][0] = 0.0;

        for (int pos = 0; pos < len; ++pos) {
            const double cost0 = dp[static_cast<std::size_t>(pos)][0];
            const double cost1 = dp[static_cast<std::size_t>(pos)][1];
            const bool have0 = std::isfinite(cost0);
            const bool have1 = std::isfinite(cost1);
            if (!have0 && !have1) continue;

            // Choose the better incoming state for emitting a word (words can follow either state).
            const int bestWordPrevState = (have0 && (!have1 || cost0 <= cost1)) ? 0 : 1;
            const double bestWordPrevCost = bestWordPrevState == 0 ? cost0 : cost1;
            const int baseCharsSincePunct = back[static_cast<std::size_t>(pos)][static_cast<std::size_t>(bestWordPrevState)].charsSincePunct;

            const int maxWLen = std::min(4, len - pos);
            for (int wLen = 1; wLen <= maxWLen; ++wLen) {
                const auto candidates = lexicon.candidatesForPattern(span.targetInk, pos, wLen, 24);
                for (const int wordIdx : candidates) {
                    const WordEntry& word = lexicon.words[wordIdx];
                    double mse = 0.0;
                    int charRepSum = 0;
                    for (int k = 0; k < wLen; ++k) {
                        const double diff = static_cast<double>(word.normDensities[static_cast<std::size_t>(k)]) - span.targetInk[pos + k];
                        mse += diff * diff;
                        charRepSum += usedCharCount.value(word.text[k], 0);
                    }
                    const double freqReward = std::clamp((word.logFreq - 4.6) / 10.0, 0.0, 1.0);
                    const double repCost = repeatWeight * (0.28 * usedWordCount.value(wordIdx, 0) + 0.04 * charRepSum);
                    const double stepCost = fidelityWeight * mse +
                                            fluency * (multiCharBonus(wLen) - 0.16 * freqReward) +
                                            repCost;
                    const double total = bestWordPrevCost + stepCost;
                    const int nextPos = pos + wLen;
                    if (total < dp[static_cast<std::size_t>(nextPos)][0]) {
                        dp[static_cast<std::size_t>(nextPos)][0] = total;
                        back[static_cast<std::size_t>(nextPos)][0] = StepChoice{
                            .prevPos = pos,
                            .prevState = bestWordPrevState,
                            .wordIdx = wordIdx,
                            .punct = {},
                            .charsSincePunct = bestWordPrevState == 1 ? wLen : baseCharsSincePunct + wLen
                        };
                    }
                }
            }

            // Optional punctuation in light slots (never at span start, never consecutive, cadence >= 3 chars).
            if (options.allowPunctuation && !lexicon.punctuation.isEmpty() && have0 && pos > 0 &&
                span.targetInk[pos] < 0.24 && back[static_cast<std::size_t>(pos)][0].charsSincePunct >= 3) {
                const bool atEnd = (pos == len - 1);
                for (const CharDensity& p : lexicon.punctuation) {
                    const double diff = p.normDensity - span.targetInk[pos];
                    double styleBias = 0.02;
                    if (atEnd && p.ch == QChar(0x3002)) styleBias = 0.0;       // 。 favored at span end
                    else if (!atEnd && p.ch == QChar(0xFF0C)) styleBias = 0.0; // ， favored mid-span
                    else if (atEnd && p.ch == QChar(0x3001)) styleBias = 0.06; // 、 discouraged at end
                    const double stepCost = fidelityWeight * diff * diff + styleBias + 0.02 * repeatWeight * usedCharCount.value(p.ch, 0);
                    const double total = cost0 + stepCost;
                    if (total < dp[static_cast<std::size_t>(pos + 1)][1]) {
                        dp[static_cast<std::size_t>(pos + 1)][1] = total;
                        back[static_cast<std::size_t>(pos + 1)][1] = StepChoice{
                            .prevPos = pos,
                            .prevState = 0,
                            .wordIdx = -2,
                            .punct = p.ch,
                            .charsSincePunct = 0
                        };
                    }
                }
            }
        }

        int endState = (std::isfinite(dp[static_cast<std::size_t>(len)][0]) &&
                        (!std::isfinite(dp[static_cast<std::size_t>(len)][1]) ||
                         dp[static_cast<std::size_t>(len)][0] <= dp[static_cast<std::size_t>(len)][1]))
                           ? 0
                           : 1;
        if (!std::isfinite(dp[static_cast<std::size_t>(len)][static_cast<std::size_t>(endState)])) {
            return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Could not solve offline word mosaic for this image."));
        }

        // Backtrack chosen steps for this span.
        QList<StepChoice> steps;
        int curPos = len;
        int curState = endState;
        while (curPos > 0) {
            const StepChoice& sc = back[static_cast<std::size_t>(curPos)][static_cast<std::size_t>(curState)];
            steps.append(sc);
            curPos = sc.prevPos;
            curState = sc.prevState;
        }
        std::ranges::reverse(steps);

        int offset = 0;
        for (const StepChoice& sc : steps) {
            if (sc.wordIdx == -2) {
                const QChar ch = sc.punct;
                out.art.cells[span.row * grid.columns + span.colStart + offset] = QString(ch);
                ++usedCharCount[ch];
                const double actual = lexicon.chars.value(ch).normDensity;
                const double target = span.targetInk[offset];
                sumAbsErr += std::abs(actual - target);
                sumTarget += target;
                sumActual += actual;
                sumTargetSq += target * target;
                sumActualSq += actual * actual;
                sumCross += target * actual;
                ++metricCount;
                ++offset;
            } else {
                const WordEntry& word = lexicon.words[sc.wordIdx];
                ++usedWordCount[sc.wordIdx];
                uniqueWordSet.insert(sc.wordIdx);
                ++out.wordCount;
                if (word.length >= 2) out.multiCharCells += word.length;
                for (int k = 0; k < word.length; ++k) {
                    const QChar ch = word.text[k];
                    out.art.cells[span.row * grid.columns + span.colStart + offset] = QString(ch);
                    ++usedCharCount[ch];
                    const double actual = static_cast<double>(word.normDensities[static_cast<std::size_t>(k)]);
                    const double target = span.targetInk[offset];
                    sumAbsErr += std::abs(actual - target);
                    sumTarget += target;
                    sumActual += actual;
                    sumTargetSq += target * target;
                    sumActualSq += actual * actual;
                    sumCross += target * actual;
                    ++metricCount;
                    ++offset;
                }
            }
        }
    }

    out.uniqueWords = static_cast<int>(uniqueWordSet.size());
    if (metricCount > 0) {
        out.meanAbsError = sumAbsErr / metricCount;
        const double meanT = sumTarget / metricCount;
        const double meanA = sumActual / metricCount;
        const double varT = std::max(0.0, sumTargetSq / metricCount - meanT * meanT);
        const double varA = std::max(0.0, sumActualSq / metricCount - meanA * meanA);
        const double denom = std::sqrt(varT * varA);
        out.correlation = denom > 1e-9 ? std::clamp((sumCross / metricCount - meanT * meanA) / denom, -1.0, 1.0) : 0.0;
    }

    out.art.text.reserve(totalCells + grid.rows);
    for (int y = 0; y < grid.rows; ++y) {
        if (y) out.art.text += '\n';
        for (int x = 0; x < grid.columns; ++x) {
            out.art.text += out.art.cells[y * grid.columns + x];
        }
    }
    return out;
}

} // namespace characterart
