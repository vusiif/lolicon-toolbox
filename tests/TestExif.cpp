#include <QTest>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QBuffer>
#include <QImage>
#include <QtEndian>

#include "ExifEngine.h"

using namespace exif_tool;

class TestExif : public QObject {
    Q_OBJECT
private slots:
    void testEmptyAndInvalid();
    void testGpsFormattingAndUrls();
    void testJpegExifParsing();
    void testJpegLosslessStripping();
    void testJpegStripsMetadataBetweenScans();
    void testPngMetadataStripping();
    void testWebpMetadataStripping();
    void testTruncatedChunkFails();
    void testFileRoundtripAndBatch();
    void testGpsAltitudeRefBelowSeaLevel();
    void testIsCleanChecksSoftwareAndDateTime();
    void testPngStripsIccpAndPreservesSafeChunks();
    void testWebpStripsIccpAndClearsFlags();
    void testRenamedJpegStripsViaMagicBytes();
};

void TestExif::testEmptyAndInvalid()
{
    ExifMetadata m1 = ExifEngine::parseData(QByteArray());
    QVERIFY(!m1.isValid);
    QVERIFY(!m1.gps.hasGps);
    QVERIFY(m1.isClean());

    ExifMetadata m2 = ExifEngine::parseData("not an image at all, definitely unknown bytes");
    QVERIFY(!m2.isValid);
    QCOMPARE(m2.fileFormat, QString("Unknown"));
    QVERIFY(!m2.gps.hasGps);
    QVERIFY(m2.isClean());

    // PNG with corrupt IHDR dimensions (width > INT_MAX) must be rejected
    QByteArray badPng("\x89PNG\r\n\x1a\n", 8);
    quint32 ihdrLen = qToBigEndian<quint32>(13);
    badPng.append(reinterpret_cast<const char*>(&ihdrLen), 4);
    badPng.append("IHDR", 4);
    quint32 hugeW = qToBigEndian<quint32>(0x80000001u);
    quint32 okH = qToBigEndian<quint32>(16u);
    badPng.append(reinterpret_cast<const char*>(&hugeW), 4);
    badPng.append(reinterpret_cast<const char*>(&okH), 4);
    badPng.append("\x08\x02\x00\x00\x00", 5); // bitDepth, colorType, comp, filter, interlace
    badPng.append("\x00\x00\x00\x00", 4);     // crc
    badPng.append("\x00\x00\x00\x00IEND\xAE\x42\x60\x82", 12);
    QVERIFY(!ExifEngine::parseData(badPng).isValid);
}

void TestExif::testGpsFormattingAndUrls()
{
    ExifGpsInfo gps;
    gps.hasGps = true;
    gps.latitude = 39.9042;
    gps.longitude = 116.4074;
    gps.altitude = 50.5;
    gps.hasAltitude = true;

    QString coords = gps.formattedCoordinates();
    QVERIFY(coords.contains("39.90420° N"));
    QVERIFY(coords.contains("116.40740° E"));

    QString gmap = gps.mapsUrl();
    QVERIFY(gmap.contains("google.com/maps"));
    QVERIFY(gmap.contains("39.904200"));
    QVERIFY(gmap.contains("116.407400"));

    QString osm = gps.openStreetMapUrl();
    QVERIFY(osm.contains("openstreetmap.org"));
}

// Helper to construct a synthetic JPEG with an APP1 EXIF segment (Little Endian TIFF)
static QByteArray createMockExifJpeg(const QString& make, const QString& model, double lat, double lon)
{
    QByteArray tiff;
    // TIFF header: 'II' (0x49 0x49), 42 (0x2A 0x00), offset to IFD0 = 8 (0x08 0x00 0x00 0x00)
    tiff.append("II\x2A\x00\x08\x00\x00\x00", 8);

    // IFD0 has 3 entries: Make (0x010F), Model (0x0110), GPSInfoIFD (0x8825)
    quint16 numEntries0 = 3;
    tiff.append(reinterpret_cast<const char*>(&numEntries0), 2);

    // Values will be placed after IFD0 table
    // IFD0 size: 2 + 3 * 12 + 4 (next IFD offset) = 42 bytes.
    // So data offset starts at 8 + 42 = 50.
    int dataOffset = 50;

    QByteArray makeBytes = make.toUtf8() + '\0';
    int makeOffset = dataOffset;
    dataOffset += makeBytes.size();

    QByteArray modelBytes = model.toUtf8() + '\0';
    int modelOffset = dataOffset;
    dataOffset += modelBytes.size();

    int gpsIfdOffset = dataOffset;
    // GPS IFD: 2 entries: GPSLatitude (0x0002), GPSLongitude (0x0004)
    // GPS IFD size: 2 + 2 * 12 + 4 = 30 bytes
    int gpsDataOffset = gpsIfdOffset + 30;

    // Entry 1: Make
    quint16 tagMake = 0x010F, typeAscii = 2;
    quint32 countMake = makeBytes.size();
    tiff.append(reinterpret_cast<const char*>(&tagMake), 2);
    tiff.append(reinterpret_cast<const char*>(&typeAscii), 2);
    tiff.append(reinterpret_cast<const char*>(&countMake), 4);
    tiff.append(reinterpret_cast<const char*>(&makeOffset), 4);

    // Entry 2: Model
    quint16 tagModel = 0x0110;
    quint32 countModel = modelBytes.size();
    tiff.append(reinterpret_cast<const char*>(&tagModel), 2);
    tiff.append(reinterpret_cast<const char*>(&typeAscii), 2);
    tiff.append(reinterpret_cast<const char*>(&countModel), 4);
    tiff.append(reinterpret_cast<const char*>(&modelOffset), 4);

    // Entry 3: GPSInfoIFDPointer
    quint16 tagGps = 0x8825, typeLong = 4;
    quint32 countGps = 1;
    tiff.append(reinterpret_cast<const char*>(&tagGps), 2);
    tiff.append(reinterpret_cast<const char*>(&typeLong), 2);
    tiff.append(reinterpret_cast<const char*>(&countGps), 4);
    tiff.append(reinterpret_cast<const char*>(&gpsIfdOffset), 4);

    // Next IFD offset = 0
    quint32 nextIfd = 0;
    tiff.append(reinterpret_cast<const char*>(&nextIfd), 4);

    // Append make & model string data
    tiff.append(makeBytes);
    tiff.append(modelBytes);

    // GPS IFD
    quint16 numGpsEntries = 2;
    tiff.append(reinterpret_cast<const char*>(&numGpsEntries), 2);

    // GPS Latitude: 3 rationals = 24 bytes
    quint16 tagLat = 0x0002, typeRat = 5;
    quint32 countRat = 3;
    int latValOffset = gpsDataOffset;
    tiff.append(reinterpret_cast<const char*>(&tagLat), 2);
    tiff.append(reinterpret_cast<const char*>(&typeRat), 2);
    tiff.append(reinterpret_cast<const char*>(&countRat), 4);
    tiff.append(reinterpret_cast<const char*>(&latValOffset), 4);

    // GPS Longitude: 3 rationals = 24 bytes
    quint16 tagLon = 0x0004;
    int lonValOffset = gpsDataOffset + 24;
    tiff.append(reinterpret_cast<const char*>(&tagLon), 2);
    tiff.append(reinterpret_cast<const char*>(&typeRat), 2);
    tiff.append(reinterpret_cast<const char*>(&countRat), 4);
    tiff.append(reinterpret_cast<const char*>(&lonValOffset), 4);

    tiff.append(reinterpret_cast<const char*>(&nextIfd), 4);

    // Append Latitude rationals: [deg/1, min/1, sec/1]
    quint32 latDeg = static_cast<quint32>(lat);
    double latRemMin = (lat - latDeg) * 60.0;
    quint32 latMin = static_cast<quint32>(latRemMin);
    quint32 latSec = static_cast<quint32>((latRemMin - latMin) * 60.0 * 100.0);
    quint32 one = 1, hundred = 100;

    tiff.append(reinterpret_cast<const char*>(&latDeg), 4); tiff.append(reinterpret_cast<const char*>(&one), 4);
    tiff.append(reinterpret_cast<const char*>(&latMin), 4); tiff.append(reinterpret_cast<const char*>(&one), 4);
    tiff.append(reinterpret_cast<const char*>(&latSec), 4); tiff.append(reinterpret_cast<const char*>(&hundred), 4);

    // Append Longitude rationals
    quint32 lonDeg = static_cast<quint32>(lon);
    double lonRemMin = (lon - lonDeg) * 60.0;
    quint32 lonMin = static_cast<quint32>(lonRemMin);
    quint32 lonSec = static_cast<quint32>((lonRemMin - lonMin) * 60.0 * 100.0);

    tiff.append(reinterpret_cast<const char*>(&lonDeg), 4); tiff.append(reinterpret_cast<const char*>(&one), 4);
    tiff.append(reinterpret_cast<const char*>(&lonMin), 4); tiff.append(reinterpret_cast<const char*>(&one), 4);
    tiff.append(reinterpret_cast<const char*>(&lonSec), 4); tiff.append(reinterpret_cast<const char*>(&hundred), 4);

    // Now build full JPEG
    QByteArray jpeg;
    jpeg.append("\xFF\xD8", 2); // SOI

    // APP1 Segment: 0xFF 0xE1, len (2 bytes), "Exif\0\0", tiff
    quint16 app1Len = static_cast<quint16>(2 + 6 + tiff.size());
    quint8 app1LenHigh = static_cast<quint8>(app1Len >> 8);
    quint8 app1LenLow = static_cast<quint8>(app1Len & 0xFF);
    jpeg.append("\xFF\xE1", 2);
    jpeg.append(static_cast<char>(app1LenHigh));
    jpeg.append(static_cast<char>(app1LenLow));
    jpeg.append("Exif\0\0", 6);
    jpeg.append(tiff);

    // SOF0 (0xFF 0xC0) for 100x100
    jpeg.append("\xFF\xC0\x00\x11\x08\x00\x64\x00\x64\x03\x01\x11\x00\x02\x11\x01\x03\x11\x01", 19);

    // SOS (0xFF 0xDA) and EOI (0xFF 0xD9)
    jpeg.append("\xFF\xDA\x00\x08\x01\x01\x00\x00\x3F\x00", 10);
    jpeg.append("\x12\x34\x56", 3);
    jpeg.append("\xFF\xD9", 2); // EOI

    return jpeg;
}

void TestExif::testJpegExifParsing()
{
    QByteArray mockJpeg = createMockExifJpeg("Canon", "EOS R5", 39.9042, 116.4074);
    ExifMetadata meta = ExifEngine::parseData(mockJpeg);

    QVERIFY(meta.isValid);
    QCOMPARE(meta.fileFormat, QString("JPEG"));
    QCOMPARE(meta.camera.make, QString("Canon"));
    QCOMPARE(meta.camera.model, QString("EOS R5"));
    QCOMPARE(meta.camera.deviceDescription(), QString("Canon EOS R5"));

    QVERIFY(meta.gps.hasGps);
    QVERIFY(std::abs(meta.gps.latitude - 39.9042) < 0.01);
    QVERIFY(std::abs(meta.gps.longitude - 116.4074) < 0.01);
    QVERIFY(!meta.isClean());
}

void TestExif::testJpegLosslessStripping()
{
    QByteArray mockJpeg = createMockExifJpeg("Sony", "ILCE-7RM5", 31.2304, 121.4737);
    auto [stripped, removed] = ExifEngine::stripData(mockJpeg, "JPEG");

    QVERIFY(!stripped.isEmpty());
    QVERIFY(stripped.size() < mockJpeg.size());
    QVERIFY(removed.contains("EXIF (APP1)"));

    // Verify stripped JPEG has no EXIF and is clean
    ExifMetadata cleanMeta = ExifEngine::parseData(stripped);
    QVERIFY(cleanMeta.isValid);
    QVERIFY(!cleanMeta.gps.hasGps);
    QVERIFY(cleanMeta.camera.make.isEmpty());
    QVERIFY(cleanMeta.camera.model.isEmpty());
    QVERIFY(cleanMeta.isClean());
}

void TestExif::testJpegStripsMetadataBetweenScans()
{
    const QByteArray original = createMockExifJpeg("Canon", "EOS R5", 39.9042, 116.4074);
    const QByteArray secondScan = QByteArray::fromHex("ffda0008010100003f0012ff0034ffd056");
    const QByteArray comment = QByteArray::fromHex("fffe0006") + "note";
    const QByteArray input = original.chopped(2) + comment + secondScan + original.right(2);

    const auto [stripped, removed] = ExifEngine::stripData(input, "JPEG");
    QVERIFY(removed.contains("COM (Comment)"));
    const auto [singleScan, originalRemoved] = ExifEngine::stripData(original, "JPEG");
    QVERIFY(originalRemoved.contains("EXIF (APP1)"));
    QCOMPARE(stripped, singleScan.chopped(2) + secondScan + original.right(2));
}

void TestExif::testPngMetadataStripping()
{
    // Minimal PNG image
    QImage img(32, 32, QImage::Format_RGBA8888);
    img.fill(Qt::blue);
    QByteArray pngData;
    QBuffer buf(&pngData);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");

    // Artificially insert a tEXt chunk
    QByteArray textChunk;
    quint32 textLen = qToBigEndian<quint32>(14);
    textChunk.append(reinterpret_cast<const char*>(&textLen), 4);
    textChunk.append("tEXtAuthor\0TestUser", 18);
    quint32 crc = 0;
    textChunk.append(reinterpret_cast<const char*>(&crc), 4);

    // Insert before IEND
    int iendPos = pngData.indexOf("IEND");
    QByteArray pngWithMeta = pngData.left(iendPos - 4) + textChunk + pngData.mid(iendPos - 4);

    auto [strippedPng, removed] = ExifEngine::stripData(pngWithMeta, "PNG");
    QVERIFY(removed.contains("tEXt Chunk"));
    QVERIFY(strippedPng.indexOf("tEXt") == -1);

    // Ensure valid PNG still decodable
    QImage dec;
    QVERIFY(dec.loadFromData(strippedPng, "PNG"));
    QCOMPARE(dec.width(), 32);
}

void TestExif::testWebpMetadataStripping()
{
    // Minimal WebP representation with VP8X and EXIF chunk
    QByteArray webp;
    webp.append("RIFF\x00\x00\x00\x00WEBP", 12);

    // VP8X chunk (flags with EXIF bit set: 0x08)
    webp.append("VP8X\x0A\x00\x00\x00\x08\x00\x00\x00\x1F\x00\x00\x1F\x00\x00", 18);

    // EXIF chunk with explicit length (8 bytes header + 8 bytes data)
    webp.append("EXIF\x08\x00\x00\x00II\x2A\x00\x08\x00\x00\x00", 16);

    // VP8 chunk (minimal 8 header + 4 data)
    webp.append("VP8 \x04\x00\x00\x00\x00\x00\x00\x00", 12);
    qToLittleEndian<quint32>(static_cast<quint32>(webp.size() - 8), webp.data() + 4);

    auto [strippedWebp, removed] = ExifEngine::stripData(webp, "WEBP");
    QVERIFY(removed.contains("EXIF Chunk"));
    QVERIFY(strippedWebp.indexOf("EXIF") == -1);
}

void TestExif::testTruncatedChunkFails()
{
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(image.save(&buffer, "PNG"));
    QVERIFY(!ExifEngine::parseData(png.chopped(1)).isValid);
    QVERIFY(ExifEngine::stripData(png.chopped(1), "PNG").first.isEmpty());

    QByteArray webp("RIFF\x10\x00\x00\x00WEBP", 12);
    webp.append("VP8 \x04\x00\x00\x00\x00\x00\x00", 11);
    QVERIFY(!ExifEngine::parseData(webp).isValid);
    QVERIFY(ExifEngine::stripData(webp, "WebP").first.isEmpty());
}

void TestExif::testFileRoundtripAndBatch()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QString inPath = dir.filePath("photo.jpg");
    QByteArray sampleJpeg = createMockExifJpeg("Apple", "iPhone 15 Pro", 22.3193, 114.1694);

    QFile f(inPath);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(sampleJpeg);
    f.close();

    QString outPath = dir.filePath("photo_clean.jpg");
    StripResult res = ExifEngine::strip(inPath, outPath);

    QVERIFY(res.success);
    QVERIFY(res.isLossless);
    QVERIFY(QFile::exists(outPath));

    ExifMetadata outMeta = ExifEngine::parse(outPath);
    QVERIFY(outMeta.isClean());

    QFile exported(outPath);
    QVERIFY(exported.open(QIODevice::ReadOnly));
    const QByteArray exportedBytes = exported.readAll();
    exported.close();
    QVERIFY(!ExifEngine::strip(inPath, outPath).success);

    QVERIFY(QDir(dir.path()).mkdir("another"));
    const QString anotherPath = dir.filePath("another/photo.jpg");
    QVERIFY(QFile::copy(inPath, anotherPath));
    const auto batchResults = ExifEngine::batchStrip({inPath, anotherPath}, dir.path());
    QCOMPARE(batchResults.size(), 2);
    QVERIFY(batchResults.at(0).success);
    QVERIFY(batchResults.at(1).success);
    QCOMPARE(QFileInfo(batchResults.at(0).outputPath).fileName(), QString("photo_clean_2.jpg"));
    QCOMPARE(QFileInfo(batchResults.at(1).outputPath).fileName(), QString("photo_clean_3.jpg"));
    QVERIFY(exported.open(QIODevice::ReadOnly));
    QCOMPARE(exported.readAll(), exportedBytes);
}

void TestExif::testGpsAltitudeRefBelowSeaLevel()
{
    QByteArray tiff;
    tiff.append("II\x2A\x00\x08\x00\x00\x00", 8);

    // IFD0: 1 entry -> GPSInfoIFD (0x8825)
    quint16 numEntries0 = 1;
    tiff.append(reinterpret_cast<const char*>(&numEntries0), 2);
    // IFD0 size = 2 + 12 + 4 = 18; GPS IFD starts at 8 + 18 = 26
    quint32 gpsIfdOffset = 26;
    quint16 tagGps = 0x8825, typeLong = 4;
    quint32 countOne = 1;
    tiff.append(reinterpret_cast<const char*>(&tagGps), 2);
    tiff.append(reinterpret_cast<const char*>(&typeLong), 2);
    tiff.append(reinterpret_cast<const char*>(&countOne), 4);
    tiff.append(reinterpret_cast<const char*>(&gpsIfdOffset), 4);
    quint32 nextIfd = 0;
    tiff.append(reinterpret_cast<const char*>(&nextIfd), 4);

    // GPS IFD: ascending tags 0x0005 (GPSAltitudeRef = 1) then 0x0006 (GPSAltitude = 42.5m)
    quint16 numGps = 2;
    tiff.append(reinterpret_cast<const char*>(&numGps), 2);
    // GPS IFD size = 2 + 2*12 + 4 = 30; rational value starts at 26 + 30 = 56
    quint16 tagAltRef = 0x0005, typeByte = 1;
    quint32 altRefVal = 1; // 1 = below sea level
    tiff.append(reinterpret_cast<const char*>(&tagAltRef), 2);
    tiff.append(reinterpret_cast<const char*>(&typeByte), 2);
    tiff.append(reinterpret_cast<const char*>(&countOne), 4);
    tiff.append(reinterpret_cast<const char*>(&altRefVal), 4);

    quint16 tagAlt = 0x0006, typeRat = 5;
    quint32 altOffset = 56;
    tiff.append(reinterpret_cast<const char*>(&tagAlt), 2);
    tiff.append(reinterpret_cast<const char*>(&typeRat), 2);
    tiff.append(reinterpret_cast<const char*>(&countOne), 4);
    tiff.append(reinterpret_cast<const char*>(&altOffset), 4);
    tiff.append(reinterpret_cast<const char*>(&nextIfd), 4);

    quint32 altNum = 85, altDen = 2; // 42.5 m
    tiff.append(reinterpret_cast<const char*>(&altNum), 4);
    tiff.append(reinterpret_cast<const char*>(&altDen), 4);

    ExifMetadata meta = ExifEngine::parseData(tiff);
    QVERIFY(meta.isValid);
    QVERIFY(meta.gps.hasAltitude);
    QVERIFY(std::abs(meta.gps.altitude - (-42.5)) < 0.001);
    QCOMPARE(meta.rawTags.value("GPSAltitude"), QString("-42.5 m"));
}

void TestExif::testIsCleanChecksSoftwareAndDateTime()
{
    auto makeTiffWithTag = [](quint16 tag, const QByteArray& value) {
        QByteArray tiff;
        tiff.append("II\x2A\x00\x08\x00\x00\x00", 8);
        quint16 numEntries = 1;
        tiff.append(reinterpret_cast<const char*>(&numEntries), 2);
        quint16 typeAscii = 2;
        QByteArray bytes = value + '\0';
        quint32 count = static_cast<quint32>(bytes.size());
        quint32 offset = 8 + 2 + 12 + 4;
        tiff.append(reinterpret_cast<const char*>(&tag), 2);
        tiff.append(reinterpret_cast<const char*>(&typeAscii), 2);
        tiff.append(reinterpret_cast<const char*>(&count), 4);
        tiff.append(reinterpret_cast<const char*>(&offset), 4);
        quint32 nextIfd = 0;
        tiff.append(reinterpret_cast<const char*>(&nextIfd), 4);
        tiff.append(bytes);
        return tiff;
    };

    const ExifMetadata swMeta = ExifEngine::parseData(makeTiffWithTag(0x0131, "Adobe Photoshop"));
    QVERIFY(swMeta.isValid);
    QCOMPARE(swMeta.camera.software, QString("Adobe Photoshop"));
    QVERIFY(!swMeta.isClean());

    const ExifMetadata dtMeta = ExifEngine::parseData(makeTiffWithTag(0x0132, "2026:01:02 03:04:05"));
    QVERIFY(dtMeta.isValid);
    QCOMPARE(dtMeta.timestamps.dateTime, QString("2026:01:02 03:04:05"));
    QVERIFY(!dtMeta.isClean());
}

void TestExif::testPngStripsIccpAndPreservesSafeChunks()
{
    QImage img(16, 16, QImage::Format_RGBA8888);
    img.fill(Qt::red);
    QByteArray pngData;
    QBuffer buf(&pngData);
    QVERIFY(buf.open(QIODevice::WriteOnly));
    QVERIFY(img.save(&buf, "PNG"));

    auto makeChunk = [](const char* type4, const QByteArray& payload) {
        QByteArray chunk;
        quint32 len = qToBigEndian<quint32>(static_cast<quint32>(payload.size()));
        chunk.append(reinterpret_cast<const char*>(&len), 4);
        chunk.append(type4, 4);
        chunk.append(payload);
        quint32 crc = 0;
        chunk.append(reinterpret_cast<const char*>(&crc), 4);
        return chunk;
    };

    const int iendPos = pngData.indexOf("IEND");
    QVERIFY(iendPos >= 4);
    const QByteArray iccp = makeChunk("iCCP", QByteArray("ICC\0\0x", 6));
    const QByteArray priv = makeChunk("prVt", QByteArray("secret", 6));
    const QByteArray srgb = makeChunk("sRGB", QByteArray("\x00", 1));
    const QByteArray pngWithExtras = pngData.left(iendPos - 4) + srgb + iccp + priv + pngData.mid(iendPos - 4);

    const auto [stripped, removed] = ExifEngine::stripData(pngWithExtras, "PNG");
    QVERIFY(!stripped.isEmpty());
    QVERIFY(removed.contains("iCCP Chunk"));
    QVERIFY(removed.contains("prVt Chunk"));
    QVERIFY(!removed.contains("sRGB Chunk"));
    QCOMPARE(stripped.indexOf("iCCP"), -1);
    QCOMPARE(stripped.indexOf("prVt"), -1);
    QVERIFY(stripped.indexOf("sRGB") != -1);

    QImage dec;
    QVERIFY(dec.loadFromData(stripped, "PNG"));
    QCOMPARE(dec.size(), QSize(16, 16));
}

void TestExif::testWebpStripsIccpAndClearsFlags()
{
    QByteArray webp;
    webp.append("RIFF\x00\x00\x00\x00WEBP", 12);
    // VP8X flags: 0x20 (ICCP) | 0x08 (EXIF) | 0x04 (XMP) | 0x10 (Alpha) = 0x3C
    webp.append("VP8X\x0A\x00\x00\x00\x3C\x00\x00\x00\x0F\x00\x00\x0F\x00\x00", 18);
    webp.append("ICCP\x04\x00\x00\x00\x01\x02\x03\x04", 12);
    webp.append("EXIF\x08\x00\x00\x00II\x2A\x00\x08\x00\x00\x00", 16);
    webp.append("XMP \x04\x00\x00\x00<x/>", 12);
    webp.append("VP8 \x04\x00\x00\x00\x00\x00\x00\x00", 12);
    qToLittleEndian<quint32>(static_cast<quint32>(webp.size() - 8), webp.data() + 4);

    const auto [stripped, removed] = ExifEngine::stripData(webp, "WEBP");
    QVERIFY(!stripped.isEmpty());
    QVERIFY(removed.contains("ICCP Chunk"));
    QVERIFY(removed.contains("EXIF Chunk"));
    QVERIFY(removed.contains("XMP Chunk"));
    QCOMPARE(stripped.indexOf("ICCP"), -1);
    QCOMPARE(stripped.indexOf("EXIF"), -1);
    QCOMPARE(stripped.indexOf("XMP "), -1);

    const int vp8xIdx = stripped.indexOf("VP8X");
    QVERIFY(vp8xIdx >= 12);
    const quint8 flagsAfter = static_cast<quint8>(stripped.at(vp8xIdx + 8));
    QCOMPARE(flagsAfter, static_cast<quint8>(0x10)); // Alpha preserved, ICCP/EXIF/XMP cleared
}

void TestExif::testRenamedJpegStripsViaMagicBytes()
{
    const QByteArray mockJpeg = createMockExifJpeg("Nikon", "Z8", 35.6762, 139.6503);

    // Strip in-memory JPEG even when caller passes mismatched "PNG" format hint
    const auto [stripped, removed] = ExifEngine::stripData(mockJpeg, "PNG");
    QVERIFY(!stripped.isEmpty());
    QVERIFY(removed.contains("EXIF (APP1)"));
    const ExifMetadata cleanMeta = ExifEngine::parseData(stripped);
    QVERIFY(cleanMeta.isValid);
    QCOMPARE(cleanMeta.fileFormat, QString("JPEG"));
    QVERIFY(cleanMeta.isClean());

    // Strip file on disk whose extension was renamed to .png
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString inPath = dir.filePath("actually_jpeg.png");
    const QString outPath = dir.filePath("actually_jpeg_clean.png");
    QFile f(inPath);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(mockJpeg), mockJpeg.size());
    f.close();

    const StripResult res = ExifEngine::strip(inPath, outPath);
    QVERIFY2(res.success, qPrintable(res.errorMessage));
    QVERIFY(res.isLossless);
    QVERIFY(res.removedSegments.contains("EXIF (APP1)"));
    const ExifMetadata outMeta = ExifEngine::parse(outPath);
    QVERIFY(outMeta.isValid);
    QVERIFY(outMeta.isClean());
}

QTEST_MAIN(TestExif)
#include "TestExif.moc"
