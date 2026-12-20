#include "ByteEncodingAnalyzer.h"
#include "CandidateScorer.h"
#include "MojibakeAnalyzer.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStringDecoder>
#include <algorithm>
#include <array>
#include <limits>
#include <vector>
namespace mojibake {
namespace {
bool cancelled(const Cancellation& cancel) { return cancel && cancel->load(); }
bool wide(const Encoding e) { return e == Encoding::Utf16LE || e == Encoding::Utf16BE || e == Encoding::Utf32LE || e == Encoding::Utf32BE; }
bool wideEvidence(const QByteArray& bytes, const Encoding e) {
    if (!wide(e) || bytes.size() < 4) return false;
    const bool four = e == Encoding::Utf32LE || e == Encoding::Utf32BE;
    const bool little = e == Encoding::Utf16LE || e == Encoding::Utf32LE;
    int zeros = 0, total = 0;
    for (qsizetype i = 0; i < std::min<qsizetype>(bytes.size(), 65536); ++i) {
        if (const auto position = i % (four ? 4 : 2); four ? (little ? position >= 2 : position < 2) : position == (little ? 1 : 0)) { ++total; if (bytes[i] == 0) ++zeros; }
    }
    return total && static_cast<double>(zeros) / total >= 0.65;
}
bool utf16TextEvidence(const QByteArray& payload, const QByteArray& sample, const Encoding e) {
    if ((e != Encoding::Utf16LE && e != Encoding::Utf16BE) || payload.size() < 4 || (payload.size() & 1) != 0) return false;
    const bool little = e == Encoding::Utf16LE;
    const qsizetype limit = sample.size() & ~qsizetype{1};
    const auto* raw = reinterpret_cast<const quint8*>(sample.constData());
    qsizetype units = 0, controls = 0, plausible = 0, cjk = 0, weird = 0;
    for (qsizetype i = 0; i < limit; i += 2) {
        const char16_t u = little
            ? static_cast<char16_t>(raw[i] | (static_cast<quint16>(raw[i + 1]) << 8))
            : static_cast<char16_t>((static_cast<quint16>(raw[i]) << 8) | raw[i + 1]);
        if (QChar::isHighSurrogate(u)) {
            if (i + 2 >= limit) {
                if (payload.size() > limit) break;
                return false;
            }
            const char16_t low = little
                ? static_cast<char16_t>(raw[i + 2] | (static_cast<quint16>(raw[i + 3]) << 8))
                : static_cast<char16_t>((static_cast<quint16>(raw[i + 2]) << 8) | raw[i + 3]);
            if (!QChar::isLowSurrogate(low)) return false;
            ++units;
            ++plausible;
            i += 2;
            continue;
        }
        if (QChar::isLowSurrogate(u) || u == 0) return false;
        ++units;
        if ((u < 32 && u != '\r' && u != '\n' && u != '\t') || (u >= 0x7f && u < 0xa0)) {
            ++controls;
        } else if (u >= 0xe000 && u <= 0xf8ff) {
            ++weird;
        } else if ((u >= 0x3000 && u <= 0x30ff) || (u >= 0x3400 && u <= 0x9fff) ||
                   (u >= 0xac00 && u <= 0xd7af) || (u >= 0xff00 && u <= 0xffef)) {
            ++plausible;
            ++cjk;
        } else if (u == '\r' || u == '\n' || u == '\t' || (u >= 0x20 && u <= 0x7e) ||
                   (u >= 0x2000 && u <= 0x206f)) {
            ++plausible;
        }
    }
    return units >= 2 && cjk >= 2 && controls <= units / 100 && weird == 0 && plausible * 100 >= units * 90;
}
// A single-byte decode turns bytes 0x80-0x9f into C1 controls, a sign of the
// wrong codec. Valid UTF-8 encodes them only on purpose, and almost always
// because UTF-8 text was once read as Latin-1 (ç»§æ¿...): that is mojibake to
// repair, not binary data.
bool textLike(const QString& text, const Encoding e) {
    if (text.contains(QChar(0))) return false;
    const bool c1IsText = e == Encoding::Utf8;
    int controls = 0;
    for (auto c : text)
        if ((c.unicode() < 32 && c != '\r' && c != '\n' && c != '\t') || c.unicode() == 0x7f || (!c1IsText && c.unicode() >= 0x80 && c.unicode() < 0xa0)) ++controls;
    return controls <= std::max<qsizetype>(0, text.size() / 100);
}
bool binarySignature(const QByteArray& bytes) {
    for (const auto& magic : {QByteArray::fromHex("89504e470d0a1a0a"), QByteArray::fromHex("ffd8ff"),
                            QByteArray("PK\x03\x04", 4), QByteArray::fromHex("1f8b"), QByteArray("\x7f" "ELF", 4), QByteArray("%PDF-")})
        if (bytes.startsWith(magic)) return true;
    return false;
}
bool isPureAscii(const QByteArrayView bytes) {
    for (const char c : bytes) if (static_cast<unsigned char>(c) >= 0x80) return false;
    return true;
}
QString codecNameForDecoder(const Encoding e) {
    if (e == Encoding::ShiftJis) return QStringLiteral("Shift_JIS");
    if (e == Encoding::Gbk) return QStringLiteral("GB18030");
    return EncodingConverter::name(e);
}
bool decodeUtf8At(const unsigned char* raw, const qsizetype n, const qsizetype i, int& len, char32_t& cp) {
    const unsigned char b0 = raw[i];
    if (b0 < 0x80) { len = 1; cp = b0; return true; }
    if (b0 >= 0xc2 && b0 <= 0xdf && i + 1 < n) {
        const unsigned char b1 = raw[i + 1];
        if ((b1 & 0xc0) != 0x80) return false;
        len = 2; cp = ((b0 & 0x1fu) << 6) | (b1 & 0x3fu); return true;
    }
    if (b0 >= 0xe0 && b0 <= 0xef && i + 2 < n) {
        const unsigned char b1 = raw[i + 1], b2 = raw[i + 2];
        if ((b1 & 0xc0) != 0x80 || (b2 & 0xc0) != 0x80) return false;
        if (b0 == 0xe0 && b1 < 0xa0) return false;
        if (b0 == 0xed && b1 >= 0xa0) return false; // UTF-16 surrogates
        len = 3; cp = ((b0 & 0x0fu) << 12) | ((b1 & 0x3fu) << 6) | (b2 & 0x3fu); return true;
    }
    if (b0 >= 0xf0 && b0 <= 0xf4 && i + 3 < n) {
        const unsigned char b1 = raw[i + 1], b2 = raw[i + 2], b3 = raw[i + 3];
        if ((b1 & 0xc0) != 0x80 || (b2 & 0xc0) != 0x80 || (b3 & 0xc0) != 0x80) return false;
        if (b0 == 0xf0 && b1 < 0x90) return false;
        if (b0 == 0xf4 && b1 > 0x8f) return false;
        len = 4; cp = ((b0 & 0x07u) << 18) | ((b1 & 0x3fu) << 12) | ((b2 & 0x3fu) << 6) | (b3 & 0x3fu); return true;
    }
    return false;
}
struct MixedLineDp {
    QString text;
    bool usedUtf8 = false;
    bool usedLegacy = false;
};
std::optional<MixedLineDp> decodeMixedUtf8LegacyLine(const QByteArray& lineBytes, const Encoding legacyEnc) {
    constexpr qsizetype MaxDpLineBytes = 16384;
    const qsizetype n = lineBytes.size();
    if (n == 0 || n > MaxDpLineBytes) return {};
    const QString legacyCodecName = codecNameForDecoder(legacyEnc);
    QStringDecoder legacyDec(legacyCodecName, QStringConverter::Flag::Stateless);
    if (!legacyDec.isValid()) return {};

    const auto* raw = reinterpret_cast<const unsigned char*>(lineBytes.constData());
    constexpr double Inf = 1e18;
    constexpr double SwitchCost = 8.0;
    std::vector<std::array<double, 2>> dp(static_cast<size_t>(n + 1), {Inf, Inf});
    struct Back { int prevPos = -1; int prevState = 0; char32_t cp = 0; };
    std::vector<std::array<Back, 2>> back(static_cast<size_t>(n + 1));
    dp[0][0] = 0.0;
    dp[0][1] = 0.0;

    auto relax = [&](const qsizetype nextPos, const int nextState, const double cost, const int prevPos, const int prevState, const char32_t cp) {
        if (cost < dp[static_cast<size_t>(nextPos)][nextState]) {
            dp[static_cast<size_t>(nextPos)][nextState] = cost;
            back[static_cast<size_t>(nextPos)][nextState] = {prevPos, prevState, cp};
        }
    };

    for (qsizetype i = 0; i < n; ++i) {
        for (int s = 0; s < 2; ++s) {
            const double cur = dp[static_cast<size_t>(i)][s];
            if (cur >= Inf) continue;

            // ASCII byte (valid in both UTF-8 and all East Asian legacy codecs).
            if (raw[i] < 0x80) {
                const unsigned char c = raw[i];
                if ((c < 32 && c != '\r' && c != '\n' && c != '\t') || c == 0x7f) continue;
                relax(i + 1, s, cur, static_cast<int>(i), s, c);
                continue;
            }

            // Try UTF-8 multi-byte character (target state 0).
            int uLen = 0;
            char32_t uCp = 0;
            if (decodeUtf8At(raw, n, i, uLen, uCp) && uLen >= 2) {
                if (!(uCp >= 0x80 && uCp < 0xa0) && !(uCp >= 0xe000 && uCp <= 0xf8ff) && uCp != 0xfffd) {
                    const QString chStr = QString::fromUcs4(&uCp, 1);
                    const double charCost = CandidateScorer::rareCharacters(chStr) > 0 ? 3.5 : 0.0;
                    const double stepCost = (s == 0 ? 0.0 : SwitchCost) + charCost;
                    relax(i + uLen, 0, cur + stepCost, static_cast<int>(i), s, uCp);
                }
            }

            // Try 2-byte legacy character (target state 1).
            if (i + 1 < n) {
                const QString chStr = legacyDec.decode(QByteArrayView(lineBytes.constData() + i, 2));
                if (legacyDec.hasError()) {
                    legacyDec = QStringDecoder(legacyCodecName, QStringConverter::Flag::Stateless);
                } else if (chStr.size() == 1 && chStr[0] != QChar(0xfffd)) {
                    const char32_t lCp = chStr[0].unicode();
                    if (!(lCp < 32) && !(lCp >= 0x7f && lCp < 0xa0) && !(lCp >= 0xe000 && lCp <= 0xf8ff)) {
                        double charCost = 0.35;
                        if (CandidateScorer::rareCharacters(chStr) > 0) charCost += 4.0;
                        charCost += CandidateScorer::scriptPenalty(chStr, legacyEnc);
                        const double stepCost = (s == 1 ? 0.0 : SwitchCost) + charCost;
                        relax(i + 2, 1, cur + stepCost, static_cast<int>(i), s, lCp);
                    }
                }
            }
        }
    }

    int endState = dp[static_cast<size_t>(n)][0] <= dp[static_cast<size_t>(n)][1] ? 0 : 1;
    if (dp[static_cast<size_t>(n)][endState] >= Inf) return {};

    QList<char32_t> cps;
    int pos = static_cast<int>(n);
    int st = endState;
    bool usedUtf8 = false, usedLegacy = false;
    while (pos > 0) {
        const auto& b = back[static_cast<size_t>(pos)][st];
        if (b.prevPos < 0) return {};
        if (b.cp >= 0x80) {
            if (st == 0) usedUtf8 = true;
            else usedLegacy = true;
        }
        cps.append(b.cp);
        pos = b.prevPos;
        st = b.prevState;
    }
    if (!usedUtf8 && !usedLegacy) return {};
    std::ranges::reverse(cps);
    QString decoded;
    decoded.reserve(cps.size());
    for (const char32_t cp : cps) decoded += QString::fromUcs4(&cp, 1);
    if (!textLike(decoded, Encoding::Utf8)) return {};
    if (CandidateScorer::anomalies(decoded) * 4 > std::max<qsizetype>(4, decoded.size())) return {};
    return MixedLineDp{.text = std::move(decoded), .usedUtf8 = usedUtf8, .usedLegacy = usedLegacy};
}
std::optional<FileCandidate> tryMixedLineDecode(const QByteArray& payload, const int bestSingleAnomalies, const bool hadSingleCandidate, const Cancellation& cancel) {
    if (payload.isEmpty() || payload.contains('\0') || !payload.contains('\n')) return {};
    const QList<Encoding> supported = EncodingConverter::supported(false);
    const std::array<Encoding, 8> order{
        Encoding::Utf8, Encoding::Gbk, Encoding::ShiftJis, Encoding::Big5,
        Encoding::EucKr, Encoding::Gb18030, Encoding::Windows1252, Encoding::Latin1
    };

    struct LineResult {
        QByteArray raw;
        QString text;
        std::optional<Encoding> encoding;
        int anomalies = 0;
        bool resolved = false;
    };
    QList<LineResult> lines;
    QHash<Encoding, int> encodingCounts;

    qsizetype pos = 0;
    int lineIdx = 0;
    while (pos < payload.size()) {
        if ((lineIdx++ & 63) == 0 && cancelled(cancel)) return {};
        const qsizetype nl = payload.indexOf('\n', pos);
        const qsizetype lineEnd = (nl >= 0) ? nl + 1 : payload.size();
        LineResult lr;
        lr.raw = payload.mid(pos, lineEnd - pos);
        pos = lineEnd;

        if (isPureAscii(lr.raw)) {
            lr.text = QString::fromLatin1(lr.raw);
            lr.resolved = true;
            lines.append(std::move(lr));
            continue;
        }

        double bestScore = -1.0;
        QString bestText;
        std::optional<Encoding> bestEnc;
        bool gbkOk = false, cp1252Ok = false;
        QString cp1252Text;

        for (const Encoding enc : order) {
            if (!supported.contains(enc)) continue;
            if (enc == Encoding::Gb18030 && gbkOk) continue;
            const auto decoded = EncodingConverter::decode(lr.raw, enc);
            if (!decoded || !textLike(*decoded, enc)) continue;
            if (enc == Encoding::Gbk) gbkOk = true;
            if (enc == Encoding::Windows1252) { cp1252Ok = true; cp1252Text = *decoded; }
            if (enc == Encoding::Latin1 && cp1252Ok && *decoded == cp1252Text) continue;

            double score = CandidateScorer::score(Candidate{.text = *decoded, .path = {}}, enc);
            if (enc == Encoding::Utf8) {
                // Keep full UTF-8 preference on strict non-ASCII UTF-8 lines.
            } else if (enc == Encoding::Windows1252 || enc == Encoding::Latin1) {
                score -= (enc == Encoding::Windows1252 ? 10.0 : 12.0);
            } else {
                score -= 6.0 + CandidateScorer::legacyPrior(enc);
                if (enc == Encoding::ShiftJis) {
                    int kana = 0;
                    for (const QChar ch : *decoded) if (ch.unicode() >= 0x3041 && ch.unicode() <= 0x30ff) ++kana;
                    score += 2.5 * std::min(kana, 4);
                } else if (enc == Encoding::EucKr) {
                    int hangul = 0;
                    for (const QChar ch : *decoded) if (ch.unicode() >= 0xac00 && ch.unicode() <= 0xd7a3) ++hangul;
                    score += 2.5 * std::min(hangul, 4);
                }
            }
            score = std::clamp(score, 0.0, 100.0);
            if (score > bestScore + 1e-6) {
                bestScore = score;
                bestText = *decoded;
                bestEnc = enc;
            }
        }
        if (bestEnc) {
            lr.text = std::move(bestText);
            lr.encoding = bestEnc;
            lr.anomalies = CandidateScorer::anomalies(lr.text);
            const bool garbledLegacy = (*bestEnc != Encoding::Utf8) && lr.anomalies >= 3;
            lr.resolved = !garbledLegacy;
            if (lr.resolved) encodingCounts[*bestEnc] += 1;
        }
        lines.append(std::move(lr));
    }

    // Pass 2: Handle mid-line UTF-8 <-> legacy transitions on any unresolved line.
    QList<Encoding> legacyCandidates;
    for (const Encoding enc : {Encoding::Gbk, Encoding::ShiftJis, Encoding::Big5, Encoding::EucKr}) {
        if (encodingCounts.contains(enc)) legacyCandidates.append(enc);
    }
    if (encodingCounts.contains(Encoding::Gb18030) && !legacyCandidates.contains(Encoding::Gbk)) {
        legacyCandidates.append(Encoding::Gbk);
    }
    if (legacyCandidates.isEmpty() && encodingCounts.contains(Encoding::Utf8)) {
        for (const Encoding enc : {Encoding::Gbk, Encoding::ShiftJis, Encoding::Big5, Encoding::EucKr}) {
            if (supported.contains(enc)) legacyCandidates.append(enc);
        }
    }

    QString combined;
    combined.reserve(payload.size());
    for (auto& lr : lines) {
        if (cancelled(cancel)) return {};
        if (!lr.resolved) {
            double bestDpScore = -1.0;
            std::optional<MixedLineDp> bestDp;
            std::optional<Encoding> bestDpLegacy;
            for (const Encoding leg : legacyCandidates) {
                if (auto dpRes = decodeMixedUtf8LegacyLine(lr.raw, leg)) {
                    const double s = CandidateScorer::score(Candidate{.text = dpRes->text, .path = {}});
                    if (s > bestDpScore + 1e-6) {
                        bestDpScore = s;
                        bestDp = std::move(*dpRes);
                        bestDpLegacy = leg;
                    }
                }
            }
            if (bestDp && bestDpLegacy && (!lr.encoding || CandidateScorer::anomalies(bestDp->text) < lr.anomalies)) {
                lr.text = std::move(bestDp->text);
                lr.resolved = true;
                if (bestDp->usedUtf8) encodingCounts[Encoding::Utf8] += 1;
                if (bestDp->usedLegacy) encodingCounts[*bestDpLegacy] += 1;
            } else if (lr.encoding) {
                lr.resolved = true;
                encodingCounts[*lr.encoding] += 1;
            } else {
                return {};
            }
        }
        combined += lr.text;
    }

    if (encodingCounts.size() < 2) return {};
    if (!textLike(combined, Encoding::Utf8)) return {};
    const int anomalies = CandidateScorer::anomalies(combined);
    if (hadSingleCandidate) {
        if (anomalies >= bestSingleAnomalies) return {};
        if (anomalies > 0 && anomalies * 2 > bestSingleAnomalies) return {};
    } else if (anomalies * 4 > std::max<qsizetype>(4, combined.size())) {
        return {};
    }

    QList<Encoding> encList = encodingCounts.keys();
    std::ranges::stable_sort(encList, [&](const Encoding a, const Encoding b) {
        if (encodingCounts[a] != encodingCounts[b]) return encodingCounts[a] > encodingCounts[b];
        return static_cast<int>(a) < static_cast<int>(b);
    });
    const double score = std::clamp(CandidateScorer::score(Candidate{.text = combined, .path = {}}) - 6.5, 0.0, 100.0);
    return FileCandidate{
        .text = std::move(combined),
        .encoding = encList.first(),
        .aliases = {encList.first()},
        .repairPath = {},
        .score = score,
        .reversible = false,
        .anomalies = anomalies,
        .mixedEncodings = true,
        .mixedEncodingList = std::move(encList),
    };
}
}
QByteArray ByteEncodingAnalyzer::bom(const Encoding e) {
    switch (e) {
    case Encoding::Utf8: return QByteArray::fromHex("efbbbf");
    case Encoding::Utf16LE: return QByteArray::fromHex("fffe");
    case Encoding::Utf16BE: return QByteArray::fromHex("feff");
    case Encoding::Utf32LE: return QByteArray::fromHex("fffe0000");
    case Encoding::Utf32BE: return QByteArray::fromHex("0000feff");
    default: return {};
    }
}
FileResult ByteEncodingAnalyzer::load(const QString& path, const std::optional<Encoding> forced, const Cancellation& cancel,
                                      const std::function<void(double)>& progress) {
    FileResult result; result.path = QFileInfo(path).absoluteFilePath();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { result.error = file.errorString(); return result; }
    if (file.size() > MaxFileBytes) { result.tooLarge = true; return result; }
    QByteArray bytes;
    while (!file.atEnd()) {
        if (cancelled(cancel)) { result.cancelled = true; return result; }
        const auto chunk = file.read(65536);
        if (chunk.isEmpty() && file.error() != QFileDevice::NoError) { result.error = file.errorString(); return result; }
        bytes += chunk;
        if (bytes.size() > MaxFileBytes) { result.tooLarge = true; return result; }
    }
    result = analyze(bytes, forced, cancel, progress); result.path = QFileInfo(path).absoluteFilePath(); return result;
}
FileResult ByteEncodingAnalyzer::analyze(const QByteArray& bytes, const std::optional<Encoding> forced, const Cancellation& cancel,
                                         const std::function<void(double)>& progress) {
    FileResult result;
    if (bytes.size() > MaxFileBytes) { result.tooLarge = true; return result; }
    result.bytes = bytes; result.hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    if (cancelled(cancel)) { result.cancelled = true; return result; }
    if (binarySignature(bytes)) { result.probablyBinary = true; return result; }
    QByteArray payload = bytes;
    // UTF-32LE starts with the UTF-16LE marker: longest signatures first.
    for (auto e : {Encoding::Utf32LE, Encoding::Utf32BE, Encoding::Utf8, Encoding::Utf16LE, Encoding::Utf16BE}) {
        if (bytes.startsWith(bom(e))) { result.bomEncoding = e; payload.remove(0, bom(e).size()); break; }
    }
    auto encodings = forced ? QList{*forced} : result.bomEncoding ? QList{*result.bomEncoding} : EncodingConverter::supported();
    result.preferredEncoding = result.bomEncoding;
    if (forced && result.bomEncoding && *forced != *result.bomEncoding) { result.invalidBom = true; return result; }
    int rawControls = 0;
    const auto sample = payload.left(65536);
    for (unsigned char c : sample) if (c < 32 && c != 0 && c != '\r' && c != '\n' && c != '\t') ++rawControls;
    if (const bool hasWideEvidence = std::ranges::any_of(encodings, [&](auto e) {
            return wideEvidence(payload, e) || utf16TextEvidence(payload, sample, e);
        });
        !result.bomEncoding && !forced && rawControls > std::max<qsizetype>(4, sample.size() / 20) && !hasWideEvidence) {
        result.probablyBinary = true; return result;
    }
    auto append = [&](FileCandidate c) {
        if (const auto existing = std::ranges::find_if(result.candidates, [&](const auto& other) { return other.text == c.text; });
            existing == result.candidates.end()) result.candidates.append(std::move(c));
        // The same text reached by a plain decode is the simpler, exact explanation:
        // a GBK file is GBK, not "Latin-1 plus a repair back to the same text".
        else if (!existing->repairPath.isEmpty() && c.repairPath.isEmpty()) *existing = std::move(c);
        else if (existing->repairPath.isEmpty() && c.repairPath.isEmpty()) {
            existing->aliases.append(c.encoding);
            if (c.score > existing->score) { existing->encoding = c.encoding; existing->score = c.score; }
        }
    };
    bool nonTextDecode = false, lossyFound = false;
    QSet<QString> searchedTexts;
    for (auto e : encodings) {
        if (cancelled(cancel)) { result.cancelled = true; result.candidates.clear(); return result; }
        const auto decoded = EncodingConverter::decode(payload, e);
        if (!decoded) continue;
        if (!textLike(*decoded, e)) { nonTextDecode = true; continue; }
        if (e == Encoding::Utf8 || (!result.preferredEncoding && wideEvidence(payload, e))) result.preferredEncoding = e;
        // The plain decode has no path, so pass the codec for the script check.
        double score = CandidateScorer::score(Candidate{.text = *decoded, .path = {}}, e);
        if (!result.bomEncoding) {
            if (wide(e) && !wideEvidence(payload, e)) score -= 25;
            else if (e != Encoding::Utf8 && !wide(e)) score -= 6 + CandidateScorer::legacyPrior(e);
        }
        const auto anomalies = CandidateScorer::anomalies(*decoded);
        append({.text = *decoded, .encoding = e, .aliases = {e}, .repairPath = {}, .score = std::clamp(score, 0.0, 100.0), .reversible = true, .anomalies = anomalies});
        if (anomalies == 0) continue;
        // Once the UTF-8 reading has been rebuilt as damaged GBK, repairs of other readings only
        // re-encode its replacement characters (and are discarded below): skip the search.
        if (lossyFound) continue;
        // A UTF-16/32 reading without a BOM or structural evidence is already ranked
        // far down; most such readings are runs of rare Han characters (bytes "aa"
        // become 慡). Searching repairs inside them costs time and finds nothing.
        if (wide(e) && !result.bomEncoding && !wideEvidence(payload, e)) continue;
        if (decoded->size() > MojibakeAnalyzer::MaxInputBytes || decoded->toUtf8().size() > MojibakeAnalyzer::MaxInputBytes) {
            result.inverseRepairSkipped = true; continue;
        }
        if (searchedTexts.contains(*decoded)) continue;
        searchedTexts.insert(*decoded);
        const auto repaired = MojibakeAnalyzer::analyze(*decoded, cancel, progress);
        if (!repaired.likelyMojibake) continue;
        for (const auto& candidate : repaired.candidates) {
            if (candidate.path.isEmpty() || candidate.anomalies >= anomalies) continue;
            append({.text = candidate.text, .encoding = e, .aliases = {e}, .repairPath = candidate.path, .score = candidate.score, .reversible = candidate.reversible, .anomalies = candidate.anomalies, .evidence = candidate.evidence, .lossy = candidate.lossy});
            lossyFound = lossyFound || (!candidate.path.isEmpty() && candidate.path.last().lossy);
        }
    }
    if (cancelled(cancel)) { result.cancelled = true; result.candidates.clear(); return result; }
    // When no single encoding decodes a multi-line file cleanly, try line-by-line
    // mixed decoding (e.g., UTF-8 + GBK/Shift-JIS logs, source files, or CSVs).
    if (!forced && !result.bomEncoding && !lossyFound) {
        int bestSingleAnom = std::numeric_limits<int>::max();
        double bestSingleScore = -1.0;
        for (const auto& c : result.candidates) {
            bestSingleAnom = std::min(bestSingleAnom, c.anomalies);
            bestSingleScore = std::max(bestSingleScore, c.score);
        }
        if (bestSingleAnom > 0 && bestSingleScore < 90.0) {
            if (auto mixed = tryMixedLineDecode(payload, bestSingleAnom, !result.candidates.isEmpty(), cancel)) {
                append(std::move(*mixed));
            }
            if (cancelled(cancel)) { result.cancelled = true; result.candidates.clear(); return result; }
        }
    }
    if (result.candidates.isEmpty()) {
        result.invalidBom = result.bomEncoding.has_value() && !nonTextDecode;
        result.probablyBinary = nonTextDecode || (!result.bomEncoding && !forced);
    }
    // A clean-looking legacy decode must not hide damage in a structurally
    // valid UTF file. Preserve the byte evidence, then rank text repairs within
    // that encoding. This preference is explicitly reported, not certainty.
    if (result.preferredEncoding) {
        double best = -1;
        for (const auto& c : result.candidates) if (c.aliases.contains(*result.preferredEncoding)) best = std::max(best, c.score);
        if (best >= 0) for (auto& c : result.candidates)
            if (!c.aliases.contains(*result.preferredEncoding)) c.score = std::min(c.score, std::max(0.0, best - 8));
    }
    std::ranges::stable_sort(result.candidates, [](const auto& a, const auto& b) { return a.score > b.score; });
    // As in MojibakeAnalyzer: a lossy GBK reconstruction is the only candidate that
    // explains the replacement pattern; conversions of the debris merely look clean.
    const auto lossy = std::ranges::find_if(result.candidates, [](const auto& c) {
        return !c.repairPath.isEmpty() && c.repairPath.last().lossy;
    });
    if (lossy != result.candidates.end()) {
        std::rotate(result.candidates.begin(), lossy, lossy + 1);
        // Other repairs only re-encode the replacement characters; plain decodings stay as alternatives.
        result.candidates.removeIf([](const auto& c) { return !c.repairPath.isEmpty() && !c.repairPath.last().lossy; });
    }
    result.candidates = result.candidates.mid(0, 5);
    return result;
}
}
