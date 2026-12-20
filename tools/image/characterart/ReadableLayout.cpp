#include "ReadableLayout.h"
#include <QElapsedTimer>
#include <QHash>
#include <QPainter>
#include <QSet>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <algorithm>
#include <array>
#include <cmath>

namespace characterart {
namespace {
double computeAutoBlankThreshold(const QVector<double>& luminance) {
    if (luminance.isEmpty()) return 0.85;
    std::array<int, 256> hist{};
    double sumAll = 0.0;
    double minL = 1.0, maxL = 0.0;
    for (const double l : luminance) {
        const int bin = std::clamp(static_cast<int>(std::lround(l * 255.0)), 0, 255);
        ++hist[static_cast<std::size_t>(bin)];
        sumAll += l;
        minL = std::min(minL, l);
        maxL = std::max(maxL, l);
    }
    const double meanAll = sumAll / static_cast<double>(luminance.size());
    // Nearly flat image: solid white stays blank, solid dark stays foreground.
    if (maxL - minL < 0.08) {
        return meanAll >= 0.90 ? 0.85 : 0.95;
    }

    const double total = static_cast<double>(luminance.size());
    double sumTotalBins = 0.0;
    for (int i = 0; i < 256; ++i) sumTotalBins += i * hist[static_cast<std::size_t>(i)];

    double wBg = 0.0;
    double sumBg = 0.0;
    double bestVar = -1.0;
    int bestBin = 216;
    for (int t = 0; t < 255; ++t) {
        wBg += hist[static_cast<std::size_t>(t)];
        if (wBg <= 0.0) continue;
        const double wFg = total - wBg;
        if (wFg <= 0.0) break;
        sumBg += t * hist[static_cast<std::size_t>(t)];
        const double mBg = sumBg / wBg;
        const double mFg = (sumTotalBins - sumBg) / wFg;
        const double diff = mBg - mFg;
        const double between = wBg * wFg * diff * diff;
        if (between > bestVar) {
            bestVar = between;
            bestBin = t;
        }
    }
    // Slight upward bias preserves mid-tone foreground detail against light backgrounds.
    const double otsu = (bestBin + 0.5) / 255.0;
    return std::clamp(otsu + 0.05, 0.25, 0.94);
}

bool isSimplifiedHan(const char32_t cp) {
    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF);
}

bool isAllowedFullWidthPunct(const char32_t cp) {
    switch (cp) {
    case 0x3001: // 、
    case 0x3002: // 。
    case 0x300A: // 《
    case 0x300B: // 》
    case 0x3008: // 〈
    case 0x3009: // 〉
    case 0x300C: // 「
    case 0x300D: // 」
    case 0x300E: // 『
    case 0x300F: // 』
    case 0x3010: // 【
    case 0x3011: // 】
    case 0x30FB: // ・
    case 0xFF01: // ！
    case 0xFF08: // （
    case 0xFF09: // ）
    case 0xFF0C: // ，
    case 0xFF0D: // －
    case 0xFF1A: // ：
    case 0xFF1B: // ；
    case 0xFF1F: // ？
    case 0xFF5E: // ～
        return true;
    default:
        return false;
    }
}

bool isLineStartForbiddenPunct(const QString& token) {
    if (token.size() != 1) return false;
    switch (token[0].unicode()) {
    case 0x3001: // 、
    case 0x3002: // 。
    case 0x300B: // 》
    case 0x3009: // 〉
    case 0x300D: // 」
    case 0x300F: // 』
    case 0x3011: // 】
    case 0x30FB: // ・
    case 0xFF01: // ！
    case 0xFF09: // ）
    case 0xFF0C: // ，
    case 0xFF1A: // ：
    case 0xFF1B: // ；
    case 0xFF1F: // ？
    case 0xFF5E: // ～
        return true;
    default:
        return false;
    }
}

// Normalize ASCII and East-Asian-Ambiguous half-width punctuation in Sarasa Fixed SC
// (such as “”‘’—…·, which have 500-unit half-width advance) to strict 1000-unit full-width glyphs.
QString mapToFullWidthPunctuation(const char32_t cp, bool& openDoubleQuote, bool& openSingleQuote) {
    switch (cp) {
    case ',': return QString(QChar(0xFF0C)); // ，
    case '.': return QString(QChar(0x3002)); // 。
    case ';': return QString(QChar(0xFF1B)); // ；
    case ':': return QString(QChar(0xFF1A)); // ：
    case '!': return QString(QChar(0xFF01)); // ！
    case '?': return QString(QChar(0xFF1F)); // ？
    case '(': return QString(QChar(0xFF08)); // （
    case ')': return QString(QChar(0xFF09)); // ）
    case '[': return QString(QChar(0x3010)); // 【
    case ']': return QString(QChar(0x3011)); // 】
    case '-':
    case 0x2014: // —
    case 0x2015: // ―
        return QString(QChar(0xFF0D)); // －
    case '~': return QString(QChar(0xFF5E)); // ～
    case 0x00B7: // ·
    case 0x2026: // …
        return QString(QChar(0x30FB)); // ・
    case 0x201C: return QString(QChar(0x300C)); // “ -> 「
    case 0x201D: return QString(QChar(0x300D)); // ” -> 」
    case 0x2018: return QString(QChar(0x300E)); // ‘ -> 『
    case 0x2019: return QString(QChar(0x300F)); // ’ -> 』
    case '"': {
        const QChar q = openDoubleQuote ? QChar(0x300C) : QChar(0x300D);
        openDoubleQuote = !openDoubleQuote;
        return QString(q);
    }
    case '\'': {
        const QChar q = openSingleQuote ? QChar(0x300E) : QChar(0x300F);
        openSingleQuote = !openSingleQuote;
        return QString(q);
    }
    default:
        return {};
    }
}

bool supportsFullWidthGlyph(const FontAsset& asset, const QString& token, const QByteArray& expectedHead) {
    if (token.isEmpty() || asset.halfCell.width() <= 0) return false;
    for (const auto cp : token.toUcs4()) {
        if (!asset.font.supportsCharacter(cp)) return false;
    }
    QTextLayout layout(token, asset.shapingFont);
    layout.beginLayout();
    const auto line = layout.createLine();
    layout.endLayout();
    if (!line.isValid()) return false;
    const double advance = line.horizontalAdvance();
    const double expectedFull = static_cast<double>(asset.fullCell().width());
    if (std::abs(advance - expectedFull) > 0.05 * asset.halfCell.width()) return false;
    const auto runs = layout.glyphRuns();
    if (runs.isEmpty()) return false;
    for (const auto& run : runs) {
        if (run.rawFont().fontTable("head") != expectedHead) return false;
        for (const auto glyph : run.glyphIndexes()) {
            if (!glyph) return false;
        }
    }
    return true;
}
}

ReadableGrid buildReadableGrid(const QImage& image, const LayoutOptions& options, const QSize fullCell,
                               const std::shared_ptr<std::atomic_bool>& cancel) {
    const auto fail = [](const QString& error) {
        ReadableGrid grid;
        grid.error = error;
        return grid;
    };
    if (image.isNull() || image.width() > MaxDimension || image.height() > MaxDimension ||
        static_cast<qint64>(image.width()) * image.height() > MaxSourcePixels) {
        return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid or oversized image."));
    }
    if (options.columns < MinReadableColumns || options.columns > MaxReadableColumns ||
        !std::isfinite(options.brightness) || !std::isfinite(options.contrast) ||
        !std::isfinite(options.blankThreshold) ||
        options.brightness < -1.0 || options.brightness > 1.0 ||
        options.contrast < 0.0 || options.contrast > 3.0 ||
        options.blankThreshold < 0.05 || options.blankThreshold > 0.98 ||
        fullCell.width() <= 0 || fullCell.height() <= 0) {
        return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid readable layout options."));
    }
    const int rows = rowCount(image.size(), options.columns, fullCell);
    if (rows <= 0 || rows > MaxRows) {
        return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "The image is too tall at this column count. Reduce the number of columns."));
    }
    if (cancel && cancel->load()) {
        return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation cancelled."));
    }

    QElapsedTimer timer;
    timer.start();
    QImage opaque(image.size(), QImage::Format_RGB32);
    opaque.fill(Qt::white);
    {
        QPainter painter(&opaque);
        painter.drawImage(0, 0, image);
    }
    const QImage sampled = opaque.scaled(options.columns, rows, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    const int totalCells = rows * options.columns;
    QVector<double> luminance(totalCells);
    ReadableGrid grid;
    grid.columns = options.columns;
    grid.rows = rows;
    grid.ink.resize(totalCells);
    grid.mask.resize(totalCells);

    const Options lumOptions{
        .columns = options.columns,
        .brightness = options.brightness,
        .contrast = options.contrast,
        .inverted = options.inverted
    };
    for (int y = 0; y < rows; ++y) {
        if (cancel && cancel->load()) return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation cancelled."));
        if (timer.elapsed() > 5000) return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation timed out."));
        for (int x = 0; x < options.columns; ++x) {
            const int idx = y * options.columns + x;
            const double l = adjustedLuminance(sampled.pixel(x, y), lumOptions);
            luminance[idx] = l;
            grid.ink[idx] = 1.0 - l;
        }
    }

    grid.usedThreshold = options.autoThreshold ? computeAutoBlankThreshold(luminance) : options.blankThreshold;
    int initialForeground = 0;
    for (int i = 0; i < totalCells; ++i) {
        const bool fg = luminance[i] < grid.usedThreshold;
        grid.mask[i] = fg;
        if (fg) ++initialForeground;
    }

    if (options.denoise && initialForeground > 0 && options.columns >= 4 && rows >= 3) {
        // Step 1: Bridge isolated 1-cell horizontal gaps inside foreground spans unless pure white.
        QVector<bool> bridged = grid.mask;
        const double bridgeLimit = std::min(0.98, grid.usedThreshold + 0.12);
        for (int y = 0; y < rows; ++y) {
            for (int x = 1; x + 1 < options.columns; ++x) {
                const int idx = y * options.columns + x;
                if (!grid.mask[idx] && grid.mask[idx - 1] && grid.mask[idx + 1] && luminance[idx] < bridgeLimit) {
                    bridged[idx] = true;
                }
            }
        }
        // Step 2: Remove isolated 1-cell specks with zero 4-connected foreground neighbors.
        QVector<bool> cleaned = bridged;
        int remaining = 0;
        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < options.columns; ++x) {
                const int idx = y * options.columns + x;
                if (!bridged[idx]) continue;
                const bool hasLeft = x > 0 && bridged[idx - 1];
                const bool hasRight = x + 1 < options.columns && bridged[idx + 1];
                const bool hasUp = y > 0 && bridged[idx - options.columns];
                const bool hasDown = y + 1 < rows && bridged[idx + options.columns];
                if (!hasLeft && !hasRight && !hasUp && !hasDown) {
                    cleaned[idx] = false;
                } else {
                    ++remaining;
                }
            }
        }
        // Never wipe out a tiny image that only had isolated foreground cells.
        grid.mask = remaining > 0 ? std::move(cleaned) : std::move(bridged);
    }

    double minFgInk = 1.0;
    double maxFgInk = 0.0;
    grid.foregroundCells = 0;
    for (int i = 0; i < totalCells; ++i) {
        if (!grid.mask[i]) continue;
        ++grid.foregroundCells;
        minFgInk = std::min(minFgInk, grid.ink[i]);
        maxFgInk = std::max(maxFgInk, grid.ink[i]);
    }
    const double inkRange = maxFgInk - minFgInk;

    for (int y = 0; y < rows; ++y) {
        int x = 0;
        while (x < options.columns) {
            if (!grid.mask[y * options.columns + x]) {
                ++x;
                continue;
            }
            const int start = x;
            while (x < options.columns && grid.mask[y * options.columns + x]) ++x;
            Span span;
            span.row = y;
            span.colStart = start;
            span.length = x - start;
            span.targetInk.reserve(span.length);
            for (int c = start; c < x; ++c) {
                const double raw = grid.ink[y * options.columns + c];
                const double norm = inkRange > 1e-6 ? std::clamp((raw - minFgInk) / inkRange, 0.0, 1.0) : 0.5;
                span.targetInk.append(norm);
            }
            grid.spans.append(std::move(span));
        }
    }
    return grid;
}

NormalizedText normalizeSimplifiedText(const FontAsset& asset, const QString& input) {
    NormalizedText result;
    if (!asset.valid()) {
        result.error = asset.error;
        return result;
    }
    if (input.size() > MaxReadableTextUnits) {
        result.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Readable text exceeds the 32,768 UTF-16 unit limit.");
        return result;
    }
    if (QString::fromUtf8(input.toUtf8()) != input) {
        result.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid Unicode in readable text.");
        return result;
    }

    const QByteArray expectedHead = asset.font.fontTable("head");
    QHash<QString, bool> glyphCache;
    QSet<QString> seenUnsupported;
    bool openDoubleQuote = true;
    bool openSingleQuote = true;

    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, input);
    finder.toStart();
    int start = 0;
    for (int end = finder.toNextBoundary(); end >= 0; end = finder.toNextBoundary()) {
        const QString rawToken = input.mid(start, end - start);
        start = end;
        if (rawToken.isEmpty()) continue;

        const auto codepoints = rawToken.toUcs4();
        // Skip all whitespace (newlines, tabs, half-width and full-width spaces).
        if (codepoints.size() == 1 && QChar::isSpace(codepoints[0])) continue;

        QString normalized = rawToken;
        if (codepoints.size() == 1) {
            if (const QString mapped = mapToFullWidthPunctuation(codepoints[0], openDoubleQuote, openSingleQuote); !mapped.isEmpty()) {
                normalized = mapped;
            }
        }

        const auto normCps = normalized.toUcs4();
        const bool categoryOk = normCps.size() == 1 && (isSimplifiedHan(normCps[0]) || isAllowedFullWidthPunct(normCps[0]));
        bool ok = categoryOk;
        if (ok) {
            const auto cached = glyphCache.constFind(normalized);
            if (cached != glyphCache.cend()) {
                ok = *cached;
            } else {
                ok = supportsFullWidthGlyph(asset, normalized, expectedHead);
                glyphCache.insert(normalized, ok);
            }
        }

        if (!ok) {
            if (!seenUnsupported.contains(rawToken)) {
                seenUnsupported.insert(rawToken);
                result.unsupported.append(rawToken);
            }
            continue;
        }
        result.tokens.append(normalized);
    }

    if (!result.unsupported.isEmpty()) {
        result.tokens.clear();
        return result;
    }
    if (result.tokens.isEmpty()) {
        result.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Enter Simplified Chinese text to fill the silhouette.");
        return result;
    }
    return result;
}

SilhouetteResult generateSilhouette(const ReadableGrid& grid, const NormalizedText& text, const SilhouetteOptions& options) {
    SilhouetteResult out;
    const auto fail = [&](const QString& error) {
        out.art.error = error;
        return out;
    };
    if (!grid.valid()) return fail(grid.error.isEmpty() ? QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid readable grid.") : grid.error);
    if (!text.valid()) return fail(text.error.isEmpty() ? QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid readable text.") : text.error);
    if (grid.foregroundCells <= 0 || grid.spans.isEmpty()) {
        return fail(QT_TRANSLATE_NOOP("CharacterArtErrors", "No foreground area detected. Adjust the blank threshold or invert the image."));
    }

    out.foregroundCells = grid.foregroundCells;
    out.sourceCharacters = static_cast<int>(text.tokens.size());
    out.usedThreshold = grid.usedThreshold;

    const int totalCells = grid.rows * grid.columns;
    out.art.columns = grid.columns;
    out.art.rows = grid.rows;
    out.art.cells = QList<QString>(totalCells, QString(FullWidthSpace));

    const qsizetype count = text.tokens.size();
    qsizetype cursor = 0;
    bool exhausted = false;

    for (const Span& span : grid.spans) {
        if (exhausted) break;
        for (int k = 0; k < span.length; ++k) {
            if (cursor >= count) {
                if (!options.repeatText) {
                    exhausted = true;
                    break;
                }
                cursor = 0;
                out.repeated = true;
            }
            if (k == 0 && options.avoidLeadingPunct) {
                qsizetype skipped = 0;
                while (skipped < count && isLineStartForbiddenPunct(text.tokens[cursor])) {
                    ++cursor;
                    ++skipped;
                    if (cursor >= count) {
                        if (!options.repeatText) {
                            exhausted = true;
                            break;
                        }
                        cursor = 0;
                        out.repeated = true;
                    }
                }
                if (exhausted) break;
            }
            out.art.cells[span.row * grid.columns + span.colStart + k] = text.tokens[cursor++];
            ++out.filledCells;
        }
    }

    out.truncated = !out.repeated && !exhausted && cursor < count;

    out.art.text.reserve(totalCells + grid.rows);
    for (int y = 0; y < grid.rows; ++y) {
        if (y) out.art.text += '\n';
        for (int x = 0; x < grid.columns; ++x) {
            out.art.text += out.art.cells[y * grid.columns + x];
        }
    }
    return out;
}
}
