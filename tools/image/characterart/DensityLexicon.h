#pragma once
#include "CharacterArt.h"
#include <QChar>
#include <QHash>
#include <QList>
#include <QString>
#include <QVector>
#include <array>

namespace characterart {

inline constexpr int DensityTierCount = 5;

struct CharDensity {
    QChar ch;
    double rawDensity = 0.0;
    double normDensity = 0.0;
    int tier = 0;
    bool isPunct = false;
};

struct WordEntry {
    QString text;
    double logFreq = 0.0;
    std::array<float, 4> normDensities{};
    std::array<quint8, 4> tiers{};
    quint8 length = 0;
};

struct DensityLexicon {
    QHash<QChar, CharDensity> chars;
    QVector<WordEntry> words;
    QVector<CharDensity> punctuation;
    // Tier-signature buckets for lengths 1..4 (sizes 5, 25, 125, 625).
    std::array<QVector<QVector<int>>, 4> buckets;
    double minRawDensity = 0.0;
    double maxRawDensity = 0.0;
    QString error;

    bool valid() const { return error.isEmpty() && !chars.isEmpty() && !words.isEmpty(); }
    static int tierForNormDensity(double norm);
    // Returns word indices sorted by frequency matching the target ink slice [start, start + len).
    QList<int> candidatesForPattern(const QList<double>& targetInk, int start, int len, int limit = 24) const;
};

// Must be called on the GUI thread because QRawFont glyph calibration uses Qt GUI font engines.
DensityLexicon buildDensityLexicon(const FontAsset& asset);

} // namespace characterart
