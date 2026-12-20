#include "CharacterArt.h"
#include "util/CoreUtils.h"
#include <QtGlobal>
#include <QFile>
#include <QFileInfo>
#include <QGlyphRun>
#include <QImageReader>
#include <QPainter>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <QSet>
#include <algorithm>
#include <cmath>

static void initializeSarasaResource() { Q_INIT_RESOURCE(sarasa); }
namespace characterart {
namespace {
void drawToken(QPainter& painter, const QRawFont& font, const QString& text, const QPointF baseline) {
    const auto glyphs = font.glyphIndexesForString(text);
    const auto advances = font.advancesForGlyphIndexes(glyphs);
    QList<QPointF> positions; QPointF cursor;
    for (const auto& advance : advances) { positions.append(cursor); cursor += advance; }
    QGlyphRun run; run.setRawFont(font); run.setGlyphIndexes(glyphs); run.setPositions(positions);
    painter.drawGlyphRun(baseline, run);
}

bool shapeTokenStrict(const FontAsset& asset, const QString& token, const bool allowIdeographicSpace,
                      QTextLayout& layout, double& outAdvance) {
    if (!asset.valid() || token.isEmpty() || token.size() > 32 || asset.halfCell.width() <= 0) return false;
    for (const auto codepoint : token.toUcs4()) {
        const bool allowedSpace = codepoint == ' ' || (allowIdeographicSpace && codepoint == 0x3000);
        if (QChar::isSpace(codepoint) && !allowedSpace) return false;
        if (!asset.font.supportsCharacter(codepoint)) return false;
    }
    layout.setText(token);
    layout.setFont(asset.shapingFont);
    layout.beginLayout();
    const auto line = layout.createLine();
    layout.endLayout();
    if (!line.isValid()) return false;
    const double advance = line.horizontalAdvance();
    const auto expectedHead = asset.font.fontTable("head");
    for (const auto& run : layout.glyphRuns()) {
        if (run.rawFont().fontTable("head") != expectedHead) return false;
        for (const auto glyph : run.glyphIndexes()) {
            if (!glyph) return false;
        }
    }
    if (advance <= 0 || std::abs(advance / asset.halfCell.width() - std::round(advance / asset.halfCell.width())) > .05) {
        return false;
    }
    outAdvance = advance;
    return true;
}
}

double tileDensity(const QImage& tile) {
    if (tile.isNull() || tile.width() <= 0 || tile.height() <= 0) return 0.0;
    double ink = 0;
    for (int y = 0; y < tile.height(); ++y) {
        for (int x = 0; x < tile.width(); ++x) {
            ink += 1.0 - qGray(tile.pixel(x, y)) / 255.0;
        }
    }
    return ink / (tile.width() * tile.height());
}

QImage renderTile(const FontAsset& asset, const QString& token, const QSize cell, const bool allowIdeographicSpace) {
    if (!asset.valid() || cell.width() <= 0 || cell.height() <= 0) return {};
    QTextLayout layout;
    double advance = 0;
    if (!shapeTokenStrict(asset, token, allowIdeographicSpace, layout, advance)) return {};
    if (advance > cell.width() + 0.05 * asset.halfCell.width()) return {};
    const auto line = layout.lineAt(0);
    QImage image(cell, QImage::Format_RGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        painter.setPen(Qt::black);
        painter.setRenderHint(QPainter::TextAntialiasing);
        layout.draw(&painter, QPointF(0, asset.baseline - line.ascent()));
    }
    return image;
}

FontAsset loadFont(const QString& resource) {
    initializeSarasaResource();
    FontAsset asset;
    asset.font = QRawFont(resource, 20, QFont::PreferNoHinting);
    if (!asset.font.isValid() || asset.font.familyName() != QLatin1String(BundledFontFamily)) {
        asset.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "The bundled Sarasa Fixed SC font could not be loaded. No fallback font is used.");
        return asset;
    }
    // The same application resource is used for shaping full grapheme clusters.
    static const int fontId = QFontDatabase::addApplicationFont(QString::fromLatin1(BundledFontResource));
    if (fontId < 0) {
        asset.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "The bundled Sarasa Fixed SC font could not be loaded. No fallback font is used.");
        return asset;
    }
    asset.shapingFont = QFont(QString::fromLatin1(BundledFontFamily));
    asset.shapingFont.setPixelSize(20);
    asset.shapingFont.setHintingPreference(QFont::PreferNoHinting);
    asset.shapingFont.setStyleStrategy(QFont::NoFontMerging);
    const auto advance = asset.font.advancesForGlyphIndexes(asset.font.glyphIndexesForString("M"));
    if (advance.isEmpty()) {
        asset.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid Sarasa Fixed SC font metrics.");
        return asset;
    }
    asset.halfCell = QSize(static_cast<int>(std::ceil(advance.first().x())),
                           static_cast<int>(std::ceil(asset.font.ascent() + asset.font.descent() + asset.font.leading())));
    asset.cell = asset.halfCell;
    asset.baseline = static_cast<int>(std::ceil(asset.font.ascent()));
    if (asset.halfCell.width() <= 0 || asset.halfCell.height() <= 0) {
        asset.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid Sarasa Fixed SC font metrics.");
        return asset;
    }
    for (const QList<QPair<QString, QString>> sets{{"basic", " .:-=+*#%@"}, {"dense", " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~"}};
         const auto& [id, characters] : sets) {
        Palette palette; palette.id = id;
        for (const auto character : characters) {
            if (!asset.font.supportsCharacter(character)) {
                asset.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "The bundled Sarasa Fixed SC font does not support the built-in palette.");
                return asset;
            }
            const QString token(character);
            QImage image(asset.cell, QImage::Format_RGB32);
            image.fill(Qt::white);
            {
                QPainter painter(&image);
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setRenderHint(QPainter::TextAntialiasing);
                painter.setPen(Qt::black);
                drawToken(painter, asset.font, token, QPointF(0, asset.baseline));
            }
            palette.tokens.append({.text = token, .density = tileDensity(image)});
            asset.tiles.insert(token, image);
        }
        std::ranges::stable_sort(palette.tokens, [](const Token& a, const Token& b) {
            return a.density == b.density ? a.text < b.text : a.density < b.density;
        });
        asset.palettes.append(palette);
    }
    return asset;
}

CustomPalette calibrateCustom(const FontAsset& base, const QString& input, const bool includeSpace) {
    CustomPalette result; result.font = base; result.palette.id = "custom";
    if (!base.valid()) { result.error = base.error; return result; }
    if (input.size() > 2048) { result.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Custom characters exceed the 2048 UTF-16 unit limit."); return result; }
    if (QString::fromUtf8(input.toUtf8()) != input) { result.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid Unicode in custom characters."); return result; }
    QList<QString> tokens; QSet<QString> seen;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, input); finder.toStart(); int start = 0;
    for (int end = finder.toNextBoundary(); end >= 0; end = finder.toNextBoundary()) {
        const auto token = input.mid(start, end - start); start = end;
        if (seen.contains(token)) continue;
        seen.insert(token); tokens.append(token);
    }
    if (includeSpace && !seen.contains(" ")) tokens.append(" ");
    if (tokens.size() < 2 || tokens.size() > 128) { result.error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Use 2 to 128 distinct grapheme clusters, including the optional space."); return result; }
    QList<double> advances; double maxAdvance = base.halfCell.width();
    for (const auto& token : tokens) {
        QTextLayout layout;
        double advance = 0;
        if (!shapeTokenStrict(base, token, false, layout, advance)) {
            result.unsupported.append(token);
        }
        advances.append(advance);
        maxAdvance = std::max(maxAdvance, advance);
    }
    if (!result.unsupported.isEmpty()) return result;
    result.font.cell.setWidth(static_cast<int>(std::ceil(maxAdvance / base.halfCell.width())) * base.halfCell.width());
    result.font.tiles.clear();
    for (qsizetype i = 0; i < tokens.size(); ++i) {
        const QImage image = renderTile(base, tokens[i], result.font.cell, false);
        if (image.isNull()) { result.unsupported.append(tokens[i]); return result; }
        const int spaces = std::max(0, static_cast<int>(std::lround((result.font.cell.width() - advances[i]) / base.halfCell.width())));
        result.palette.tokens.append({.text = tokens[i], .density = tileDensity(image), .padding = QString(spaces, ' ')});
        result.font.tiles.insert(tokens[i], image);
    }
    std::ranges::stable_sort(result.palette.tokens, [](const Token& a, const Token& b) {
        return a.density == b.density ? a.text < b.text : a.density < b.density;
    });
    return result;
}

LoadedImage loadImage(const QString& path) {
    if (const QFileInfo info(path); !info.isFile() || info.size() <= 0 || info.size() > MaxFileBytes)
        return {.image = {}, .error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Select an existing PNG or JPEG file up to 32 MiB.")};
    QImageReader reader(path); reader.setAutoTransform(true);
    if (const auto format = reader.format().toLower(); format != "png" && format != "jpeg" && format != "jpg")
        return {.image = {}, .error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Only static PNG and JPEG images are supported.")};
    if (const auto size = reader.size(); !size.isValid() || size.width() > MaxDimension || size.height() > MaxDimension || static_cast<qint64>(size.width()) * size.height() > MaxSourcePixels)
        return {.image = {}, .error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Image exceeds the 8192-pixel dimension or 16-megapixel limit.")};
    // Decode under an explicit budget; autoTransform applies EXIF orientation.
    const auto image = reader.read();
    if (image.isNull()) return {.image = {}, .error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Image decoding failed. The file may be damaged.")};
    if (static_cast<qint64>(image.width()) * image.height() > MaxSourcePixels) return {.image = {}, .error = QT_TRANSLATE_NOOP("CharacterArtErrors", "Decoded image exceeds the pixel limit.")};
    return {.image = image, .error = {}};
}

int rowCount(const QSize image, const int columns, const QSize cell) {
    if (image.width() <= 0 || image.height() <= 0 || columns <= 0 || cell.width() <= 0 || cell.height() <= 0) return 0;
    const double rows = static_cast<double>(image.height()) / image.width() * columns * cell.width() / cell.height();
    if (rows > MaxRows + 0.5) return MaxRows + 1;
    return std::max(1, static_cast<int>(std::lround(rows)));
}

double adjustedLuminance(const QRgb pixel, const Options& options) {
    // Alpha is composited on white; transparent pixels do not become black ink.
    const double alpha = qAlpha(pixel) / 255.0;
    double light = (0.2126 * qRed(pixel) + 0.7152 * qGreen(pixel) + 0.0722 * qBlue(pixel)) / 255.0;
    light = light * alpha + 1 - alpha;
    light = (light + options.brightness - 0.5) * options.contrast + 0.5;
    if (options.inverted) light = 1 - light;
    return std::clamp(light, 0.0, 1.0);
}

Result generate(const QImage& image, const Options& options, const Palette& palette, const QSize cell, const std::shared_ptr<std::atomic_bool>& cancel) {
    const auto failure = [](const QString& error) { Result result; result.error = error; return result; };
    if (image.isNull() || image.width() > MaxDimension || image.height() > MaxDimension || static_cast<qint64>(image.width()) * image.height() > MaxSourcePixels) return failure(QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid or oversized image."));
    if (options.columns < 10 || options.columns > MaxColumns || !std::isfinite(options.brightness) || !std::isfinite(options.contrast) ||
        options.brightness < -1 || options.brightness > 1 || options.contrast < 0 || options.contrast > 3 || palette.tokens.size() < 2)
        return failure(QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid generation options or palette."));
    for (qsizetype i = 0; i < palette.tokens.size(); ++i) {
        if (const auto& token = palette.tokens[i]; token.text.isEmpty() || !std::isfinite(token.density) || token.density < 0 || token.density > 1 || (i && token.density < palette.tokens[i - 1].density)) return failure(QT_TRANSLATE_NOOP("CharacterArtErrors", "Invalid glyph palette."));
    }
    const auto rows = rowCount(image.size(), options.columns, cell);
    if (rows <= 0 || rows > MaxRows) return failure(QT_TRANSLATE_NOOP("CharacterArtErrors", "The image is too tall at this column count. Reduce the number of columns."));
    if (cancel && cancel->load()) return failure(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation cancelled."));
    QElapsedTimer timer; timer.start();
    // Smooth sampling after white compositing avoids fringes around transparent edges.
    QImage opaque(image.size(), QImage::Format_RGB32); opaque.fill(Qt::white);
    { QPainter painter(&opaque); painter.drawImage(0, 0, image); }
    const auto sampled = opaque.scaled(options.columns, rows, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    Result result; result.columns = options.columns; result.rows = rows; result.cells.reserve(rows * options.columns);
    for (int y = 0; y < rows; ++y) {
        if (cancel && cancel->load()) return failure(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation cancelled."));
        if (timer.elapsed() > 5000) return failure(QT_TRANSLATE_NOOP("CharacterArtErrors", "Generation timed out."));
        if (y) result.text += '\n';
        for (int x = 0; x < options.columns; ++x) {
            const auto index = static_cast<qsizetype>(std::lround((1 - adjustedLuminance(sampled.pixel(x, y), options)) * (palette.tokens.size() - 1)));
            const auto& token = palette.tokens[index];
            result.cells.append(token.text); result.text += token.text + token.padding;
        }
    }
    return result;
}

QImage render(const Result& result, const FontAsset& asset) {
    if (!asset.valid() || !result.success() || result.columns > MaxColumns || result.rows > MaxRows || result.cells.size() != result.columns * result.rows) return {};
    const QSize size(result.columns * asset.cell.width() + 2 * Padding, result.rows * asset.cell.height() + 2 * Padding);
    if (static_cast<qint64>(size.width()) * size.height() > 32 * 1024 * 1024) return {};
    QImage image(size, QImage::Format_RGB32); image.fill(Qt::white);
    QPainter painter(&image);
    QHash<QString, QImage> onDemandTiles;
    for (int y = 0; y < result.rows; ++y) {
        for (int x = 0; x < result.columns; ++x) {
            const auto& token = result.cells[y * result.columns + x];
            const QImage* tile = nullptr;
            if (const auto cached = asset.tiles.constFind(token); cached != asset.tiles.cend() && cached->size() == asset.cell) {
                tile = &(*cached);
            } else if (const auto local = onDemandTiles.constFind(token); local != onDemandTiles.cend()) {
                tile = &(*local);
            } else {
                QImage rendered = renderTile(asset, token, asset.cell, true);
                if (rendered.isNull()) return {};
                tile = &(*onDemandTiles.insert(token, std::move(rendered)));
            }
            painter.drawImage(Padding + x * asset.cell.width(), Padding + y * asset.cell.height(), *tile);
        }
    }
    return image;
}

bool saveNewFile(const QString& path, const QByteArray& bytes, QString& error) {
    const auto status = toolbox::saveBytesNewOnly(path, bytes);
    if (status == toolbox::SaveBytesStatus::Saved) return true;
    error = status == toolbox::SaveBytesStatus::WriteFailed
        ? QT_TRANSLATE_NOOP("CharacterArtErrors", "Could not write the output file.")
        : QT_TRANSLATE_NOOP("CharacterArtErrors", "Could not create a new output file. Choose a path that does not already exist.");
    return false;
}
}
