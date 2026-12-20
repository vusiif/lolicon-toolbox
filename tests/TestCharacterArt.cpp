#include <QTest>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QBuffer>
#include <QImageReader>
#include "CharacterArt.h"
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
