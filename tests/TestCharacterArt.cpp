#include <QTest>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include "CharacterArt.h"
#include "DensityLexicon.h"
#include "OfflineWordArt.h"
#include "ReadableLayout.h"
using namespace characterart;
namespace {
class TestCharacterArt : public QObject {
    Q_OBJECT
private slots:
    void customGraphemes() {
        const auto base = loadFont();
        const auto chinese = calibrateCustom(base, QStringLiteral("春夏秋冬春"), true);
        QVERIFY2(chinese.success(), qPrintable(chinese.error + chinese.unsupported.join("|")));
        QCOMPARE(chinese.palette.tokens.size(), 5);
        QCOMPARE(chinese.font.cell.width(), base.halfCell.width() * 2);
        QCOMPARE(chinese.font.cell, base.fullCell());
        QCOMPARE(chinese.palette.tokens.first().text, " ");
        const auto mixed = calibrateCustom(base, QStringLiteral("我爱Toolbox"), true);
        QVERIFY2(mixed.success(), qPrintable(mixed.error + mixed.unsupported.join("|")));
        bool padding = false;
        for (const auto& token : mixed.palette.tokens) {
            if (token.text == "T") { QCOMPARE(token.padding, QString(" ")); padding = true; }
        }
        QVERIFY(padding);
        const auto accent = calibrateCustom(base, QStringLiteral("e\u0301A"), true);
        QVERIFY2(accent.success(), qPrintable(accent.error + accent.unsupported.join("|")));
        QCOMPARE(accent.palette.tokens.size(), 3);
        QVERIFY(accent.font.tiles.contains(QStringLiteral("e\u0301")));
        const auto invalid = calibrateCustom(base, QStringLiteral("A\U0010ffff"), true);
        QVERIFY(!invalid.success());
        QCOMPARE(invalid.unsupported, QStringList{QStringLiteral("\U0010ffff")});
        QVERIFY(!calibrateCustom(base, "A", false).success());
        QVERIFY(!calibrateCustom(base, QString(2049, 'A'), true).success());
        QVERIFY(!calibrateCustom(base, QString(QChar(0xd800)), true).success());
        QString many;
        for (int i = 0; i < 129; ++i) many += QChar(0x4e00 + i);
        QVERIFY(!calibrateCustom(base, many, false).success());
        QVERIFY(!calibrateCustom(base, "A\nB", true).success());
        QImage image(100, 100, QImage::Format_RGB32); image.fill(Qt::gray);
        const auto result = generate(image, {}, mixed.palette, mixed.font.cell);
        QVERIFY(result.success());
        QCOMPARE(result.rows, rowCount(image.size(), 80, mixed.font.cell));
        QVERIFY(!render(result, mixed.font).isNull());
        const auto reordered = calibrateCustom(base, QStringLiteral("冬秋夏春"), true);
        for (int i = 0; i < chinese.palette.tokens.size(); ++i) {
            QCOMPARE(chinese.palette.tokens[i].text, reordered.palette.tokens[i].text);
            QCOMPARE(chinese.palette.tokens[i].density, reordered.palette.tokens[i].density);
        }
    }
    void onDemandFullWidthTiles() {
        auto asset = loadFont();
        QVERIFY2(asset.valid(), qPrintable(asset.error));
        asset.cell = asset.fullCell();
        asset.tiles.clear();

        const QString fullSpace(QChar(0x3000));
        const QImage spaceTile = renderTile(asset, fullSpace, asset.cell, true);
        QVERIFY(!spaceTile.isNull());
        QCOMPARE(spaceTile.size(), asset.cell);
        QCOMPARE(tileDensity(spaceTile), 0.0);

        const QImage lightTile = renderTile(asset, QStringLiteral("一"), asset.cell, true);
        const QImage heavyTile = renderTile(asset, QStringLiteral("繁"), asset.cell, true);
        QVERIFY(!lightTile.isNull() && !heavyTile.isNull());
        QVERIFY(tileDensity(lightTile) > 0.0);
        QVERIFY(tileDensity(heavyTile) > tileDensity(lightTile));

        Result grid;
        grid.columns = 3;
        grid.rows = 2;
        grid.cells = {fullSpace, QStringLiteral("一"), QStringLiteral("繁"),
                      QStringLiteral("，"), QStringLiteral("山"), QStringLiteral("。")};
        grid.text = QStringLiteral("　一繁\n，山。");
        const QImage rendered = render(grid, asset);
        QVERIFY(!rendered.isNull());
        QCOMPARE(rendered.size(), QSize(3 * asset.cell.width() + 2 * Padding, 2 * asset.cell.height() + 2 * Padding));
        QCOMPARE(rendered, render(grid, asset));

        // Unsupported characters must be rejected rather than falling back to a system font.
        Result bad = grid;
        bad.cells[0] = QStringLiteral("\U0010ffff");
        QVERIFY(render(bad, asset).isNull());
    }
    void readableGridAndSpans() {
        const auto asset = loadFont();
        QVERIFY(asset.valid());
        const QSize fullCell = asset.fullCell();

        // Black circle on white background: auto threshold should cleanly separate foreground.
        QImage circle(200, 200, QImage::Format_RGB32);
        circle.fill(Qt::white);
        {
            QPainter painter(&circle);
            painter.setBrush(Qt::black);
            painter.setPen(Qt::NoPen);
            painter.drawEllipse(50, 50, 100, 100);
        }
        LayoutOptions opt;
        opt.columns = 24;
        const auto grid = buildReadableGrid(circle, opt, fullCell);
        QVERIFY2(grid.valid(), qPrintable(grid.error));
        QCOMPARE(grid.columns, 24);
        QCOMPARE(grid.rows, rowCount(circle.size(), 24, fullCell));
        QVERIFY(grid.foregroundCells > 0 && grid.foregroundCells < grid.columns * grid.rows);
        QVERIFY(!grid.spans.isEmpty());
        int spanCells = 0;
        for (const Span& s : grid.spans) {
            QVERIFY(s.length > 0 && s.colStart >= 0 && s.colStart + s.length <= grid.columns);
            QCOMPARE(s.targetInk.size(), s.length);
            spanCells += s.length;
        }
        QCOMPARE(spanCells, grid.foregroundCells);

        // Denoise removes isolated 1-cell specks and bridges 1-cell horizontal interior gaps.
        QImage speckAndGap(20, 20, QImage::Format_RGB32);
        speckAndGap.fill(Qt::white);
        // Horizontal dark bar across y=10 with a 1-cell mid-gray gap at x=10
        for (int x = 3; x <= 16; ++x) speckAndGap.setPixel(x, 10, qRgb(20, 20, 20));
        speckAndGap.setPixel(10, 10, qRgb(220, 220, 220));
        // Isolated 1-cell black speck at (1, 1)
        speckAndGap.setPixel(1, 1, qRgb(0, 0, 0));

        LayoutOptions manual;
        manual.columns = 20;
        manual.autoThreshold = false;
        manual.blankThreshold = 0.80;
        manual.denoise = true;
        const auto denoised = buildReadableGrid(speckAndGap, manual, QSize(20, 20));
        QVERIFY(denoised.valid());
        QVERIFY(!denoised.mask[1 * 20 + 1]); // isolated speck removed
        QVERIFY(denoised.mask[10 * 20 + 10]); // 1-cell interior gap bridged

        // Solid white -> 0 foreground cells; solid black -> all cells foreground.
        QImage white(60, 60, QImage::Format_RGB32); white.fill(Qt::white);
        const auto whiteGrid = buildReadableGrid(white, opt, fullCell);
        QVERIFY(whiteGrid.valid());
        QCOMPARE(whiteGrid.foregroundCells, 0);

        QImage black(60, 60, QImage::Format_RGB32); black.fill(Qt::black);
        const auto blackGrid = buildReadableGrid(black, opt, fullCell);
        QVERIFY(blackGrid.valid());
        QCOMPARE(blackGrid.foregroundCells, blackGrid.columns * blackGrid.rows);

        // Invalid options & cancellation.
        auto cancel = std::make_shared<std::atomic_bool>(true);
        QVERIFY(!buildReadableGrid(circle, opt, fullCell, cancel).valid());
        LayoutOptions badOpt = opt;
        badOpt.columns = MaxReadableColumns + 1;
        QVERIFY(!buildReadableGrid(circle, badOpt, fullCell).valid());
    }
    void silhouetteTextAndRender() {
        auto asset = loadFont();
        QVERIFY(asset.valid());

        // Punctuation normalization and strict full-width glyph check.
        const auto norm = normalizeSimplifiedText(asset, QStringLiteral("春风,吹过!  山谷.\n\"清溪\"(如画)?"));
        QVERIFY2(norm.valid(), qPrintable(norm.error + norm.unsupported.join("|")));
        QCOMPARE(norm.tokens.join(QString()), QStringLiteral("春风，吹过！山谷。「清溪」（如画）？"));

        // Verify all allowed & mapped Chinese punctuation pass strict full-width shaping in Sarasa Fixed SC.
        const auto allPunct = normalizeSimplifiedText(asset, QStringLiteral("，。、；：！？“”‘’（）【】《》〈〉「」『』—…～·・－"));
        QVERIFY2(allPunct.valid(), qPrintable("Unsupported punctuation: " + allPunct.unsupported.join("|")));

        // ASCII letters, digits, and invalid Unicode must be rejected clearly.
        const auto rejected = normalizeSimplifiedText(asset, QStringLiteral("春风ABC123"));
        QVERIFY(!rejected.valid());
        QCOMPARE(rejected.unsupported, QStringList({"A", "B", "C", "1", "2", "3"}));
        QVERIFY(!normalizeSimplifiedText(asset, QStringLiteral("   \n\t　")).valid());
        QVERIFY(!normalizeSimplifiedText(asset, QString(MaxReadableTextUnits + 1, QChar(0x6625))).valid());

        // Generate silhouette with repeat vs no-repeat and avoidLeadingPunct.
        QImage box(80, 80, QImage::Format_RGB32);
        box.fill(Qt::white);
        {
            QPainter painter(&box);
            painter.fillRect(16, 16, 48, 48, Qt::black);
        }
        LayoutOptions lo;
        lo.columns = 16;
        const auto grid = buildReadableGrid(box, lo, asset.fullCell());
        QVERIFY(grid.valid() && grid.foregroundCells > 10);

        const auto shortText = normalizeSimplifiedText(asset, QStringLiteral("，山水。风月"));
        QVERIFY(shortText.valid());

        SilhouetteOptions repOpt{.repeatText = true, .avoidLeadingPunct = true};
        const auto repRes = generateSilhouette(grid, shortText, repOpt);
        QVERIFY2(repRes.success(), qPrintable(repRes.art.error));
        QCOMPARE(repRes.filledCells, grid.foregroundCells);
        QVERIFY(repRes.repeated);
        QVERIFY(!repRes.truncated);
        // First cell of the first span must not be leading comma.
        const Span& firstSpan = grid.spans.first();
        QCOMPARE(repRes.art.cells[firstSpan.row * grid.columns + firstSpan.colStart], QStringLiteral("山"));

        // Every row in TXT must have exact full-width column count.
        const auto lines = repRes.art.text.split('\n');
        QCOMPARE(lines.size(), grid.rows);
        for (const auto& line : lines) QCOMPARE(line.size(), grid.columns);

        // Render with fullCell and verify exact PNG dimensions.
        FontAsset fullFont = asset;
        fullFont.cell = asset.fullCell();
        fullFont.tiles.clear();
        const QImage rendered = render(repRes.art, fullFont);
        QVERIFY(!rendered.isNull());
        QCOMPARE(rendered.size(), QSize(grid.columns * fullFont.cell.width() + 2 * Padding,
                                        grid.rows * fullFont.cell.height() + 2 * Padding));

        // No-repeat mode stops after source characters and leaves remaining cells as U+3000.
        SilhouetteOptions noRepOpt{.repeatText = false, .avoidLeadingPunct = false};
        const auto noRepRes = generateSilhouette(grid, shortText, noRepOpt);
        QVERIFY(noRepRes.success());
        QCOMPARE(noRepRes.filledCells, shortText.tokens.size());
        QVERIFY(!noRepRes.repeated);
        QVERIFY(!noRepRes.truncated);

        // White image with 0 foreground must return a clean error.
        QImage blank(60, 60, QImage::Format_RGB32); blank.fill(Qt::white);
        const auto emptyGrid = buildReadableGrid(blank, lo, asset.fullCell());
        QVERIFY(!generateSilhouette(emptyGrid, shortText, repOpt).success());
    }
    void densityLexiconAndOfflineWordArt() {
        const auto asset = loadFont();
        QVERIFY(asset.valid());

        QElapsedTimer lexTimer;
        lexTimer.start();
        const auto lex = buildDensityLexicon(asset);
        const qint64 lexMs = lexTimer.elapsed();
        QVERIFY2(lex.valid(), qPrintable(lex.error));
        qInfo() << "Sarasa DensityLexicon build ms" << lexMs
                << "chars" << lex.chars.size()
                << "words" << lex.words.size()
                << "rawRange" << lex.minRawDensity << lex.maxRawDensity;
        QVERIFY(lex.chars.size() >= 3000);
        QVERIFY(lex.words.size() >= 15000);
        QCOMPARE(lex.punctuation.size(), 3);
        QVERIFY(lex.chars.contains(QChar(0x4E00))); // 一
        QVERIFY(lex.chars.contains(QChar(0x7E41))); // 繁
        QVERIFY(lex.chars.contains(QChar(0xFF0C))); // ，
        QVERIFY(lex.chars[QChar(0x7E41)].rawDensity > lex.chars[QChar(0x4E00)].rawDensity);
        QVERIFY(lex.chars[QChar(0x4E00)].rawDensity > lex.chars[QChar(0xFF0C)].rawDensity);

        const QList<double> sampleProfile{0.1, 0.3, 0.7, 0.9};
        for (int len = 1; len <= 4; ++len) {
            QVERIFY(!lex.candidatesForPattern(sampleProfile, 0, len, 12).isEmpty());
        }

        // Shaded sphere on white background: strong radial shading from light highlight to dark shadow.
        QImage sphere(240, 240, QImage::Format_RGB32);
        sphere.fill(Qt::white);
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < 240; ++x) {
                const double dx = (x - 120.0) / 96.0;
                const double dy = (y - 120.0) / 96.0;
                if (dx * dx + dy * dy <= 1.0) {
                    const double shade = std::clamp(0.12 + 0.68 * ((dx + dy + 2.0) / 4.0), 0.05, 0.80);
                    const int g = static_cast<int>(std::lround((1.0 - shade) * 255.0));
                    sphere.setPixel(x, y, qRgb(g, g, g));
                }
            }
        }
        LayoutOptions lo;
        lo.columns = 36;
        const auto grid = buildReadableGrid(sphere, lo, asset.fullCell());
        QVERIFY2(grid.valid(), qPrintable(grid.error));
        QVERIFY(grid.foregroundCells > 200);

        QElapsedTimer dpTimer;
        dpTimer.start();
        OfflineWordOptions wo{.fluency = 0.5, .repeatPenalty = 0.8, .allowPunctuation = true};
        const auto res = generateOfflineWordArt(grid, lex, wo);
        const qint64 dpMs = dpTimer.elapsed();
        QVERIFY2(res.success(), qPrintable(res.art.error));
        qInfo() << "OfflineWordArt sphere 36-col ms" << dpMs
                << "fgCells" << res.foregroundCells
                << "words" << res.wordCount
                << "uniqueWords" << res.uniqueWords
                << "multiCharRatio" << (100.0 * res.multiCharCells / res.foregroundCells)
                << "MAE" << res.meanAbsError
                << "corr" << res.correlation;

        const auto lines = res.art.text.split('\n');
        QCOMPARE(lines.size(), grid.rows);
        for (const auto& line : lines) QCOMPARE(line.size(), grid.columns);
        QVERIFY(res.correlation > 0.70);
        QVERIFY(res.meanAbsError < 0.20);
        QVERIFY(res.multiCharCells * 2 >= res.foregroundCells);
        QVERIFY(res.uniqueWords * 2 >= res.wordCount);

        // Deterministic output on repeated calls.
        const auto second = generateOfflineWordArt(grid, lex, wo);
        QCOMPARE(second.art.text, res.art.text);

        // On-demand rendering at fullCell produces valid PNG.
        FontAsset fullFont = asset;
        fullFont.cell = asset.fullCell();
        fullFont.tiles.clear();
        const QImage rendered = render(res.art, fullFont);
        QVERIFY(!rendered.isNull());
        QCOMPARE(rendered.size(), QSize(grid.columns * fullFont.cell.width() + 2 * Padding,
                                        grid.rows * fullFont.cell.height() + 2 * Padding));

        // Cancellation and invalid options.
        auto cancel = std::make_shared<std::atomic_bool>(true);
        QVERIFY(!generateOfflineWordArt(grid, lex, wo, cancel).success());
        OfflineWordOptions badWo = wo;
        badWo.fluency = 1.5;
        QVERIFY(!generateOfflineWordArt(grid, lex, badWo).success());
    }
    void fontAndDensity() {
        QElapsedTimer timer; timer.start();
        const auto asset = loadFont();
        QVERIFY2(asset.valid(), qPrintable(asset.error));
        qInfo() << "Sarasa Fixed SC calibration ms" << timer.elapsed()
                << "halfCell" << asset.halfCell << "fullCell" << asset.fullCell();
        QCOMPARE(asset.font.familyName(), QString::fromLatin1(BundledFontFamily));
        QCOMPARE(asset.cell, asset.halfCell);
        QCOMPARE(asset.fullCell().width(), asset.halfCell.width() * 2);
        const auto second = loadFont();
        QCOMPARE(asset.cell, second.cell);
        QCOMPARE(asset.palettes.size(), 2);
        for (int p = 0; p < asset.palettes.size(); ++p) {
            const auto& palette = asset.palettes[p]; double previous = -1;
            QCOMPARE(palette.tokens.first().text, " ");
            QCOMPARE(palette.tokens.first().density, 0.0);
            for (int i = 0; i < palette.tokens.size(); ++i) {
                const auto& token = palette.tokens[i];
                QVERIFY(token.density >= previous && token.density <= 1);
                QCOMPARE(token.density, second.palettes[p].tokens[i].density);
                previous = token.density;
                QVERIFY(asset.font.supportsCharacter(token.text[0]));
                QVERIFY(asset.tiles.contains(token.text));
            }
        }
        QVERIFY(!loadFont(":/missing-font.ttf").valid());
    }
    void aspectAndMapping() {
        const auto asset = loadFont(); QVERIFY(asset.valid());
        QCOMPARE(rowCount({100, 100}, 80, {10, 20}), 40);
        QCOMPARE(rowCount({200, 100}, 80, {10, 20}), 20);
        QCOMPARE(rowCount({100, 200}, 80, {10, 20}), 80);
        Options options; QCOMPARE(adjustedLuminance(qRgb(255, 255, 255), options), 1.0);
        QCOMPARE(adjustedLuminance(qRgba(0, 0, 0, 0), options), 1.0);
        options.brightness = 1; QCOMPARE(adjustedLuminance(qRgb(0, 0, 0), options), 1.0);
        options = {}; options.inverted = true; QCOMPARE(adjustedLuminance(qRgb(255, 255, 255), options), 0.0);
        options = {}; options.columns = 40;
        QImage gradient(40, 40, QImage::Format_RGB32);
        for (int y = 0; y < 40; ++y) for (int x = 0; x < 40; ++x) gradient.setPixel(x, y, qRgb(x * 255 / 39, x * 255 / 39, x * 255 / 39));
        const auto result = generate(gradient, options, asset.palettes[0], asset.cell);
        QVERIFY(result.success()); QCOMPARE(result.rows, rowCount(gradient.size(), 40, asset.cell));
        QCOMPARE(result.text.split('\n').size(), result.rows);
        for (const auto& row : result.text.split('\n')) QCOMPARE(row.size(), 40);
        QCOMPARE(result.cells.first(), asset.palettes[0].tokens.last().text); QCOMPARE(result.cells[39], " ");
        options.inverted = true; const auto inverse = generate(gradient, options, asset.palettes[0], asset.cell);
        QCOMPARE(inverse.cells.first(), " "); QCOMPARE(inverse.cells[39], asset.palettes[0].tokens.last().text);
        auto token = std::make_shared<std::atomic_bool>(true);
        const auto cancelled = generate(gradient, options, asset.palettes[0], asset.cell, token);
        QVERIFY(!cancelled.success()); QVERIFY(cancelled.cells.isEmpty());
        options.columns = 241; QVERIFY(!generate(gradient, options, asset.palettes[0], asset.cell).success());
        options.columns = 80; QImage tall(1, 8192, QImage::Format_RGB32); QVERIFY(!generate(tall, options, asset.palettes[0], asset.cell).success());
    }
    void imagesAndExports() {
        QTemporaryDir dir; QImage source(100, 100, QImage::Format_ARGB32); source.fill(Qt::transparent);
        for (const auto& format : {"png", "jpg"}) {
            const auto path = dir.filePath(QString("source.%1").arg(format)); QVERIFY(source.save(path, format));
            const auto loaded = loadImage(path); QVERIFY2(loaded.success(), qPrintable(loaded.error)); QCOMPARE(loaded.image.size(), source.size());
        }
        QVERIFY(!loadImage(dir.filePath("missing.png")).success());
        QFile oversized(dir.filePath("oversized.png")); QVERIFY(oversized.open(QIODevice::WriteOnly)); QVERIFY(oversized.resize(MaxFileBytes + 1)); oversized.close();
        QVERIFY(!loadImage(oversized.fileName()).success());
        QImage pixelHeavy(4097, 4096, QImage::Format_RGB32); pixelHeavy.fill(Qt::white);
        QVERIFY(pixelHeavy.save(dir.filePath("pixels.png"))); QVERIFY(!loadImage(dir.filePath("pixels.png")).success());
        QImage oriented(40, 20, QImage::Format_RGB32); oriented.fill(Qt::gray);
        QByteArray jpeg; QBuffer jpegBuffer(&jpeg); QVERIFY(jpegBuffer.open(QIODevice::WriteOnly)); QVERIFY(oriented.save(&jpegBuffer, "JPEG")); jpegBuffer.close();
        // APP1 EXIF: little-endian TIFF, orientation 6 (90 degrees clockwise).
        const auto exif = QByteArray::fromHex("ffe1002245786966000049492a0008000000010012010300010000000600000000000000");
        jpeg.insert(2, exif); QString orientationError; const auto orientationPath = dir.filePath("orientation.jpg");
        QVERIFY(saveNewFile(orientationPath, jpeg, orientationError)); const auto transformed = loadImage(orientationPath);
        QVERIFY2(transformed.success(), qPrintable(transformed.error)); QCOMPARE(transformed.image.size(), QSize(20, 40));
        QString error; const auto broken = dir.filePath("broken.png"); QVERIFY(saveNewFile(broken, "bad image", error)); QVERIFY(!loadImage(broken).success());
        QImage big(8193, 1, QImage::Format_RGB32); big.fill(Qt::white); QVERIFY(big.save(dir.filePath("wide.png"))); QVERIFY(!loadImage(dir.filePath("wide.png")).success());
        const auto asset = loadFont(); const auto result = generate(source, {}, asset.palettes[0], asset.cell);
        QVERIFY(result.success()); const auto output = render(result, asset); QVERIFY(!output.isNull());
        QCOMPARE(output.size(), QSize(result.columns * asset.cell.width() + 2 * Padding, result.rows * asset.cell.height() + 2 * Padding));
        QCOMPARE(output, render(result, asset));
        QByteArray png; QBuffer buffer(&png); QVERIFY(buffer.open(QIODevice::WriteOnly)); QVERIFY(output.save(&buffer, "PNG"));
        QCOMPARE(QImage::fromData(png).size(), output.size());
        const auto path = dir.filePath("art.txt"); QVERIFY(saveNewFile(path, result.text.toUtf8(), error));
        QVERIFY(!saveNewFile(path, "overwrite", error)); QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), result.text.toUtf8());
        QVERIFY(render(result, loadFont(":/missing.ttf")).isNull());
        QElapsedTimer timer; timer.start(); QImage large(2048, 2048, QImage::Format_RGB32); large.fill(Qt::gray);
        Options options; options.columns = 240; const auto measured = generate(large, options, asset.palettes[1], asset.cell); QVERIFY(measured.success());
        const auto rendered = render(measured, asset); QVERIFY(!rendered.isNull()); qInfo() << "2048 image + 240 columns generation/render ms" << timer.elapsed();
    }
};
}  // namespace
QTEST_MAIN(TestCharacterArt)
#include "TestCharacterArt.moc"
