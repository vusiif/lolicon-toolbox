#include <QTest>
#include <QBuffer>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QImage>
#include <QImageReader>
#include <QPainter>

#include "ImageCarrier.h"

using namespace carrier;

namespace {

class TestImageCarrier : public QObject {
    Q_OBJECT

private slots:
    void nonExistentFile() {
        const auto res = ImageCarrier::analyze("non_existent_img.jpg");
        QVERIFY(!res.success());
        QVERIFY(!res.error.isEmpty());
    }

    void invalidImageFile() {
        QTemporaryFile temp;
        QVERIFY(temp.open());
        temp.write("Not an image at all!");
        temp.flush();

        const auto res = ImageCarrier::analyze(temp.fileName());
        QVERIFY(!res.success());
    }

    void cleanPngAnalysis() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("test.png");

        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(path, "PNG"));

        const auto res = ImageCarrier::analyze(path);
        QVERIFY2(res.success(), qPrintable(res.error));
        QCOMPARE(res.boundary.format, CarrierImageFormat::Png);
        QVERIFY(!res.hasHiddenPayload);
        QCOMPARE(res.boundary.imageBytes, res.totalFileSize);
    }

    void cleanJpegAnalysis() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("test.jpg");

        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(Qt::green);
        QVERIFY(img.save(path, "JPEG"));

        const auto res = ImageCarrier::analyze(path);
        QVERIFY2(res.success(), qPrintable(res.error));
        QCOMPARE(res.boundary.format, CarrierImageFormat::Jpeg);
        QVERIFY(!res.hasHiddenPayload);
        QCOMPARE(res.boundary.imageBytes, res.totalFileSize);
    }

    void gifTrailerAtBlockBoundary() {
        // The 59-pixel width contains 0x3B, as does the added comment sub-block.
        QByteArray gif = QByteArray::fromHex(
            "4749463837613b000800810000ffffff000000000000000000"
            "2c000000003b0008000008260001081c48b0a0c18308132a5cc8b0a1c38710234a"
            "9c48b1a2c58b18336adcc8b1a3c7830101003b");
        gif.insert(25, QByteArray::fromHex("21fe013b00"));
        QCOMPARE(QImage::fromData(gif, "GIF").size(), QSize(59, 8));

        QBuffer buffer;
        buffer.setData(gif + "appended data");
        QVERIFY(buffer.open(QIODevice::ReadOnly));
        const auto boundary = ImageCarrier::detectImageBoundary(buffer);
        QVERIFY2(boundary.valid, qPrintable(boundary.error));
        QCOMPARE(boundary.imageBytes, gif.size());

        buffer.close();
        buffer.setData(gif.chopped(1));
        QVERIFY(buffer.open(QIODevice::ReadOnly));
        QVERIFY(!ImageCarrier::detectImageBoundary(buffer).valid);
    }

    void packAndUnpackRoundtrip() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // 1. Create cover image
        const QString imgPath = dir.filePath("cover.png");
        QImage img(100, 80, QImage::Format_RGB32);
        img.fill(Qt::yellow);
        QVERIFY(img.save(imgPath, "PNG"));

        // 2. Create simulated zip payload
        const QString zipPath = dir.filePath("hidden.zip");
        const QByteArray zipData = "PK\x03\x04MockZipPayloadContentWithHeaders1234567890";
        {
            QFile zipFile(zipPath);
            QVERIFY(zipFile.open(QIODevice::WriteOnly));
            QVERIFY(zipFile.write(zipData) == zipData.size());
        }

        // 3. Pack into carrier image
        const QString carrierPath = dir.filePath("carrier.png");
        PackOptions packOpt;
        packOpt.imagePath = imgPath;
        packOpt.payloadPath = zipPath;
        packOpt.outputPath = carrierPath;

        const auto packRes = ImageCarrier::pack(packOpt);
        QVERIFY2(packRes.success, qPrintable(packRes.error));
        QVERIFY(QFile::exists(carrierPath));

        // 4. Verify carrier is still readable by standard image reader
        QImageReader reader(carrierPath);
        QVERIFY(reader.canRead());
        const QImage loadedImg = reader.read();
        QVERIFY(!loadedImg.isNull());
        QCOMPARE(loadedImg.width(), 100);
        QCOMPARE(loadedImg.height(), 80);

        // 5. Analyze carrier image
        const auto analysis = ImageCarrier::analyze(carrierPath);
        QVERIFY2(analysis.success(), qPrintable(analysis.error));
        QVERIFY(analysis.hasHiddenPayload);
        QCOMPARE(analysis.payloadType, HiddenPayloadType::Zip);
        QCOMPARE(analysis.payloadBytes, static_cast<qint64>(zipData.size()));

        // 6. Extract payload
        const QString extractedZipPath = dir.filePath("extracted.zip");
        QString err;
        QVERIFY2(ImageCarrier::extractPayload(carrierPath, extractedZipPath, err), qPrintable(err));
        QVERIFY(QFile::exists(extractedZipPath));

        QFile extractedFile(extractedZipPath);
        QVERIFY(extractedFile.open(QIODevice::ReadOnly));
        const QByteArray extractedData = extractedFile.readAll();
        QCOMPARE(extractedData, zipData);

        // 7. Extract clean image
        const QString cleanImgPath = dir.filePath("clean.png");
        QVERIFY2(ImageCarrier::extractCleanImage(carrierPath, cleanImgPath, err), qPrintable(err));
        QVERIFY(QFile::exists(cleanImgPath));
        const auto cleanAnalysis = ImageCarrier::analyze(cleanImgPath);
        QVERIFY(cleanAnalysis.success());
        QVERIFY(!cleanAnalysis.hasHiddenPayload);
        QCOMPARE(cleanAnalysis.boundary.imageBytes, cleanAnalysis.totalFileSize);

        // 8. Prevent silent overwrite
        QVERIFY(!ImageCarrier::extractPayload(carrierPath, extractedZipPath, err));
        QVERIFY(!err.isEmpty());
    }

    void rejectsInvalidWebpSizes() {
        // Truncated WebP: RIFF claims 100 bytes total=108, but buffer only has 16 bytes
        QByteArray truncated("RIFF\x64\x00\x00\x00WEBP\x00\x00\x00\x00", 16);
        QBuffer buf1(&truncated);
        QVERIFY(buf1.open(QIODevice::ReadOnly));
        QVERIFY(!ImageCarrier::detectImageBoundary(buf1).valid);

        // Too-small RIFF size: riffSize = 2 -> total = 10 < 12
        QByteArray tiny("RIFF\x02\x00\x00\x00WEBP\x00\x00\x00\x00", 16);
        QBuffer buf2(&tiny);
        QVERIFY(buf2.open(QIODevice::ReadOnly));
        QVERIFY(!ImageCarrier::detectImageBoundary(buf2).valid);

        // Valid WebP boundary + appended payload
        QByteArray validWebp("RIFF\x10\x00\x00\x00WEBPVP8 \x04\x00\x00\x00\x00\x00\x00\x00", 24);
        QByteArray withPayload = validWebp + "PK\x03\x04extra";
        QBuffer buf3(&withPayload);
        QVERIFY(buf3.open(QIODevice::ReadOnly));
        const auto b = ImageCarrier::detectImageBoundary(buf3);
        QVERIFY2(b.valid, qPrintable(b.error));
        QCOMPARE(b.imageBytes, validWebp.size());
    }

    void rejectsCorruptedJpegSosHeaderLength() {
        // SOI + SOS (FF DA) with invalid headerLen=0 (0x0000) + EOI
        QByteArray badJpeg("\xFF\xD8\xFF\xDA\x00\x00\xFF\xD9", 8);
        QBuffer buf(&badJpeg);
        QVERIFY(buf.open(QIODevice::ReadOnly));
        const auto b = ImageCarrier::detectImageBoundary(buf);
        QVERIFY(!b.valid);
        QVERIFY(!b.error.isEmpty());
    }
};

} // namespace

QTEST_MAIN(TestImageCarrier)
#include "TestImageCarrier.moc"
