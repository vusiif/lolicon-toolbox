#pragma once
#include "CharacterArt.h"
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

namespace characterart {
inline constexpr int MinReadableColumns = 12;
inline constexpr int MaxReadableColumns = 80;
inline constexpr int DefaultReadableColumns = 36;
inline constexpr int MaxReadableTextUnits = 32768;
inline constexpr QChar FullWidthSpace = QChar(0x3000);

struct Span {
    int row = 0;
    int colStart = 0;
    int length = 0;
    QList<double> targetInk; // normalized [0, 1] ink across foreground cells
};

struct LayoutOptions {
    int columns = DefaultReadableColumns;
    double brightness = 0.0;
    double contrast = 1.0;
    bool inverted = false;
    bool autoThreshold = true;
    double blankThreshold = 0.85; // luminance >= threshold becomes U+3000 blank
    bool denoise = true;
};

struct ReadableGrid {
    int columns = 0;
    int rows = 0;
    int foregroundCells = 0;
    double usedThreshold = 0.0;
    QVector<bool> mask;
    QVector<double> ink; // raw adjusted ink (1 - luminance) in [0, 1]
    QList<Span> spans;
    QString error;
    bool valid() const { return error.isEmpty() && columns > 0 && rows > 0; }
};

struct NormalizedText {
    QStringList tokens;
    QStringList unsupported;
    QString error;
    bool valid() const { return error.isEmpty() && unsupported.isEmpty() && !tokens.isEmpty(); }
};

struct SilhouetteOptions {
    bool repeatText = true;
    bool avoidLeadingPunct = true;
};

struct SilhouetteResult {
    Result art;
    int foregroundCells = 0;
    int filledCells = 0;
    int sourceCharacters = 0;
    double usedThreshold = 0.0;
    bool truncated = false;
    bool repeated = false;
    bool success() const { return art.success(); }
};

// Pure computation: safe to run on a worker thread.
ReadableGrid buildReadableGrid(const QImage& image, const LayoutOptions& options, QSize fullCell,
                               const std::shared_ptr<std::atomic_bool>& cancel = {});

// Must be called on the GUI thread because strict shaping uses QRawFont / QTextLayout.
NormalizedText normalizeSimplifiedText(const FontAsset& asset, const QString& input);

// Pure computation: safe to run on a worker thread.
SilhouetteResult generateSilhouette(const ReadableGrid& grid, const NormalizedText& text,
                                    const SilhouetteOptions& options = {});
}
