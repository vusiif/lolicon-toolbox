#pragma once
#include "DensityLexicon.h"
#include "ReadableLayout.h"

namespace characterart {

struct OfflineWordOptions {
    double fluency = 0.5;       // [0.0, 1.0]: 0 favors pixel fidelity, 1 favors fluent 2-4 char words
    double repeatPenalty = 0.8; // >= 0: discourages repeating the same words across the image
    bool allowPunctuation = true;
};

struct OfflineWordResult {
    Result art;
    int foregroundCells = 0;
    int wordCount = 0;
    int multiCharCells = 0;
    int uniqueWords = 0;
    double meanAbsError = 0.0;
    double correlation = 0.0;
    double usedThreshold = 0.0;
    bool success() const { return art.success(); }
};

// Pure computation: safe to run on a worker thread.
OfflineWordResult generateOfflineWordArt(const ReadableGrid& grid, const DensityLexicon& lexicon,
                                         const OfflineWordOptions& options = {},
                                         const std::shared_ptr<std::atomic_bool>& cancel = {});

} // namespace characterart
