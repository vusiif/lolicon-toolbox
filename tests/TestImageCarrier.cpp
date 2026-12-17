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

    void rejectsTruncatedPng() {
        QImage img(16, 16, QImage::Format_RGB32);
        img.fill(Qt::cyan);
        QByteArray png;
        QBuffer saveBuf(&png);
        QVERIFY(saveBuf.open(QIODevice::WriteOnly));
        QVERIFY(img.save(&saveBuf, "PNG"));

        // Truncated inside IEND CRC (missing 1 byte)
        QByteArray trunc1 = png.chopped(1);
        QBuffer buf1(&trunc1);
        QVERIFY(buf1.open(QIODevice::ReadOnly));
        QVERIFY(!ImageCarrier::detectImageBoundary(buf1).valid);

        // Truncated right after IEND type (missing 4-byte CRC)
        QByteArray trunc4 = png.chopped(4);
        QBuffer buf4(&trunc4);
        QVERIFY(buf4.open(QIODevice::ReadOnly));
        QVERIFY(!ImageCarrier::detectImageBoundary(buf4).valid);

        // Declared chunk length extends past EOF
        QByteArray hugeChunk("\x89PNG\r\n\x1a\n\x00\x00\x03\xE8IDAT\x00\x00\x00\x00", 20);
        QBuffer bufHuge(&hugeChunk);
        QVERIFY(bufHuge.open(QIODevice::ReadOnly));
        QVERIFY(!ImageCarrier::detectImageBoundary(bufHuge).valid);
    }

    void parsesJpegWithFillBytesAndTemMarker() {
        // SOI + TEM standalone marker (FF 01) + fill bytes before SOS (FF FF DA) + entropy data
        // crossing the 64 KiB read chunk boundary with FF 00 / FF D0 + padded EOI (FF FF FF D9)
        QByteArray jpeg;
        jpeg.append("\xFF\xD8", 2);                                       // SOI
        jpeg.append("\xFF\x01", 2);                                       // TEM (standalone marker)
        jpeg.append("\xFF\xFF\xDA\x00\x08\x01\x01\x00\x00\x3F\x00", 11);  // padded SOS header (len=8)
        // Entropy data engineered so FF FF FF D9 straddles the 65536-byte chunk boundary
        jpeg.append(QByteArray(65530, '\x55'));
        jpeg.append("\xFF\x00\x12\xFF\xD0", 5); // stuffed 0xFF and RST0 inside entropy stream
        jpeg.append("\xFF\xFF\xFF\xD9", 4);     // consecutive 0xFF fill bytes + EOI

        const QByteArray payload = "PK\x03\x04hidden_payload";
        QByteArray combined = jpeg + payload;
        QBuffer buf(&combined);
        QVERIFY(buf.open(QIODevice::ReadOnly));

        const auto b = ImageCarrier::detectImageBoundary(buf);
        QVERIFY2(b.valid, qPrintable(b.error));
        QCOMPARE(b.format, CarrierImageFormat::Jpeg);
        QCOMPARE(b.imageBytes, static_cast<qint64>(jpeg.size()));
    }
};

} // namespace

QTEST_MAIN(TestImageCarrier)
#include "TestImageCarrier.moc"
