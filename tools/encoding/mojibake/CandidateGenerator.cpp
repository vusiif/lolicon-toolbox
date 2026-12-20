#include "CandidateGenerator.h"
#include "CandidateScorer.h"
#include "EscapeRecovery.h"
#include "MojibakeAnalyzer.h"
#include "text/ZhWordLm.h"
#include <QSet>
#include <QRegularExpression>
#include <QStringConverter>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace mojibake {
namespace {
struct WordLmHolder {
    toolbox::text::ZhWordTrie trie;
    bool loaded = false;
    WordLmHolder() { loaded = toolbox::text::loadZhWordTrie(trie); }
    quint32 lookup(const QChar* chars, const int len) const {
        if (!loaded || len <= 0) return 0;
        quint32 node = 0;
        for (int i = 0; i < len; ++i) {
            const quint16 target = chars[i].unicode();
            const quint32 begin = trie.firstChild[node];
            const quint32 end = begin + trie.childCount[node];
            const auto it = std::lower_bound(trie.nodeChar.begin() + begin, trie.nodeChar.begin() + end, target);
            if (it == trie.nodeChar.begin() + end || *it != target) return 0;
            node = static_cast<quint32>(it - trie.nodeChar.begin());
        }
        return trie.frequency[node];
    }
};
const WordLmHolder& wordLm() {
    static const WordLmHolder holder;
    return holder;
}

const std::array<bool, 128 * 256>& gbkValidPairs() {
    static const std::array<bool, 128 * 256> table = [] {
        std::array<bool, 128 * 256> t{};
        QStringDecoder dec(QStringLiteral("GBK"), QStringConverter::Flag::Stateless);
        if (!dec.isValid()) return t;
        for (int b0 = 0x81; b0 <= 0xfe; ++b0) {
            for (int b1 = 0x40; b1 <= 0xfe; ++b1) {
                if (b1 == 0x7f) continue;
                const char pair[2] = {static_cast<char>(b0), static_cast<char>(b1)};
                const QString s = dec.decode(QByteArrayView(pair, 2));
                if (dec.hasError()) {
                    dec = QStringDecoder(QStringLiteral("GBK"), QStringConverter::Flag::Stateless);
                } else if (s.size() == 1 && s[0] != QChar(0xfffd)) {
                    t[(b0 - 0x80) * 256 + b1] = true;
                }
            }
        }
        return t;
    }();
    return table;
}

bool causesGbkError(const unsigned char lead, const int nextSlot) {
    if (lead == 0x80 || lead == 0xff) return true;
    if (lead < 0x80) return false;
    if (nextSlot < 0) return true; // End of stream or followed by another hole.
    if (nextSlot < 0x40 || nextSlot == 0x7f || nextSlot == 0xff) return true;
    return !gbkValidPairs()[(lead - 0x80) * 256 + nextSlot];
}

bool isCommonCjkPunct(const char32_t u) {
    switch (u) {
    case 0x3001: case 0x3002: case 0x300a: case 0x300b: case 0x300c: case 0x300d:
    case 0x300e: case 0x300f: case 0x3010: case 0x3011: case 0x2014: case 0x2018:
    case 0x2019: case 0x201c: case 0x201d: case 0x2026: case 0x00b7: case 0xff01:
    case 0xff08: case 0xff09: case 0xff0c: case 0xff1a: case 0xff1b: case 0xff1f:
        return true;
    default: return false;
    }
}

bool isValidUtf8Seq(const unsigned char* b, const int len, char32_t& cp) {
    if (len == 1) {
        if (b[0] >= 0x80) return false;
        cp = b[0];
        return true;
    }
    if (len == 2) {
        if (b[0] < 0xc2 || b[0] > 0xdf || (b[1] & 0xc0) != 0x80) return false;
        cp = ((b[0] & 0x1fu) << 6) | (b[1] & 0x3fu);
        return cp >= 0xa0;
    }
    if (len == 3) {
        if (b[0] < 0xe0 || b[0] > 0xef || (b[1] & 0xc0) != 0x80 || (b[2] & 0xc0) != 0x80) return false;
        if (b[0] == 0xe0 && b[1] < 0xa0) return false;
        if (b[0] == 0xed && b[1] >= 0xa0) return false;
        cp = ((b[0] & 0x0fu) << 12) | ((b[1] & 0x3fu) << 6) | (b[2] & 0x3fu);
        return cp != 0xfffd && !(cp >= 0xe000 && cp <= 0xf8ff);
    }
    if (len == 4) {
        if (b[0] < 0xf0 || b[0] > 0xf4 || (b[1] & 0xc0) != 0x80 || (b[2] & 0xc0) != 0x80 || (b[3] & 0xc0) != 0x80) return false;
        if (b[0] == 0xf0 && b[1] < 0x90) return false;
        if (b[0] == 0xf4 && b[1] > 0x8f) return false;
        cp = ((b[0] & 0x07u) << 18) | ((b[1] & 0x3fu) << 12) | ((b[2] & 0x3fu) << 6) | (b[3] & 0x3fu);
        return cp <= 0x10ffffu;
    }
    return false;
}

struct HoleCand {
    QString text;
    double prior = 0.0;
};

struct HoleToken {
    QString exact;
    QList<HoleCand> cands;
    bool isHole = false;
    bool isUnrecoveredHole = false;
};

double candidateUnigramPrior(const QString& s, const char32_t cp, const bool hasKana, const bool hasHangul, const double physicsBonus) {
    double sc = physicsBonus;
    if (isCommonCjkPunct(cp)) {
        sc += 9.5;
    } else if (cp >= 0x3041 && cp <= 0x30ff) {
        sc += hasKana ? 6.0 : -3.5;
    } else if (cp >= 0xac00 && cp <= 0xd7a3) {
        sc += hasHangul ? 6.0 : -4.0;
    } else if (cp >= 0x00a0 && cp <= 0x024f) {
        sc += 2.0;
    } else if (s.size() == 1) {
        const quint32 freq = wordLm().lookup(s.constData(), 1);
        if (freq > 0) sc += std::log(static_cast<double>(freq) + 1.0);
        else if (CandidateScorer::rareCharacters(s) == 0) sc += 0.5;
    }
    if (CandidateScorer::rareCharacters(s) > 0) sc -= 8.5;
    return sc;
}

void resolveHoleCluster(std::vector<HoleToken>& tokens, const int start, const int end) {
    // Viterbi DP over [start, end) where each position is either fixed (1 choice) or a hole (<= 16 choices).
    // State at boundary p is simply best score up to p; words of length 1..4 enumerate combinations across holes in [p-len, p).
    const int n = end - start;
    if (n <= 0) return;
    constexpr double NegInf = -1e18;
    std::vector<double> dp(static_cast<size_t>(n + 1), NegInf);
    struct StepBack { int prev = -1; std::array<int, 4> choice{}; int len = 0; };
    std::vector<StepBack> back(static_cast<size_t>(n + 1));
    dp[0] = 0.0;

    const auto& lm = wordLm();
    for (int i = 0; i < n; ++i) {
        if (dp[static_cast<size_t>(i)] <= NegInf / 2) continue;
        const int maxLen = std::min(4, n - i);

        // Recursive enumeration over 1..maxLen positions (almost all are exact 1-choice; holes pruned to <= 16).
        QChar wordBuf[4];
        std::array<int, 4> curChoice{};
        auto dfs = [&](auto&& self, const int offset, const double priorSum, const int holeCount) -> void {
            if (offset > 0) {
                double score = dp[static_cast<size_t>(i)] + priorSum;
                if (offset >= 2) {
                    const quint32 wf = lm.lookup(wordBuf, offset);
                    if (wf == 0) {
                        // Only score multi-char spans that exist in ZhWordTrie.
                        goto extend;
                    }
                    score += static_cast<double>(offset) * 3.0 + std::log(static_cast<double>(wf) + 1.0);
                }
                if (score > dp[static_cast<size_t>(i + offset)]) {
                    dp[static_cast<size_t>(i + offset)] = score;
                    back[static_cast<size_t>(i + offset)] = {i, curChoice, offset};
                }
            }
        extend:
            if (offset >= maxLen) return;
            const auto& tok = tokens[static_cast<size_t>(start + i + offset)];
            if (!tok.isHole) {
                if (tok.exact.size() != 1) {
                    // Non-BMP or multi-codeunit literal: only allow as length-1 token.
                    if (offset == 0) {
                        curChoice[0] = -1;
                        if (dp[static_cast<size_t>(i)] > dp[static_cast<size_t>(i + 1)]) {
                            dp[static_cast<size_t>(i + 1)] = dp[static_cast<size_t>(i)];
                            back[static_cast<size_t>(i + 1)] = {i, curChoice, 1};
                        }
                    }
                    return;
                }
                wordBuf[offset] = tok.exact[0];
                curChoice[offset] = -1;
                self(self, offset + 1, priorSum, holeCount);
            } else {
                // Keep search bounded when multiple holes appear in the same 4-char window.
                const int limit = holeCount >= 1 ? std::min<int>(static_cast<int>(tok.cands.size()), 6)
                                                 : static_cast<int>(tok.cands.size());
                for (int c = 0; c < limit; ++c) {
                    const auto& cand = tok.cands[c];
                    if (cand.text.size() != 1) {
                        if (offset == 0) {
                            curChoice[0] = c;
                            const double sc = dp[static_cast<size_t>(i)] + cand.prior;
                            if (sc > dp[static_cast<size_t>(i + 1)]) {
                                dp[static_cast<size_t>(i + 1)] = sc;
                                back[static_cast<size_t>(i + 1)] = {i, curChoice, 1};
                            }
                        }
                        continue;
                    }
                    wordBuf[offset] = cand.text[0];
                    curChoice[offset] = c;
                    self(self, offset + 1, priorSum + cand.prior, holeCount + 1);
                }
            }
        };
        dfs(dfs, 0, 0.0, 0);
    }

    int pos = n;
    while (pos > 0) {
        const auto& b = back[static_cast<size_t>(pos)];
        if (b.prev < 0 || b.len <= 0) break;
        for (int k = 0; k < b.len; ++k) {
            auto& tok = tokens[static_cast<size_t>(start + b.prev + k)];
            if (tok.isHole && b.choice[k] >= 0 && b.choice[k] < tok.cands.size()) {
                tok.exact = tok.cands[b.choice[k]].text;
            }
        }
        pos = b.prev;
    }
    for (int p = start; p < end; ++p) {
        auto& tok = tokens[static_cast<size_t>(p)];
        if (tok.isHole && tok.exact.isEmpty() && !tok.cands.isEmpty()) tok.exact = tok.cands.first().text;
    }
}

void resolveAllHoleTokens(std::vector<HoleToken>& tokens) {
    const int n = static_cast<int>(tokens.size());
    int i = 0;
    while (i < n) {
        if (!tokens[static_cast<size_t>(i)].isHole) { ++i; continue; }
        int clusterStart = std::max(0, i - 3);
        int lastHole = i;
        int j = i + 1;
        while (j < n && j - lastHole <= 4 && j - clusterStart < 48) {
            if (tokens[static_cast<size_t>(j)].isHole) lastHole = j;
            ++j;
        }
        const int clusterEnd = std::min(n, lastHole + 4);
        resolveHoleCluster(tokens, clusterStart, clusterEnd);
        i = lastHole + 1;
    }
}

// Reconstruct bytes up to each damaged character, with exact hole recovery for
// Windows-1252's 5 undefined bytes and surviving-byte UTF-8 hole recovery for
// East Asian legacy codecs (GBK, GB18030, Big5, Shift-JIS, EUC-KR).
std::optional<QString> partialUtf8(const QString& text, const Encoding from, const Cancellation& cancel = {}) {
    const QString fromCodec = from == Encoding::Latin1 ? QStringLiteral("ISO-8859-1")
        : from == Encoding::ShiftJis ? QStringLiteral("Shift_JIS")
        : EncodingConverter::name(from);
    QStringEncoder fromEncoder(fromCodec, QStringConverter::Flag::Stateless);
    QStringDecoder fromDecoder(fromCodec, QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
    if (!fromEncoder.isValid() || !fromDecoder.isValid()) return {};

    const bool isCp1252 = (from == Encoding::Windows1252);
    const bool isGbkFamily = (from == Encoding::Gbk || from == Encoding::Gb18030);
    const bool allowZhHoleFill = isGbkFamily;

    std::vector<HoleToken> tokens;
    tokens.reserve(static_cast<size_t>(text.size()));
    std::vector<int> byteSlots;
    qsizetype validDecodedCount = 0, collapsedInvalid = 0, exactNonAscii = 0;
    bool hasKana = false, hasHangul = false;
    auto pushUnrecoveredHole = [&] {
        if (!tokens.empty() && tokens.back().isUnrecoveredHole) return;
        tokens.push_back({.exact = QString(QChar(0xfffd)), .isUnrecoveredHole = true});
        ++collapsedInvalid;
    };

    auto flushSlots = [&] {
        if (byteSlots.empty()) return;
        const size_t n = byteSlots.size();
        const size_t baseTokenIndex = tokens.size();

        if (isCp1252) {
            static constexpr std::array<unsigned char, 5> Cp1252Lost{0x81, 0x8d, 0x8f, 0x90, 0x9d};
            size_t i = 0;
            while (i < n) {
                const int s0 = byteSlots[i];
                if (s0 >= 0 && s0 < 0x80) {
                    tokens.push_back({.exact = QString(QChar(s0))});
                    ++validDecodedCount;
                    ++i;
                    continue;
                }
                int seqLen = 0;
                if (s0 >= 0xc2 && s0 <= 0xdf) seqLen = 2;
                else if (s0 >= 0xe0 && s0 <= 0xef) seqLen = 3;
                else if (s0 >= 0xf0 && s0 <= 0xf4) seqLen = 4;

                if (seqLen > 0 && i + static_cast<size_t>(seqLen) <= n) {
                    bool okCont = true;
                    int holes = 0;
                    for (int k = 1; k < seqLen; ++k) {
                        const int sk = byteSlots[i + static_cast<size_t>(k)];
                        if (sk == -1) ++holes;
                        else if (sk < 0x80 || sk > 0xbf) { okCont = false; break; }
                    }
                    if (okCont && holes == 0) {
                        unsigned char buf[4];
                        for (int k = 0; k < seqLen; ++k) buf[k] = static_cast<unsigned char>(byteSlots[i + static_cast<size_t>(k)]);
                        char32_t cp = 0;
                        if (isValidUtf8Seq(buf, seqLen, cp)) {
                            const QString s = QString::fromUcs4(&cp, 1);
                            tokens.push_back({.exact = s});
                            ++validDecodedCount;
                            if (cp >= 0x80) ++exactNonAscii;
                            if (cp >= 0x3041 && cp <= 0x30ff) hasKana = true;
                            if (cp >= 0xac00 && cp <= 0xd7a3) hasHangul = true;
                            i += static_cast<size_t>(seqLen);
                            continue;
                        }
                    } else if (okCont && holes > 0 && holes <= 3) {
                        QList<std::pair<QString, char32_t>> rawCands;
                        unsigned char buf[4];
                        buf[0] = static_cast<unsigned char>(s0);
                        auto enumHoles = [&](auto&& self, const int k) -> void {
                            if (k == seqLen) {
                                char32_t cp = 0;
                                if (isValidUtf8Seq(buf, seqLen, cp)) rawCands.append({QString::fromUcs4(&cp, 1), cp});
                                return;
                            }
                            const int sk = byteSlots[i + static_cast<size_t>(k)];
                            if (sk == -1) {
                                for (const unsigned char candByte : Cp1252Lost) {
                                    buf[k] = candByte;
                                    self(self, k + 1);
                                }
                            } else {
                                buf[k] = static_cast<unsigned char>(sk);
                                self(self, k + 1);
                            }
                        };
                        enumHoles(enumHoles, 1);
                        if (!rawCands.isEmpty()) {
                            HoleToken tok;
                            tok.isHole = true;
                            for (const auto& [str, cp] : rawCands) tok.cands.append({str, static_cast<double>(cp)});
                            tokens.push_back(std::move(tok));
                            ++validDecodedCount;
                            i += static_cast<size_t>(seqLen);
                            continue;
                        }
                    }
                }
                pushUnrecoveredHole();
                ++i;
            }
        } else {
            size_t i = 0;
            while (i < n) {
                const int s0 = byteSlots[i];
                if (s0 >= 0 && s0 < 0x80) {
                    tokens.push_back({.exact = QString(QChar(s0))});
                    ++validDecodedCount;
                    ++i;
                    continue;
                }
                // 1. Exact intact UTF-8 sequence (no holes).
                int seqLen = 0;
                if (s0 >= 0xc2 && s0 <= 0xdf) seqLen = 2;
                else if (s0 >= 0xe0 && s0 <= 0xef) seqLen = 3;
                else if (s0 >= 0xf0 && s0 <= 0xf4) seqLen = 4;

                if (seqLen > 0 && i + static_cast<size_t>(seqLen) <= n) {
                    bool allBytes = true;
                    unsigned char buf[4];
                    for (int k = 0; k < seqLen; ++k) {
                        const int sk = byteSlots[i + static_cast<size_t>(k)];
                        if (sk < 0) { allBytes = false; break; }
                        buf[k] = static_cast<unsigned char>(sk);
                    }
                    char32_t cp = 0;
                    if (allBytes && isValidUtf8Seq(buf, seqLen, cp)) {
                        tokens.push_back({.exact = QString::fromUcs4(&cp, 1)});
                        ++validDecodedCount;
                        if (cp >= 0x80) ++exactNonAscii;
                        if (cp >= 0x3041 && cp <= 0x30ff) hasKana = true;
                        if (cp >= 0xac00 && cp <= 0xd7a3) hasHangul = true;
                        i += static_cast<size_t>(seqLen);
                        continue;
                    }
                    // 1b. Shift_JIS unassigned single bytes (0x80, 0xA0) mapped by ICU to U+007F (-2).
                    if (from == Encoding::ShiftJis && !allBytes) {
                        static constexpr std::array<unsigned char, 2> SjisLost{0x80, 0xa0};
                        bool okSjisHole = true;
                        int sjisHoles = 0;
                        for (int k = 1; k < seqLen; ++k) {
                            const int sk = byteSlots[i + static_cast<size_t>(k)];
                            if (sk == -2) ++sjisHoles;
                            else if (sk < 0x80 || sk > 0xbf) { okSjisHole = false; break; }
                        }
                        if (okSjisHole && sjisHoles > 0) {
                            QList<QString> rawCands;
                            buf[0] = static_cast<unsigned char>(s0);
                            auto enumSjis = [&](auto&& self, const int k) -> void {
                                if (k == seqLen) {
                                    char32_t outCp = 0;
                                    if (isValidUtf8Seq(buf, seqLen, outCp)) rawCands.append(QString::fromUcs4(&outCp, 1));
                                    return;
                                }
                                const int sk = byteSlots[i + static_cast<size_t>(k)];
                                if (sk == -2) {
                                    for (const unsigned char candByte : SjisLost) {
                                        buf[k] = candByte;
                                        self(self, k + 1);
                                    }
                                } else {
                                    buf[k] = static_cast<unsigned char>(sk);
                                    self(self, k + 1);
                                }
                            };
                            enumSjis(enumSjis, 1);
                            if (!rawCands.isEmpty()) {
                                HoleToken tok;
                                tok.isHole = true;
                                for (const auto& str : rawCands) tok.cands.append({str, 0.0});
                                tokens.push_back(std::move(tok));
                                ++validDecodedCount;
                                i += static_cast<size_t>(seqLen);
                                continue;
                            }
                        }
                    }
                }

                // 2. GBK/GB18030 surviving-byte single-byte UTF-8 hole recovery:
                //    [b0, b1, -1], [b0, -1, b2], [-1, b1, b2], or 2-byte [b0, -1].
                //    Restricted to GBK/GB18030 where GBK pair-error physics and ZhWordLm apply;
                //    Big5/Shift-JIS/EUC-KR keep damaged regions as honest U+FFFD rather than fabricating guesses.
                if (allowZhHoleFill) {
                    auto addCandIfValid = [&](QList<std::tuple<QString, char32_t, double>>& out,
                                              const unsigned char* buf, const int len, const double physBonus) {
                        char32_t cp = 0;
                        if (isValidUtf8Seq(buf, len, cp)) out.append({QString::fromUcs4(&cp, 1), cp, physBonus});
                    };
                    QList<std::tuple<QString, char32_t, double>> rawCands;
                    size_t advance = 0;

                    if (s0 >= 0xe0 && s0 <= 0xef && i + 2 < n && byteSlots[i + 1] >= 0x80 && byteSlots[i + 1] <= 0xbf && byteSlots[i + 2] == -1) {
                        // Pattern [b0, b1, -1]: missing b2 in 0x80..0xBF
                        const int nextSlot = (i + 3 < n) ? byteSlots[i + 3] : -1;
                        unsigned char buf[3] = {static_cast<unsigned char>(s0), static_cast<unsigned char>(byteSlots[i + 1]), 0};
                        for (int b2 = 0x80; b2 <= 0xbf; ++b2) {
                            buf[2] = static_cast<unsigned char>(b2);
                            const double phys = (isGbkFamily && causesGbkError(buf[2], nextSlot)) ? 3.5 : 0.0;
                            addCandIfValid(rawCands, buf, 3, phys);
                        }
                        advance = 3;
                    } else if (s0 >= 0xe0 && s0 <= 0xef && i + 2 < n && byteSlots[i + 1] == -1 && byteSlots[i + 2] >= 0x80 && byteSlots[i + 2] <= 0xbf) {
                        // Pattern [b0, -1, b2]: missing b1 in 0x80..0xBF
                        unsigned char buf[3] = {static_cast<unsigned char>(s0), 0, static_cast<unsigned char>(byteSlots[i + 2])};
                        for (int b1 = 0x80; b1 <= 0xbf; ++b1) {
                            buf[1] = static_cast<unsigned char>(b1);
                            const double phys = (isGbkFamily && causesGbkError(buf[1], byteSlots[i + 2])) ? 4.0 : 0.0;
                            addCandIfValid(rawCands, buf, 3, phys);
                        }
                        advance = 3;
                    } else if (s0 == -1 && i + 2 < n && byteSlots[i + 1] >= 0x80 && byteSlots[i + 1] <= 0xbf && byteSlots[i + 2] >= 0x80 && byteSlots[i + 2] <= 0xbf) {
                        // Pattern [-1, b1, b2]: missing b0 in 0xE0..0xEF
                        unsigned char buf[3] = {0, static_cast<unsigned char>(byteSlots[i + 1]), static_cast<unsigned char>(byteSlots[i + 2])};
                        for (int b0 = 0xe0; b0 <= 0xef; ++b0) {
                            buf[0] = static_cast<unsigned char>(b0);
                            const double phys = (isGbkFamily && causesGbkError(buf[0], byteSlots[i + 1])) ? 3.5 : 0.0;
                            addCandIfValid(rawCands, buf, 3, phys);
                        }
                        advance = 3;
                    } else if (s0 >= 0xc2 && s0 <= 0xdf && i + 1 < n && byteSlots[i + 1] == -1) {
                        // Pattern [b0, -1]: 2-byte UTF-8 missing b1 in 0x80..0xBF
                        const int nextSlot = (i + 2 < n) ? byteSlots[i + 2] : -1;
                        unsigned char buf[2] = {static_cast<unsigned char>(s0), 0};
                        for (int b1 = 0x80; b1 <= 0xbf; ++b1) {
                            buf[1] = static_cast<unsigned char>(b1);
                            const double phys = (isGbkFamily && causesGbkError(buf[1], nextSlot)) ? 3.0 : 0.0;
                            addCandIfValid(rawCands, buf, 2, phys);
                        }
                        advance = 2;
                    }

                    if (advance > 0 && !rawCands.isEmpty()) {
                        HoleToken tok;
                        tok.isHole = true;
                        for (const auto& [str, cp, phys] : rawCands) {
                            tok.cands.append({str, phys});
                        }
                        tokens.push_back(std::move(tok));
                        ++validDecodedCount;
                        i += advance;
                        continue;
                    }
                }

                pushUnrecoveredHole();
                ++i;
            }
        }

        // Compute unigram priors now that hasKana/hasHangul are known for this run, and prune each hole to top 16.
        for (size_t t = baseTokenIndex; t < tokens.size(); ++t) {
            auto& tok = tokens[t];
            if (!tok.isHole) continue;
            for (auto& cand : tok.cands) {
                const auto ucs = cand.text.toUcs4();
                const char32_t cp = ucs.isEmpty() ? 0 : ucs.first();
                const double phys = isCp1252 ? 0.0 : cand.prior;
                cand.prior = candidateUnigramPrior(cand.text, cp, hasKana, hasHangul, phys);
            }
            std::ranges::stable_sort(tok.cands, [](const HoleCand& a, const HoleCand& b) { return a.prior > b.prior; });
            if (tok.cands.size() > 16) tok.cands.resize(16);
        }

        byteSlots.clear();
    };

    for (qsizetype i = 0; i < text.size(); ++i) {
        if (i % 256 == 0 && cancel && cancel->load()) return {};
        const auto length = text[i].isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate() ? 2 : 1;
        const QStringView character(text.constData() + i, length);
        i += length - 1;
        if (length == 1 && character[0] == QChar(0xfffd)) {
            byteSlots.push_back(-1);
            continue;
        }
        if (length == 1 && character[0] == QChar(0x001a)) {
            // ICU's IBM legacy converters (ibm-943 Shift_JIS, ibm-949 EUC-KR, ibm-950 Big5)
            // emit U+001A (SUB) for unassigned single bytes; in Shift_JIS those are specifically 0x80/0xA0.
            byteSlots.push_back(from == Encoding::ShiftJis ? -2 : -1);
            continue;
        }
        bool encoded = false;
        if (character.isValidUtf16()) {
            const QByteArray bytes = fromEncoder(character);
            if (fromEncoder.hasError()) {
                fromEncoder = QStringEncoder(fromCodec, QStringConverter::Flag::Stateless);
            } else {
                const QString restored = fromDecoder(bytes);
                if (fromDecoder.hasError()) {
                    fromDecoder = QStringDecoder(fromCodec, QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
                } else if (restored == character) {
                    for (const char b : bytes) byteSlots.push_back(static_cast<unsigned char>(b));
                    encoded = true;
                }
            }
        }
        if (!encoded) {
            flushSlots();
            tokens.push_back({.exact = character.toString()});
        }
    }
    flushSlots();

    // Require genuine intact non-ASCII UTF-8 evidence before filling holes or returning a result.
    const qsizetype effectiveTotal = validDecodedCount + collapsedInvalid;
    if (exactNonAscii < 2) return {};
    if (collapsedInvalid * 2 > effectiveTotal && !(exactNonAscii >= 4 && collapsedInvalid <= exactNonAscii * 2)) return {};

    resolveAllHoleTokens(tokens);

    QString result;
    result.reserve(text.size());
    for (const auto& tok : tokens) result += tok.exact;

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
            for (const auto kind : {EscapeKind::HtmlEntity, EscapeKind::JsonUnicode}) {
                if (cancel && cancel->load()) return all;
                if (kind == EscapeKind::HtmlEntity && !parent.text.contains(u'&')) continue;
                if (kind == EscapeKind::JsonUnicode && !parent.text.contains(QStringView(u"\\u"))) continue;
                const auto decoded = EscapeRecovery::decode(parent.text, kind);
                if (!decoded || seen.contains(decoded->text)) continue;
                Candidate candidate{.text = decoded->text, .path = parent.path};
                candidate.path.append(Transformation{.encodeAs = Encoding::Utf8, .decodeAs = Encoding::Utf8, .escape = kind});
                candidate.anomalies = CandidateScorer::anomalies(candidate.text);
                if (candidate.anomalies >= parent.anomalies) continue;
                candidate.reversible = decoded->reversible && parent.reversible;
                candidate.score = CandidateScorer::score(candidate);
                seen.insert(candidate.text);
                next.append(candidate);
                all.append(candidate);
                if (all.size() >= 100) { limited = true; return all; }
            }
            const auto cjk = std::ranges::count_if(parent.text, [](QChar c) {
                return c.unicode() >= 0x3400 && c.unicode() <= 0x9fff;
            });
            for (auto from : encodings) {
                if (cancel && cancel->load()) return all;
                // Encoding predominantly CJK text as UTF-8 and reading it as
                // a legacy codec creates fresh mojibake, rather than repairs it.
                // Likewise, re-encoding U+FFFD as UTF-8 (EF BF BD) into a legacy codec
                // merely fabricates 锟斤拷 / ï¿½ / 占쏙옙 debris.
                if (from == Encoding::Utf8 && (cjk > parent.text.size() / 2 || parent.text.contains(QChar(0xfffd)))) continue;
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
                         from == Encoding::Big5 || from == Encoding::ShiftJis || from == Encoding::EucKr ||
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
            if (existing.encodeAs == step.encodeAs && existing.decodeAs == step.decodeAs &&
                existing.partial == step.partial && existing.escape == step.escape) {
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
    if (step.escape != EscapeKind::None) {
        const auto decoded = EscapeRecovery::decode(text, step.escape);
        return decoded ? std::optional<QString>(decoded->text) : std::nullopt;
    }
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
