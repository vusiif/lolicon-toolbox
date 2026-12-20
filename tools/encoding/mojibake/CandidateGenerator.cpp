#include "CandidateGenerator.h"
#include "CandidateScorer.h"
#include "MojibakeAnalyzer.h"
#include <QSet>
#include <QRegularExpression>
#include <QStringConverter>
#include <algorithm>
namespace mojibake {
namespace {
// Reconstruct bytes up to each damaged character. A decoder must never carry
// an incomplete UTF-8 sequence across a hole in the original byte stream.
std::optional<QString> partialUtf8(const QString& text, const Encoding from, const Cancellation& cancel = {}) {
    const QString fromCodec = from == Encoding::Latin1 ? QStringLiteral("ISO-8859-1")
        : from == Encoding::ShiftJis ? QStringLiteral("Shift_JIS")
        : EncodingConverter::name(from);
    QStringEncoder fromEncoder(fromCodec, QStringConverter::Flag::Stateless);
    QStringDecoder fromDecoder(fromCodec, QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
    if (!fromEncoder.isValid() || !fromDecoder.isValid()) return {};
    QStringDecoder utf8Decoder(QStringConverter::Utf8, QStringConverter::Flag::Stateless);

    QString result;
    result.reserve(text.size());
    QByteArray run;
    qsizetype decodedCount = 0, invalidCount = 0, recoveredNonAscii = 0;
    auto flush = [&] {
        if (run.isEmpty()) return;
        utf8Decoder.resetState();
        const QString decoded = utf8Decoder(run);
        decodedCount += decoded.size();
        for (auto c : decoded) {
            if (c == QChar(0xfffd)) ++invalidCount;
            else if (c.unicode() >= 0x80) ++recoveredNonAscii;
        }
        result += decoded;
        run.clear();
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (i % 256 == 0 && cancel && cancel->load()) return {};
        const auto length = text[i].isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate() ? 2 : 1;
        const QStringView character(text.constData() + i, length);
        i += length - 1;
        bool encoded = false;
        if (!character.contains(QChar(0xfffd)) && character.isValidUtf16()) {
            fromEncoder.resetState();
            const QByteArray bytes = fromEncoder(character);
            if (!fromEncoder.hasError()) {
                fromDecoder.resetState();
                const QString restored = fromDecoder(bytes);
                if (!fromDecoder.hasError() && restored == character) {
                    run += bytes;
                    encoded = true;
                }
            }
        }
        if (!encoded) { flush(); result += character; }
    }
    flush();
    // Collapsing unknown regions alone is not evidence of recovery. Require
    // actual non-ASCII UTF-8 and mostly valid decoding before offering a result.
    // A single replacement hole inside a 3-byte UTF-8 character can strand one
    // byte on each side before adjacent U+FFFDs are collapsed, so allow up to
    // one third raw replacement units while still rejecting random byte noise.
    if (recoveredNonAscii < 2 || invalidCount * 2 > decodedCount) return {};
    // Adjacent replacement characters describe one unknown region; do not
    // imply how many original characters it contained.
    result.replace(QRegularExpression("\\x{FFFD}+"), QString(QChar(0xfffd)));
    // Only offer a partial recovery when there is measurable evidence of repair.
    if (result == text || CandidateScorer::anomalies(result) >= CandidateScorer::anomalies(text)) return {};
    return result;
}
QList<Candidate> generateSingle(const QString& text, const Cancellation& cancel, bool& limited) {
    Candidate original{.text = text, .path = {}};
    original.score = CandidateScorer::score(original);
    original.anomalies = CandidateScorer::anomalies(text);
    QList<Candidate> all{original}, frontier{original};
    QSet seen{text};
    // UTF-16/32 byte detection belongs to the file analyzer. Adding them to
    // Unicode-string inversion would manufacture unrelated wide-codec text.
    const auto encodings = EncodingConverter::supported(false);
    for (int depth = 0; depth < 2; ++depth) {
        QList<Candidate> next;
        for (const auto& parent : frontier) {
            if (std::ranges::any_of(parent.path, [](const auto& step) { return step.partial; })) continue;
            const auto cjk = std::ranges::count_if(parent.text, [](QChar c) {
                return c.unicode() >= 0x3400 && c.unicode() <= 0x9fff;
            });
            for (auto from : encodings) {
                if (cancel && cancel->load()) return all;
                // Encoding predominantly CJK text as UTF-8 and reading it as
                // a legacy codec creates fresh mojibake, rather than repairs it.
                if (from == Encoding::Utf8 && cjk > parent.text.size() / 2) continue;
                const auto bytes = EncodingConverter::encode(parent.text, from);
                for (auto to : encodings) {
                    if (cancel && cancel->load()) return all;
                    if (from == to) continue;
                    // A single-byte rendering of CJK bytes can hide damage
                    // markers while destroying the readable text.
                    if (cjk > parent.text.size() / 2 && (to == Encoding::Latin1 || to == Encoding::Windows1252)) continue;
                    // GB18030 writes characters outside GBK as four-byte codes of
                    // digits and 0x81-0x84; reading those as a single-byte codec
                    // yields clean-looking noise ("ƒ2î8"), never a plausible history.
                    if (from == Encoding::Gb18030 && (to == Encoding::Latin1 || to == Encoding::Windows1252)) continue;
                    auto consider = [&](const Transformation& candidateStep, const QString& candidateText) -> bool {
                        if (seen.contains(candidateText)) return false;
                        Candidate candidate{.text = candidateText, .path = parent.path};
                        candidate.path.append(candidateStep);
                        candidate.anomalies = CandidateScorer::anomalies(candidate.text);
                        if (candidate.anomalies > parent.anomalies) return false;
                        // Every whole-string step is exact. For segmented repairs,
                        // invert with a whole-string encode/decode and verify equality.
                        if (candidateStep.segmented) {
                            const auto inverse = CandidateGenerator::transform(candidate.text, {.encodeAs = to, .decodeAs = from});
                            // Mixed-script inverses need to preserve the unchanged runs.
                            // If not provable, retain candidate with an honest flag.
                            candidate.reversible = inverse && *inverse == parent.text;
                        }
                        candidate.reversible = candidate.reversible && parent.reversible;
                        if (candidateStep.partial) candidate.reversible = false;
                        candidate.score = CandidateScorer::score(candidate);
                        seen.insert(candidate.text);
                        next.append(candidate);
                        all.append(candidate);
                        if (all.size() >= 100) { limited = true; return true; }
                        return false;
                    };
                    Transformation step{.encodeAs = from, .decodeAs = to};
                    auto transformed = bytes ? EncodingConverter::decode(*bytes, to) : std::nullopt;
                    if (!transformed && to == Encoding::Utf8 && (from == Encoding::Latin1 || from == Encoding::Windows1252)) {
                        step.segmented = true;
                        transformed = CandidateGenerator::transform(parent.text, step);
                    }
                    bool tryPartial = !transformed;
                    if (transformed) {
                        if (consider(step, *transformed)) return all;
                        // A segmented Latin-1/Windows-1252 pass can fix one clean line while
                        // leaving paragraphs split by U+FFFD (such as CP1252's 5 undefined bytes)
                        // untouched; also try partial UTF-8 recovery when anomalies remain.
                        tryPartial = step.segmented && CandidateScorer::anomalies(*transformed) > 0;
                    }
                    if (tryPartial && to == Encoding::Utf8 &&
                        (from == Encoding::Gbk || from == Encoding::Gb18030 ||
                         from == Encoding::Windows1252 || from == Encoding::Latin1) &&
                        CandidateScorer::anomalies(parent.text) > 0) {
                        Transformation partialStep{.encodeAs = from, .decodeAs = to, .segmented = false, .partial = true};
                        if (const auto partialText = partialUtf8(parent.text, from, cancel))
                            if (consider(partialStep, *partialText)) return all;
                    }
                }
            }
        }
        std::ranges::stable_sort(next, [](const auto& a, const auto& b) { return a.score > b.score; });
        if (next.size() > 12) { next = next.mid(0, 12); limited = true; }
        frontier = next;
        if (frontier.isEmpty()) break;
    }
    return all;
}

int effectiveAnomalies(const Candidate& c) {
    const bool isPartial = std::ranges::any_of(c.path, [](const Transformation& step) { return step.partial; });
    return isPartial ? std::max(0, c.anomalies - 7 * static_cast<int>(c.text.count(QChar(0xfffd)))) : c.anomalies;
}

std::optional<Candidate> tryMixedLineRepair(const QString& text, const int originalAnomalies, const int bestWholeEffAnomalies, const double bestWholeScore, const Cancellation& cancel) {
    if (originalAnomalies <= 0 || bestWholeEffAnomalies <= 0 || !text.contains('\n')) return {};
    constexpr int MaxMixedLines = 2000;

    QString combined;
    combined.reserve(text.size());
    QList<Transformation> distinctSteps;
    QList<int> stepCounts;
    int repairedLines = 0;
    int lineCount = 0;
    bool anyPartial = false;

    auto addStep = [&](Transformation step) {
        step.segmented = true;
        for (int i = 0; i < distinctSteps.size(); ++i) {
            const auto& existing = distinctSteps[i];
            if (existing.encodeAs == step.encodeAs && existing.decodeAs == step.decodeAs && existing.partial == step.partial) {
                ++stepCounts[i];
                return;
            }
        }
        if (distinctSteps.size() < 3) {
            distinctSteps.append(step);
            stepCounts.append(1);
        }
    };

    qsizetype pos = 0;
    while (pos < text.size()) {
        if (cancel && cancel->load()) return {};
        if (++lineCount > MaxMixedLines) return {};
        const qsizetype nl = text.indexOf('\n', pos);
        qsizetype bodyEnd = (nl >= 0) ? nl : text.size();
        QString ending;
        if (nl >= 0) {
            if (bodyEnd > pos && text[bodyEnd - 1] == '\r') {
                --bodyEnd;
                ending = QStringLiteral("\r\n");
            } else {
                ending = QStringLiteral("\n");
            }
        }
        const QString line = text.mid(pos, bodyEnd - pos);
        pos = (nl >= 0) ? nl + 1 : text.size();

        const int lineAnom = CandidateScorer::anomalies(line);
        const int nonFffdAnom = lineAnom - 8 * static_cast<int>(line.count(QChar(0xfffd)));
        if (lineAnom < 2 || nonFffdAnom < 2 || line.isEmpty()) {
            combined += line;
            combined += ending;
            continue;
        }

        const bool lineHasLoss = line.contains(QChar(0xfffd)) || MojibakeAnalyzer::lossyQuestionMarks(line);
        bool subLimited = false;
        auto lineCandidates = generateSingle(line, cancel, subLimited);
        if (cancel && cancel->load()) return {};
        std::ranges::stable_sort(lineCandidates, [](const auto& a, const auto& b) { return a.score > b.score; });

        const double lineOrigScore = CandidateScorer::score(Candidate{.text = line, .path = {}});
        const Candidate* chosen = nullptr;
        for (const auto& c : lineCandidates) {
            if (c.path.isEmpty() || c.text == line) continue;
            // Never allow a non-partial conversion to re-encode U+FFFD / lossy '?' into bogus legacy characters.
            const bool candPartial = std::ranges::any_of(c.path, [](const Transformation& st) { return st.partial; });
            if (lineHasLoss && !candPartial) continue;
            if (effectiveAnomalies(c) >= lineAnom) continue;
            const bool decodesToUtf8 = c.path.last().decodeAs == Encoding::Utf8;
            const bool highDensityMojibake = lineAnom >= 4 && lineAnom * 5 >= line.size();
            if (decodesToUtf8) {
                if (c.score >= lineOrigScore + 8.0 || (candPartial && c.score > lineOrigScore + 4.0)
                    || (c.anomalies == 0 && lineAnom >= 3 && c.score > lineOrigScore)) {
                    chosen = &c;
                    break;
                }
            } else if (highDensityMojibake && c.score >= lineOrigScore + 15.0) {
                chosen = &c;
                break;
            }
        }
        if (chosen) {
            combined += chosen->text;
            ++repairedLines;
            for (const auto& st : chosen->path) {
                anyPartial = anyPartial || st.partial;
                addStep(st);
            }
        } else {
            combined += line;
        }
        combined += ending;
    }

    if (repairedLines == 0 || distinctSteps.isEmpty() || combined == text) return {};

    // Place the majority transformation step last so CandidateScorer reflects
    // the dominant target encoding (never letting a minority UTF-8 line dodge
    // the legacy penalty on a legacy-repaired document).
    int dominantIdx = 0;
    for (int i = 1; i < stepCounts.size(); ++i) {
        if (stepCounts[i] > stepCounts[dominantIdx]) dominantIdx = i;
    }
    if (dominantIdx != distinctSteps.size() - 1) {
        std::swap(distinctSteps[dominantIdx], distinctSteps.last());
    }

    Candidate mixed;
    mixed.text = std::move(combined);
    mixed.path = std::move(distinctSteps);
    mixed.anomalies = CandidateScorer::anomalies(mixed.text);
    mixed.reversible = false;
    if (anyPartial) mixed.path.last().partial = true;
    mixed.score = CandidateScorer::score(mixed);
    const double originalScore = CandidateScorer::score(Candidate{.text = text, .path = {}});
    const int mixedEff = effectiveAnomalies(mixed);
    if (mixed.anomalies >= originalAnomalies && mixedEff >= originalAnomalies) return {};
    if (anyPartial) {
        if (mixedEff * 2 >= originalAnomalies || mixed.score <= originalScore + 2.0) return {};
    } else if (mixed.score < originalScore + 8.0) {
        return {};
    }
    if (mixedEff > bestWholeEffAnomalies && mixed.score <= bestWholeScore) return {};
    if (mixedEff == bestWholeEffAnomalies && mixed.score <= bestWholeScore + 1.0) return {};
    return mixed;
}
}
std::optional<QString> CandidateGenerator::transform(const QString& text, const Transformation& step) {
    if (step.partial) return partialUtf8(text, step.encodeAs);
    if (!step.segmented) {
        const auto bytes = EncodingConverter::encode(text, step.encodeAs);
        if (!bytes) return {};
        return EncodingConverter::decode(*bytes, step.decodeAs);
    }
    // Preserve other scripts verbatim; repair complete representable Western runs.
    static const QRegularExpression runs("[\\x{0000}-\\x{00FF}\\x{0152}\\x{0153}\\x{0160}\\x{0161}\\x{0178}\\x{017D}\\x{017E}\\x{0192}\\x{02C6}\\x{02DC}\\x{2013}-\\x{2022}\\x{2026}\\x{2030}\\x{2039}\\x{203A}\\x{20AC}\\x{2122}]+");
    auto matches = runs.globalMatch(text);
    QString result;
    qsizetype previous = 0;
    bool changed = false;
    while (matches.hasNext()) {
        const auto match = matches.next();
        result += text.mid(previous, match.capturedStart() - previous);
        const auto original = match.captured();
        const auto bytes = EncodingConverter::encode(original, step.encodeAs);
        if (const auto decoded = bytes ? EncodingConverter::decode(*bytes, step.decodeAs) : std::nullopt; decoded && *decoded != original) {
            result += *decoded; changed = true;
        }
        else result += original;
        previous = match.capturedEnd();
    }
    result += text.mid(previous);
    if (!changed) return {};
    return result;
}
QList<Candidate> CandidateGenerator::generate(const QString& text, const Cancellation& cancel, bool& limited) {
    auto all = generateSingle(text, cancel, limited);
    if (cancel && cancel->load()) return all;
    const int originalAnom = all.isEmpty() ? 0 : all.first().anomalies;
    int bestEffAnom = originalAnom;
    double bestScore = all.isEmpty() ? 0.0 : all.first().score;
    for (const auto& c : all) {
        bestEffAnom = std::min(bestEffAnom, effectiveAnomalies(c));
        bestScore = std::max(bestScore, c.score);
    }
    if (auto mixed = tryMixedLineRepair(text, originalAnom, bestEffAnom, bestScore, cancel)) {
        if (std::ranges::none_of(all, [&](const auto& c) { return c.text == mixed->text; }))
            all.append(std::move(*mixed));
    }
    return all;
}
}
