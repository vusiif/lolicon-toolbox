#include "DensityLexicon.h"
#include "text/ZhWordLm.h"
#include <QGlyphRun>
#include <QPainter>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace characterart {
namespace {
constexpr int MaxLexiconChars = 3500;
constexpr quint32 MinWordFrequency = 100;
constexpr int MaxWordsPerBucket = 48;

double measureSingleGlyphRawDensity(const FontAsset& asset, const QChar ch, QImage& buffer) {
    buffer.fill(Qt::white);
    const QString text(ch);
    const auto glyphs = asset.font.glyphIndexesForString(text);
    if (glyphs.size() != 1 || glyphs[0] == 0) return -1.0;
    const auto advances = asset.font.advancesForGlyphIndexes(glyphs);
    if (advances.isEmpty()) return -1.0;
    const double expectedFull = static_cast<double>(asset.fullCell().width());
    if (std::abs(advances[0].x() - expectedFull) > 0.05 * asset.halfCell.width()) return -1.0;

    QGlyphRun run;
    run.setRawFont(asset.font);
    run.setGlyphIndexes(glyphs);
    run.setPositions({QPointF(0.0, 0.0)});
    {
        QPainter painter(&buffer);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setPen(Qt::black);
        painter.drawGlyphRun(QPointF(0.0, static_cast<double>(asset.baseline)), run);
    }
    return tileDensity(buffer);
}

int signatureForTiers(const std::array<quint8, 4>& tiers, const int len) {
    int sig = 0;
    for (int i = 0; i < len; ++i) sig = sig * DensityTierCount + tiers[static_cast<std::size_t>(i)];
    return sig;
}
} // namespace

int DensityLexicon::tierForNormDensity(const double norm) {
    const double clamped = std::clamp(norm, 0.0, 1.0);
    return std::clamp(static_cast<int>(std::floor(clamped * DensityTierCount)), 0, DensityTierCount - 1);
}

QList<int> DensityLexicon::candidatesForPattern(const QList<double>& targetInk, const int start, const int len, const int limit) const {
    QList<int> out;
    if (!valid() || len < 1 || len > 4 || start < 0 || start + len > targetInk.size() || limit <= 0) return out;

    std::array<quint8, 4> baseTiers{};
    for (int i = 0; i < len; ++i) {
        baseTiers[static_cast<std::size_t>(i)] = static_cast<quint8>(tierForNormDensity(targetInk[start + i]));
    }
    const auto& table = buckets[static_cast<std::size_t>(len - 1)];
    QSet<int> seen;

    auto appendBucket = [&](const int sig) {
        if (sig < 0 || sig >= table.size()) return;
        for (const int idx : table[sig]) {
            if (out.size() >= limit) return;
            if (!seen.contains(idx)) {
                seen.insert(idx);
                out.append(idx);
            }
        }
    };

    // Exact tier-signature match first.
    appendBucket(signatureForTiers(baseTiers, len));

    // If sparse, expand to 1-tier Hamming-1 neighbors prioritizing closer fractional boundaries.
    if (out.size() < limit) {
        for (int pos = 0; pos < len && out.size() < limit; ++pos) {
            const int orig = baseTiers[static_cast<std::size_t>(pos)];
            const double scaled = std::clamp(targetInk[start + pos], 0.0, 1.0) * DensityTierCount - orig;
            const int firstDir = scaled >= 0.5 ? 1 : -1;
            for (const int dir : {firstDir, -firstDir}) {
                const int nextTier = orig + dir;
                if (nextTier < 0 || nextTier >= DensityTierCount) continue;
                auto neighbor = baseTiers;
                neighbor[static_cast<std::size_t>(pos)] = static_cast<quint8>(nextTier);
                appendBucket(signatureForTiers(neighbor, len));
                if (out.size() >= limit) break;
            }
        }
    }

    // For 1-char words, always guarantee non-empty fallback by scanning remaining tiers outward.
    if (out.isEmpty() && len == 1) {
        const int orig = baseTiers[0];
        for (int dist = 1; dist < DensityTierCount && out.size() < limit; ++dist) {
            if (orig - dist >= 0) appendBucket(orig - dist);
            if (orig + dist < DensityTierCount) appendBucket(orig + dist);
        }
    }
    return out;
}

DensityLexicon buildDensityLexicon(const FontAsset& asset) {
    DensityLexicon lex;
    if (!asset.valid()) {
        lex.error = asset.error;
        return lex;
    }

    toolbox::text::ZhWordTrie trie;
    if (!toolbox::text::loadZhWordTrie(trie)) {
        lex.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Could not load the bundled Chinese word frequency model.");
        return lex;
    }

    const auto rawWords = toolbox::text::extractZhWords(trie, 1, 4, MinWordFrequency);
    if (rawWords.isEmpty()) {
        lex.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "The bundled Chinese word frequency model is empty.");
        return lex;
    }

    // Rank characters by total frequency mass across high-frequency words and keep top 3,500.
    QHash<QChar, quint64> charMass;
    for (const auto& entry : rawWords) {
        for (const QChar ch : entry.text) {
            charMass[ch] += entry.frequency;
        }
    }
    QList<QPair<QChar, quint64>> rankedChars;
    rankedChars.reserve(charMass.size());
    for (auto it = charMass.cbegin(); it != charMass.cend(); ++it) {
        rankedChars.append({it.key(), it.value()});
    }
    std::ranges::sort(rankedChars, [](const auto& a, const auto& b) {
        return a.second == b.second ? a.first < b.first : a.second > b.second;
    });

    QImage buffer(asset.fullCell(), QImage::Format_RGB32);
    QVector<double> hanRawDensities;
    hanRawDensities.reserve(MaxLexiconChars);

    for (const auto& [ch, mass] : rankedChars) {
        Q_UNUSED(mass);
        if (lex.chars.size() >= MaxLexiconChars) break;
        if (!asset.font.supportsCharacter(ch.unicode())) continue;
        const double raw = measureSingleGlyphRawDensity(asset, ch, buffer);
        if (raw <= 0.0) continue;
        lex.chars.insert(ch, CharDensity{.ch = ch, .rawDensity = raw, .normDensity = 0.0, .tier = 0, .isPunct = false});
        hanRawDensities.append(raw);
    }

    if (hanRawDensities.size() < 200) {
        lex.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Too few Simplified Chinese glyphs could be calibrated.");
        return lex;
    }

    // Calibrate robust [p01, p99] density range of Han characters so normDensity spans [0, 1].
    std::ranges::sort(hanRawDensities);
    const qsizetype p01Idx = std::max<qsizetype>(0, hanRawDensities.size() / 100);
    const qsizetype p99Idx = std::min<qsizetype>(hanRawDensities.size() - 1, hanRawDensities.size() * 99 / 100);
    lex.minRawDensity = hanRawDensities[p01Idx];
    lex.maxRawDensity = hanRawDensities[p99Idx];
    const double span = std::max(1e-6, lex.maxRawDensity - lex.minRawDensity);

    for (auto it = lex.chars.begin(); it != lex.chars.end(); ++it) {
        const double norm = std::clamp((it->rawDensity - lex.minRawDensity) / span, 0.0, 1.0);
        it->normDensity = norm;
        it->tier = DensityLexicon::tierForNormDensity(norm);
    }

    // Calibrate core full-width Chinese punctuation marks (naturally ultra-light).
    for (const QChar punct : {QChar(0xFF0C), QChar(0x3002), QChar(0x3001)}) { // ，。、
        if (!asset.font.supportsCharacter(punct.unicode())) continue;
        const double raw = measureSingleGlyphRawDensity(asset, punct, buffer);
        if (raw <= 0.0) continue;
        const double norm = std::clamp((raw - lex.minRawDensity) / span, 0.0, 1.0);
        const CharDensity cd{.ch = punct, .rawDensity = raw, .normDensity = norm, .tier = DensityLexicon::tierForNormDensity(norm), .isPunct = true};
        lex.chars.insert(punct, cd);
        lex.punctuation.append(cd);
    }

    // Build word entries and tier-signature buckets (5, 25, 125, 625).
    int bucketCount = DensityTierCount;
    for (int lenIdx = 0; lenIdx < 4; ++lenIdx) {
        lex.buckets[static_cast<std::size_t>(lenIdx)].resize(bucketCount);
        bucketCount *= DensityTierCount;
    }

    lex.words.reserve(rawWords.size());
    for (const auto& entry : rawWords) {
        const int len = static_cast<int>(entry.text.size());
        if (len < 1 || len > 4) continue;
        bool allCalibrated = true;
        WordEntry word;
        word.text = entry.text;
        word.logFreq = std::log(static_cast<double>(entry.frequency));
        word.length = static_cast<quint8>(len);
        for (int i = 0; i < len; ++i) {
            const auto it = lex.chars.constFind(entry.text[i]);
            if (it == lex.chars.cend() || it->isPunct) {
                allCalibrated = false;
                break;
            }
            word.normDensities[static_cast<std::size_t>(i)] = static_cast<float>(it->normDensity);
            word.tiers[static_cast<std::size_t>(i)] = static_cast<quint8>(it->tier);
        }
        if (!allCalibrated) continue;
        const int wordIndex = static_cast<int>(lex.words.size());
        lex.words.append(word);
        const int sig = signatureForTiers(word.tiers, len);
        lex.buckets[static_cast<std::size_t>(len - 1)][sig].append(wordIndex);
    }

    // Sort each bucket by descending frequency (deterministic text tie-break) and cap size.
    for (int lenIdx = 0; lenIdx < 4; ++lenIdx) {
        for (auto& bucket : lex.buckets[static_cast<std::size_t>(lenIdx)]) {
            std::ranges::sort(bucket, [&](const int a, const int b) {
                if (lex.words[a].logFreq != lex.words[b].logFreq) return lex.words[a].logFreq > lex.words[b].logFreq;
                return lex.words[a].text < lex.words[b].text;
            });
            if (bucket.size() > MaxWordsPerBucket) bucket.resize(MaxWordsPerBucket);
        }
    }

    if (lex.words.isEmpty()) {
        lex.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "No calibrated Simplified Chinese words were built.");
    }
    return lex;
}

} // namespace characterart
