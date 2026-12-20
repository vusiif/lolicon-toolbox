#include "ZipArchiveRecovery.h"
#include "EncodingConverter.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <zlib.h>

using namespace mojibake;

namespace {

void appendLE16(QByteArray& buf, const quint16 v) {
    buf.append(static_cast<char>(v & 0xFF));
    buf.append(static_cast<char>((v >> 8) & 0xFF));
}

void appendLE32(QByteArray& buf, const quint32 v) {
    buf.append(static_cast<char>(v & 0xFF));
    buf.append(static_cast<char>((v >> 8) & 0xFF));
    buf.append(static_cast<char>((v >> 16) & 0xFF));
    buf.append(static_cast<char>((v >> 24) & 0xFF));
}

QByteArray rawDeflate(const QByteArray& input) {
    z_stream zs{};
    if (::deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return {};
    QByteArray out(static_cast<qsizetype>(::deflateBound(&zs, static_cast<uLong>(input.size())) + 64), Qt::Uninitialized);
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
    zs.avail_in = static_cast<uInt>(input.size());
    zs.next_out = reinterpret_cast<Bytef*>(out.data());
    zs.avail_out = static_cast<uInt>(out.size());
    const int ret = ::deflate(&zs, Z_FINISH);
    const qsizetype produced = static_cast<qsizetype>(zs.total_out);
    ::deflateEnd(&zs);
    if (ret != Z_STREAM_END) return {};
    out.resize(produced);
    return out;
}

struct ZipSpecEntry {
    QByteArray rawName;
    QByteArray payload;
    quint16 flags = 0;
    quint16 method = 8; // Deflate by default
    quint16 versionMadeBy = 20;
    quint32 extAttr = 0;
    QByteArray extraField;
    bool overrideCrc = false;
    quint32 customCrc = 0;
    bool overrideUncompressedSize = false;
    quint32 customUncompressedSize = 0;
};

QByteArray makeUnicodeExtra0x7075(const QByteArray& rawName, const QString& utf8Path, const bool corruptCrc = false) {
    quint32 nameCrc = static_cast<quint32>(::crc32(0L, reinterpret_cast<const Bytef*>(rawName.constData()), static_cast<uInt>(rawName.size())));
    if (corruptCrc) nameCrc ^= 0x12345678u;
    const QByteArray utf8 = utf8Path.toUtf8();
    QByteArray extra;
    appendLE16(extra, 0x7075u);
    appendLE16(extra, static_cast<quint16>(5 + utf8.size()));
    extra.append(static_cast<char>(1));
    appendLE32(extra, nameCrc);
    extra.append(utf8);
    return extra;
}

bool writeZip(const QString& path, const QList<ZipSpecEntry>& entries) {
    QByteArray archive;
    QByteArray cd;
    for (const auto& e : entries) {
        const quint32 localOffset = static_cast<quint32>(archive.size());
        const quint32 crc = e.overrideCrc
            ? e.customCrc
            : static_cast<quint32>(::crc32(0L, reinterpret_cast<const Bytef*>(e.payload.constData()), static_cast<uInt>(e.payload.size())));
        const QByteArray data = (e.method == 8) ? rawDeflate(e.payload) : e.payload;
        const quint32 uncompSize = e.overrideUncompressedSize ? e.customUncompressedSize : static_cast<quint32>(e.payload.size());
        const quint32 compSize = static_cast<quint32>(data.size());

        // Local File Header
        appendLE32(archive, 0x04034b50u);
        appendLE16(archive, 20);
        appendLE16(archive, e.flags);
        appendLE16(archive, e.method);
        appendLE16(archive, 0);
        appendLE16(archive, 0);
        appendLE32(archive, crc);
        appendLE32(archive, compSize);
        appendLE32(archive, uncompSize);
        appendLE16(archive, static_cast<quint16>(e.rawName.size()));
        appendLE16(archive, static_cast<quint16>(e.extraField.size()));
        archive.append(e.rawName);
        archive.append(e.extraField);
        archive.append(data);

        // Central Directory Header
        appendLE32(cd, 0x02014b50u);
        appendLE16(cd, e.versionMadeBy);
        appendLE16(cd, 20);
        appendLE16(cd, e.flags);
        appendLE16(cd, e.method);
        appendLE16(cd, 0);
        appendLE16(cd, 0);
        appendLE32(cd, crc);
        appendLE32(cd, compSize);
        appendLE32(cd, uncompSize);
        appendLE16(cd, static_cast<quint16>(e.rawName.size()));
        appendLE16(cd, static_cast<quint16>(e.extraField.size()));
        appendLE16(cd, 0);
        appendLE16(cd, 0);
        appendLE16(cd, 0);
        appendLE32(cd, e.extAttr);
        appendLE32(cd, localOffset);
        cd.append(e.rawName);
        cd.append(e.extraField);
    }
    const quint32 cdOffset = static_cast<quint32>(archive.size());
    const quint32 cdSize = static_cast<quint32>(cd.size());
    archive.append(cd);

    // End of Central Directory
    appendLE32(archive, 0x06054b50u);
    appendLE16(archive, 0);
    appendLE16(archive, 0);
    appendLE16(archive, static_cast<quint16>(entries.size()));
    appendLE16(archive, static_cast<quint16>(entries.size()));
    appendLE32(archive, cdSize);
    appendLE32(archive, cdOffset);
    appendLE16(archive, 0);

    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(archive) == archive.size();
}

} // namespace

class TestZipArchiveRecovery : public QObject {
    Q_OBJECT

private slots:
    void mixedEncodingsAndShiftJisBackslash() {
        QTemporaryDir dir;
        const QString zipPath = dir.filePath("mixed.zip");

        const auto sjisDir = EncodingConverter::encode(QString::fromUtf8("日本語フォルダ"), Encoding::ShiftJis);
        const auto sjisFile = EncodingConverter::encode(QString::fromUtf8("表示テスト能ソ十.txt"), Encoding::ShiftJis);
        const auto gbkFile = EncodingConverter::encode(QString::fromUtf8("中文汉化说明.txt"), Encoding::Gbk);
        const auto big5File = EncodingConverter::encode(QString::fromUtf8("繁體資料清單.txt"), Encoding::Big5);
        const auto krFile = EncodingConverter::encode(QString::fromUtf8("한국어설명.txt"), Encoding::EucKr);
        QVERIFY(sjisDir && sjisFile && gbkFile && big5File && krFile);
        // Confirm Shift-JIS 0x5C trail bytes actually exist in sjisFile!
        QVERIFY(sjisFile->contains('\\'));

        QList<ZipSpecEntry> specs{
            // Explicit UTF-8 via Bit 11
            {.rawName = QString::fromUtf8("说明_UTF8/更新日志.txt").toUtf8(), .payload = "utf8 log", .flags = 0x0800u, .method = 0},
            // Shift-JIS folder containing Shift-JIS 0x5C file (Deflate)
            {.rawName = *sjisDir + '/' + *sjisFile, .payload = "sjis body\nline2", .flags = 0, .method = 8},
            // Same Shift-JIS folder containing GBK patch file (Store) -> cross-level mixed encoding!
            {.rawName = *sjisDir + '/' + *gbkFile, .payload = "gbk patch", .flags = 0, .method = 0},
            // Root Big5 and EUC-KR files
            {.rawName = *big5File, .payload = "big5 body", .flags = 0, .method = 8},
            {.rawName = *krFile, .payload = "kr body", .flags = 0, .method = 8},
        };
        QVERIFY(writeZip(zipPath, specs));

        const auto plan = ZipArchiveRecovery::scan(zipPath);
        QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
        const auto val = ZipArchiveRecovery::validate(plan);
        QVERIFY2(val.valid(), qPrintable(val.errors.join("; ")));

        QVERIFY(val.paths.contains(QString::fromUtf8("说明_UTF8/更新日志.txt")));
        QVERIFY(val.paths.contains(QString::fromUtf8("日本語フォルダ/表示テスト能ソ十.txt")));
        QVERIFY(val.paths.contains(QString::fromUtf8("日本語フォルダ/中文汉化说明.txt")));
        QVERIFY(val.paths.contains(QString::fromUtf8("繁體資料清單.txt")));
        QVERIFY(val.paths.contains(QString::fromUtf8("한국어설명.txt")));

        const QString outDir = dir.filePath("extracted");
        const auto res = ZipArchiveRecovery::extract(plan, outDir);
        QVERIFY2(res.success, qPrintable(res.error));
        QCOMPARE(res.extractedFiles, 5);

        auto readFile = [](const QString& p) {
            QFile f(p);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        QCOMPARE(readFile(outDir + QString::fromUtf8("/说明_UTF8/更新日志.txt")), QByteArray("utf8 log"));
        QCOMPARE(readFile(outDir + QString::fromUtf8("/日本語フォルダ/表示テスト能ソ十.txt")), QByteArray("sjis body\nline2"));
        QCOMPARE(readFile(outDir + QString::fromUtf8("/日本語フォルダ/中文汉化说明.txt")), QByteArray("gbk patch"));
        QCOMPARE(readFile(outDir + QString::fromUtf8("/繁體資料清單.txt")), QByteArray("big5 body"));
        QCOMPARE(readFile(outDir + QString::fromUtf8("/한국어설명.txt")), QByteArray("kr body"));

        // Extracting again to the existing directory must fail without overwriting.
        const auto again = ZipArchiveRecovery::extract(plan, outDir);
        QVERIFY(!again.success);
        QVERIFY(again.error.contains("exists"));
    }

    void unicodeExtraField0x7075AndCrcCheck() {
        QTemporaryDir dir;
        const QString zipPath = dir.filePath("extra.zip");

        const QByteArray rawFallback("fallback_name.txt");
        const QString realUtf8 = QString::fromUtf8("真正的中文文件名.txt");
        const auto gbkRaw = EncodingConverter::encode(QString::fromUtf8("中文备选.txt"), Encoding::Gbk);
        QVERIFY(gbkRaw);

        QList<ZipSpecEntry> specs{
            {.rawName = rawFallback, .payload = "good 7075", .flags = 0, .method = 8,
             .extraField = makeUnicodeExtra0x7075(rawFallback, realUtf8, false)},
            {.rawName = *gbkRaw, .payload = "corrupt 7075", .flags = 0, .method = 8,
             .extraField = makeUnicodeExtra0x7075(*gbkRaw, QString::fromUtf8("不应采用.txt"), true)},
        };
        QVERIFY(writeZip(zipPath, specs));

        const auto plan = ZipArchiveRecovery::scan(zipPath);
        QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
        const auto val = ZipArchiveRecovery::validate(plan);
        QVERIFY(val.valid());
        QVERIFY(val.paths.contains(realUtf8));
        QVERIFY(val.paths.contains(QString::fromUtf8("中文备选.txt")));
        QVERIFY(!val.paths.contains(QString::fromUtf8("不应采用.txt")));
    }

    void siblingPriorDisambiguatesShortNames() {
        QTemporaryDir dir;
        const QString zipPath = dir.filePath("sibling.zip");
        // Find a real 2-char Shift-JIS kanji name that is also valid GBK with similar score,
        // placed inside a folder full of strong Shift-JIS kana files.
        const auto sjisKanji = EncodingConverter::encode(QString::fromUtf8("設定.txt"), Encoding::ShiftJis);
        const auto sib1 = EncodingConverter::encode(QString::fromUtf8("メニュー画面.txt"), Encoding::ShiftJis);
        const auto sib2 = EncodingConverter::encode(QString::fromUtf8("システム設定.txt"), Encoding::ShiftJis);
        const auto sib3 = EncodingConverter::encode(QString::fromUtf8("データ保存.txt"), Encoding::ShiftJis);
        QVERIFY(sjisKanji && sib1 && sib2 && sib3);

        QList<ZipSpecEntry> specs{
            {.rawName = "game/" + *sib1, .payload = "1", .method = 0},
            {.rawName = "game/" + *sib2, .payload = "2", .method = 0},
            {.rawName = "game/" + *sib3, .payload = "3", .method = 0},
            {.rawName = "game/" + *sjisKanji, .payload = "4", .method = 0},
        };
        QVERIFY(writeZip(zipPath, specs));

        const auto plan = ZipArchiveRecovery::scan(zipPath);
        QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
        const auto val = ZipArchiveRecovery::validate(plan);
        QVERIFY(val.valid());
        QVERIFY(val.paths.contains(QString::fromUtf8("game/設定.txt")));
        bool sawBoost = false;
        for (const auto& e : plan.entries) {
            if (e.selectedName == QString::fromUtf8("設定.txt") && e.currentCandidate())
                sawBoost = e.currentCandidate()->siblingBoosted;
        }
        QVERIFY(sawBoost);
    }

    void securityBlocksZipSlipEncryptedUnsupportedAndBombs() {
        QTemporaryDir dir;

        // 1. Zip Slip traversal
        const QString slipZip = dir.filePath("slip.zip");
        QVERIFY(writeZip(slipZip, {{.rawName = "../evil.txt", .payload = "bad", .method = 0}}));
        const auto slipPlan = ZipArchiveRecovery::scan(slipZip);
        QVERIFY(slipPlan.error.isEmpty());
        QVERIFY(!ZipArchiveRecovery::validate(slipPlan).valid());
        QVERIFY(!ZipArchiveRecovery::extract(slipPlan, dir.filePath("out-slip")).success);

        // 2. Absolute path
        const QString absZip = dir.filePath("abs.zip");
        QVERIFY(writeZip(absZip, {{.rawName = "/etc/passwd", .payload = "bad", .method = 0}}));
        const auto absPlan = ZipArchiveRecovery::scan(absZip);
        QVERIFY(!ZipArchiveRecovery::validate(absPlan).valid());

        // 3. Encrypted entry
        const QString encZip = dir.filePath("enc.zip");
        QVERIFY(writeZip(encZip, {{.rawName = "secret.txt", .payload = "cipher", .flags = 0x0001u, .method = 8}}));
        const auto encPlan = ZipArchiveRecovery::scan(encZip);
        QVERIFY(!ZipArchiveRecovery::validate(encPlan).valid());
        QVERIFY(ZipArchiveRecovery::validate(encPlan).issueCount == 1);

        // 4. Unsupported compression method (LZMA = 14)
        const QString lzmaZip = dir.filePath("lzma.zip");
        QVERIFY(writeZip(lzmaZip, {{.rawName = "data.bin", .payload = "raw", .flags = 0, .method = 14}}));
        const auto lzmaPlan = ZipArchiveRecovery::scan(lzmaZip);
        QVERIFY(!ZipArchiveRecovery::validate(lzmaPlan).valid());
        QVERIFY(ZipArchiveRecovery::validate(lzmaPlan).errors.first().contains("LZMA"));

        // 5. Unix symlink is ignored safely (never written to disk)
        const QString symZip = dir.filePath("sym.zip");
        QVERIFY(writeZip(symZip, {
            {.rawName = "safe.txt", .payload = "ok", .method = 0},
            {.rawName = "link.txt", .payload = "/etc/passwd", .method = 0,
             .versionMadeBy = static_cast<quint16>((3u << 8) | 20u), .extAttr = 0xA1FF0000u},
        }));
        const auto symPlan = ZipArchiveRecovery::scan(symZip);
        const auto symVal = ZipArchiveRecovery::validate(symPlan);
        QVERIFY(symVal.valid());
        QCOMPARE(symVal.symlinkCount, 1);
        const QString symOut = dir.filePath("out-sym");
        const auto symRes = ZipArchiveRecovery::extract(symPlan, symOut);
        QVERIFY2(symRes.success, qPrintable(symRes.error));
        QCOMPARE(symRes.extractedFiles, 1);
        QCOMPARE(symRes.skippedSymlinks, 1);
        QVERIFY(QFileInfo::exists(symOut + "/safe.txt"));
        QVERIFY(!QFileInfo::exists(symOut + "/link.txt"));

        // 6. Compression bomb (high compression ratio: 2 MiB zeros compresses to ~2 KiB -> ratio ~1000x > 100x)
        const QString bombZip = dir.filePath("bomb.zip");
        QVERIFY(writeZip(bombZip, {{.rawName = "zeros.bin", .payload = QByteArray(2 * 1024 * 1024, '\0'), .method = 8}}));
        const auto bombPlan = ZipArchiveRecovery::scan(bombZip);
        QVERIFY(!bombPlan.error.isEmpty());
        QVERIFY(bombPlan.error.contains("ratio", Qt::CaseInsensitive));

        // 7. Declared size lie (header claims 100 bytes, deflate stream expands to 4096 bytes)
        const QString lieZip = dir.filePath("lie.zip");
        QVERIFY(writeZip(lieZip, {{.rawName = "lie.bin", .payload = QByteArray(4096, 'A'), .method = 8,
                                   .overrideUncompressedSize = true, .customUncompressedSize = 100}}));
        const auto liePlan = ZipArchiveRecovery::scan(lieZip);
        QVERIFY(liePlan.error.isEmpty());
        const auto lieRes = ZipArchiveRecovery::extract(liePlan, dir.filePath("out-lie"));
        QVERIFY(!lieRes.success);

        // 8. Corrupted CRC-32 caught during extraction
        const QString crcZip = dir.filePath("crc.zip");
        QVERIFY(writeZip(crcZip, {{.rawName = "badcrc.txt", .payload = "hello world", .method = 8,
                                   .overrideCrc = true, .customCrc = 0xDEADBEEFu}}));
        const auto crcPlan = ZipArchiveRecovery::scan(crcZip);
        QVERIFY(crcPlan.error.isEmpty());
        const auto crcRes = ZipArchiveRecovery::extract(crcPlan, dir.filePath("out-crc"));
        QVERIFY(!crcRes.success);
        QVERIFY(crcRes.error.contains("CRC-32"));

        // 9. Case-insensitive conflict & Windows reserved name blocked
        const QString conflictZip = dir.filePath("conflict.zip");
        QVERIFY(writeZip(conflictZip, {
            {.rawName = "ReadMe.txt", .payload = "a", .method = 0},
            {.rawName = "readme.txt", .payload = "b", .method = 0},
        }));
        const auto conflictPlan = ZipArchiveRecovery::scan(conflictZip);
        QVERIFY(!ZipArchiveRecovery::validate(conflictPlan).valid());

        const QString devZip = dir.filePath("dev.zip");
        QVERIFY(writeZip(devZip, {{.rawName = "CON.txt", .payload = "x", .method = 0}}));
        QVERIFY(!ZipArchiveRecovery::validate(ZipArchiveRecovery::scan(devZip)).valid());

        // 10. Source ZIP modified between scan and extract -> SHA-256 check refuses
        const QString tamZip = dir.filePath("tamper.zip");
        QVERIFY(writeZip(tamZip, {{.rawName = "a.txt", .payload = "orig", .method = 0}}));
        const auto tamPlan = ZipArchiveRecovery::scan(tamZip);
        QVERIFY(tamPlan.error.isEmpty());
        QVERIFY(writeZip(tamZip, {{.rawName = "a.txt", .payload = "hack", .method = 0}}));
        const auto tamRes = ZipArchiveRecovery::extract(tamPlan, dir.filePath("out-tamper"));
        QVERIFY(!tamRes.success);
        QVERIFY(tamRes.error.contains("changed"));
    }
};

QTEST_MAIN(TestZipArchiveRecovery)
#include "TestZipArchiveRecovery.moc"
