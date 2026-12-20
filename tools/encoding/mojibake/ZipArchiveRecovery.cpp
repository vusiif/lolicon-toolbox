#include "ZipArchiveRecovery.h"
#include "CandidateScorer.h"
#include "EncodingConverter.h"
#include "FilenameRecovery.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStringDecoder>
#include <algorithm>
#include <array>
#include <limits>
#include <zlib.h>

namespace mojibake {
namespace {

QString tr(const char* text) { return QCoreApplication::translate("mojibake::ZipArchiveRecovery", text); }
bool cancelled(const Cancellation& token) { return token && token->load(); }
bool isLink(const QFileInfo& info) { return info.isSymLink() || info.isJunction(); }

quint16 readLE16(const char* p) {
    const auto* u = reinterpret_cast<const unsigned char*>(p);
    return static_cast<quint16>(u[0]) | (static_cast<quint16>(u[1]) << 8);
}

quint32 readLE32(const char* p) {
    const auto* u = reinterpret_cast<const unsigned char*>(p);
    return static_cast<quint32>(u[0])
        | (static_cast<quint32>(u[1]) << 8)
        | (static_cast<quint32>(u[2]) << 16)
        | (static_cast<quint32>(u[3]) << 24);
}

quint64 readLE64(const char* p) {
    return static_cast<quint64>(readLE32(p)) | (static_cast<quint64>(readLE32(p + 4)) << 32);
}

bool isPureAscii(const QByteArray& bytes) {
    return std::ranges::all_of(bytes, [](const char c) { return static_cast<unsigned char>(c) < 0x80; });
}

bool isHan(const char32_t u) {
    return (u >= 0x3400 && u <= 0x4dbf) || (u >= 0x4e00 && u <= 0x9fff)
        || (u >= 0xf900 && u <= 0xfaff) || (u >= 0x20000 && u <= 0x3134f);
}

bool isKana(const char32_t u) { return u >= 0x3041 && u <= 0x30ff; }
bool isHangul(const char32_t u) { return u >= 0xac00 && u <= 0xd7a3; }

bool isJapanesePunct(const char32_t u) {
    return u == 0x30fc || u == 0x30fb || u == 0x300c || u == 0x300d
        || u == 0x300e || u == 0x300f || u == 0x3010 || u == 0x3011 || u == 0x301c;
}

bool isCjkPunct(const char32_t u) {
    return (u >= 0x3001 && u <= 0x3017) || u == 0xff08 || u == 0xff09
        || u == 0xff0c || u == 0xff01 || u == 0xff1a || u == 0xff1b || u == 0x2014;
}

bool isWesternDebrisSymbol(const char32_t u) {
    if (u >= 0x00a0 && u <= 0x00bf) return true;
    if (u == 0x00d7 || u == 0x00f7) return true;
    if (u >= 0x2013 && u <= 0x2026) return true;
    return u == 0x20ac || u == 0x0192 || u == 0x02c6 || u == 0x02dc
        || u == 0x2122 || u == 0x2030 || u == 0x2039 || u == 0x203a;
}

struct CodecCommonSets {
    QSet<char32_t> gb2312;
    QSet<char32_t> big5;
    QSet<char32_t> jis;
};

CodecCommonSets buildCodecCommonSets() {
    CodecCommonSets sets;
    const auto fill = [](QSet<char32_t>& target, const char* codec, const int leadFrom, const int leadTo, auto trailOk, auto pairOk) {
        QStringDecoder decoder(codec, QStringConverter::Flag::Stateless);
        for (int lead = leadFrom; lead <= leadTo; ++lead) {
            for (int trail = 0x40; trail <= 0xfe; ++trail) {
                if (!trailOk(trail) || !pairOk(lead, trail)) continue;
                const char bytes[2] = {static_cast<char>(lead), static_cast<char>(trail)};
                const QString text = decoder.decode(QByteArrayView(bytes, 2));
                if (decoder.hasError()) {
                    decoder.resetState();
                    continue;
                }
                if (text.size() == 1 && text[0] != QChar(0xfffd) && text[0].unicode() >= 0x80)
                    target.insert(text[0].unicode());
            }
        }
    };
    const auto high = [](const int t) { return t >= 0xa1 && t <= 0xfe; };
    fill(sets.gb2312, "GBK", 0xb0, 0xd7, high, [](const int lead, const int trail) { return lead < 0xd7 || trail <= 0xf9; });
    fill(sets.big5, "Big5", 0xa4, 0xc6,
         [](const int t) { return (t >= 0x40 && t <= 0x7e) || (t >= 0xa1 && t <= 0xfe); },
         [](const int lead, const int trail) { return lead < 0xc6 || trail <= 0x7e; });
    fill(sets.jis, "Shift_JIS", 0x88, 0x98,
         [](const int t) { return (t >= 0x40 && t <= 0x7e) || (t >= 0x80 && t <= 0xfc); },
         [](const int lead, const int trail) { return (lead > 0x88 || trail >= 0x9f) && (lead < 0x98 || trail <= 0x72); });
    return sets;
}

const CodecCommonSets& codecCommonSets() {
    static const CodecCommonSets sets = buildCodecCommonSets();
    return sets;
}

double scoreSegmentCandidate(const QString& decoded, const bool directory, const Encoding enc) {
    const int dot = directory ? -1 : decoded.lastIndexOf('.');
    const QString stem = dot > 0 ? decoded.left(dot) : decoded;
    double bad = CandidateScorer::anomalies(stem);
    bad += CandidateScorer::scriptPenalty(stem, enc);
    if (!FilenameRecovery::invalidName(decoded).isEmpty()) bad += 12.0;

    const auto& sets = codecCommonSets();
    const auto ucs = stem.toUcs4();
    int kanaCount = 0;
    int hangulCount = 0;
    int jpPunctCount = 0;
    int cjkPunctCount = 0;
    int westernDebris = 0;
    int nonAsciiCount = 0;
    int cjkTotal = 0;
    for (const char32_t u : ucs) {
        if (u >= 0x80) ++nonAsciiCount;
        if (isKana(u)) ++kanaCount;
        if (isHangul(u)) ++hangulCount;
        if (isJapanesePunct(u)) ++jpPunctCount;
        if (isCjkPunct(u)) ++cjkPunctCount;
        if (isWesternDebrisSymbol(u)) ++westernDebris;
        if (isHan(u)) {
            ++cjkTotal;
            if ((enc == Encoding::Gbk || enc == Encoding::Gb18030) && !sets.gb2312.contains(u)) bad += 1.5;
            else if (enc == Encoding::Big5 && !sets.big5.contains(u)) bad += 1.5;
            else if (enc == Encoding::ShiftJis && !sets.jis.contains(u)) bad += 1.5;
            else if (enc == Encoding::EucKr) bad += 1.0;
        }
    }

    double bonus = 0.0;
    if (enc == Encoding::ShiftJis) {
        bonus += 4.0 * std::min(kanaCount, 6);
        bonus += 1.0 * std::min(jpPunctCount, 3);
    } else if (enc == Encoding::EucKr) {
        bonus += 4.0 * std::min(hangulCount, 6);
    } else if (enc == Encoding::Gbk || enc == Encoding::Gb18030 || enc == Encoding::Big5) {
        bonus += 0.5 * std::min(cjkPunctCount, 2);
    } else if (enc == Encoding::Windows1252 || enc == Encoding::Latin1) {
        bad += 2.0 * westernDebris;
        if (nonAsciiCount >= 2 && nonAsciiCount * 2 >= stem.size()) bad += 1.5;
    } else if (enc == Encoding::Utf8 && bad == 0.0 && (cjkTotal > 0 || kanaCount > 0 || hangulCount > 0 || nonAsciiCount >= 2)) {
        bonus += 4.0;
    }

    const double len = std::max<double>(4.0, static_cast<double>(stem.size()));
    double value = 100.0 / (1.0 + 3.5 * bad / len);
    if (enc == Encoding::Utf8) {
        // Prefer strict non-ASCII UTF-8 over coincidental legacy matches.
    } else if (enc == Encoding::Windows1252 || enc == Encoding::Latin1) {
        value -= (enc == Encoding::Windows1252 ? 10.0 : 12.0);
    } else {
        value -= 6.0 + CandidateScorer::legacyPrior(enc);
    }
    value += bonus;
    return std::clamp(value, 0.0, 100.0);
}

QList<ZipNameCandidate> detectSegmentCandidates(const QByteArray& rawSegment, const bool directory) {
    QList<ZipNameCandidate> list;
    const QList<Encoding> supported = EncodingConverter::supported(false);
    const std::array<Encoding, 8> order{
        Encoding::Utf8, Encoding::Gbk, Encoding::ShiftJis, Encoding::Big5,
        Encoding::EucKr, Encoding::Gb18030, Encoding::Windows1252, Encoding::Latin1
    };
    bool gbkSucceeded = false;
    bool cp1252Succeeded = false;
    QString cp1252Text;
    for (const Encoding enc : order) {
        if (!supported.contains(enc)) continue;
        if (enc == Encoding::Gb18030 && gbkSucceeded) continue;
        const auto decoded = EncodingConverter::decode(rawSegment, enc);
        if (!decoded) continue;
        if (enc == Encoding::Gbk) gbkSucceeded = true;
        if (enc == Encoding::Windows1252) {
            cp1252Succeeded = true;
            cp1252Text = *decoded;
        }
        if (enc == Encoding::Latin1 && cp1252Succeeded && *decoded == cp1252Text) continue;
        if (std::ranges::any_of(list, [&](const ZipNameCandidate& c) { return c.name == *decoded; })) continue;
        list.append({
            .name = *decoded,
            .encoding = enc,
            .score = scoreSegmentCandidate(*decoded, directory, enc),
            .siblingBoosted = false,
        });
    }
    std::ranges::stable_sort(list, [](const ZipNameCandidate& a, const ZipNameCandidate& b) {
        if (std::abs(a.score - b.score) > 1e-6) return a.score > b.score;
        return static_cast<int>(a.encoding) < static_cast<int>(b.encoding);
    });
    if (list.size() > 5) list.resize(5);
    return list;
}

void applySiblingPrior(QList<ZipEntry>& entries) {
    // Pass 1: Gather high-confidence encoding votes per parent directory.
    QHash<int, QHash<Encoding, double>> dirVotes;
    QHash<int, double> dirTotalVotes;
    QHash<int, Encoding> dirSelfConfident;

    for (int i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (e.nameSource != ZipNameSource::Detected || e.candidates.isEmpty()) continue;
        const double top = e.candidates[0].score;
        const double second = e.candidates.size() > 1 ? e.candidates[1].score : 0.0;
        const double margin = top - second;
        if (top >= 75.0 && margin >= 5.0) {
            const Encoding winner = e.candidates[0].encoding;
            const double weight = margin >= 18.0 ? 2.0 : 1.0;
            dirVotes[e.parent][winner] += weight;
            dirTotalVotes[e.parent] += weight;
            if (e.directory) dirSelfConfident.insert(i, winner);
        }
    }

    // Pass 2: Boost candidates matching the directory's sibling/parent prior,
    // bounded so it resolves close ties without overriding clear mixed-encoding files.
    for (auto& e : entries) {
        if (e.nameSource != ZipNameSource::Detected || e.candidates.isEmpty()) continue;
        const double topBefore = e.candidates[0].score;
        const double secondBefore = e.candidates.size() > 1 ? e.candidates[1].score : 0.0;
        // Subtract self vote so an entry does not boost itself.
        const bool selfVoted = topBefore >= 75.0 && (topBefore - secondBefore) >= 5.0;
        const double selfWeight = selfVoted ? ((topBefore - secondBefore) >= 18.0 ? 2.0 : 1.0) : 0.0;
        const double totalOther = dirTotalVotes.value(e.parent, 0.0) - selfWeight;

        const auto parentIt = dirSelfConfident.constFind(e.parent);
        const bool hasParentPrior = parentIt != dirSelfConfident.cend();

        if (totalOther <= 0.0 && !hasParentPrior) continue;

        const auto& votes = dirVotes[e.parent];
        for (auto& cand : e.candidates) {
            double boost = 0.0;
            if (totalOther > 0.0) {
                double encVote = votes.value(cand.encoding, 0.0);
                if (selfVoted && cand.encoding == e.candidates[0].encoding) encVote = std::max(0.0, encVote - selfWeight);
                const double share = encVote / totalOther;
                if (encVote >= 1.0 && share >= 0.4) {
                    const double cap = encVote >= 2.0 ? 5.0 : 3.0;
                    boost += cap * share;
                }
            }
            if (hasParentPrior && *parentIt == cand.encoding) boost += 1.5;
            if (boost > 0.0) {
                cand.score = std::clamp(cand.score + boost, 0.0, 100.0);
                cand.siblingBoosted = true;
            }
        }
        std::ranges::stable_sort(e.candidates, [](const ZipNameCandidate& a, const ZipNameCandidate& b) {
            if (std::abs(a.score - b.score) > 1e-6) return a.score > b.score;
            return static_cast<int>(a.encoding) < static_cast<int>(b.encoding);
        });
        e.selectedCandidate = 0;
        e.selectedName = e.candidates[0].name;
    }
}

struct ParsedRecord {
    QByteArray rawName;
    QString verifiedUtf8Path;
    ZipNameSource fixedSource = ZipNameSource::Detected;
    bool hasFixedUtf8 = false;
    bool directory = false;
    ZipEntryIssue issue = ZipEntryIssue::None;
    quint16 compressionMethod = 0;
    quint16 generalFlags = 0;
    quint32 crc32 = 0;
    quint64 compressedSize = 0;
    quint64 uncompressedSize = 0;
    quint64 localHeaderOffset = 0;
};

std::optional<QByteArray> hashFile(QFile& file, const Cancellation& cancel, const ZipProgressPtr& progress) {
    if (!file.seek(0)) return std::nullopt;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 total = 0;
    while (!file.atEnd()) {
        if (cancelled(cancel)) return std::nullopt;
        const QByteArray chunk = file.read(1024 * 1024);
        if (file.error() != QFileDevice::NoError) return std::nullopt;
        hash.addData(chunk);
        total += chunk.size();
        if (progress) progress->bytes.store(total);
    }
    return hash.result();
}

bool findCentralDirectory(QFile& file, const qint64 fileSize, quint64& entryCount, quint64& cdSize, quint64& cdOffset, QString& error) {
    constexpr qint64 MinEocd = 22;
    constexpr qint64 MaxSearch = 65535 + MinEocd;
    if (fileSize < MinEocd) {
        error = tr("The file is too small to be a valid ZIP archive.");
        return false;
    }
    const qint64 searchSize = std::min(fileSize, MaxSearch);
    const qint64 searchStart = fileSize - searchSize;
    if (!file.seek(searchStart)) {
        error = tr("Could not read the ZIP archive.");
        return false;
    }
    const QByteArray tail = file.read(searchSize);
    if (tail.size() != searchSize) {
        error = tr("Could not read the ZIP archive.");
        return false;
    }

    qint64 eocdRel = -1;
    for (qint64 i = searchSize - MinEocd; i >= 0; --i) {
        if (readLE32(tail.constData() + i) == 0x06054b50u) {
            const quint16 commentLen = readLE16(tail.constData() + i + 20);
            if (i + MinEocd + commentLen == searchSize) {
                eocdRel = i;
                break;
            }
        }
    }
    if (eocdRel < 0) {
        error = tr("Could not find the ZIP central directory. The file may be corrupted or not a ZIP archive.");
        return false;
    }

    const char* eocd = tail.constData() + eocdRel;
    const quint16 diskNumber = readLE16(eocd + 4);
    const quint16 cdStartDisk = readLE16(eocd + 6);
    const quint16 diskEntries = readLE16(eocd + 8);
    const quint16 totalEntries = readLE16(eocd + 10);
    const quint32 size32 = readLE32(eocd + 12);
    const quint32 offset32 = readLE32(eocd + 16);

    const qint64 eocdAbs = searchStart + eocdRel;
    bool usedZip64 = false;
    if (eocdAbs >= 20) {
        if (!file.seek(eocdAbs - 20)) {
            error = tr("Could not read the ZIP archive.");
            return false;
        }
        const QByteArray loc = file.read(20);
        if (loc.size() == 20 && readLE32(loc.constData()) == 0x07064b50u) {
            const quint32 zip64Disk = readLE32(loc.constData() + 4);
            const quint64 zip64EocdOffset = readLE64(loc.constData() + 8);
            const quint32 totalDisks = readLE32(loc.constData() + 16);
            if (zip64Disk != 0 || totalDisks > 1) {
                error = tr("Multi-part ZIP archives are not supported.");
                return false;
            }
            if (zip64EocdOffset + 56 > static_cast<quint64>(fileSize)) {
                error = tr("Corrupted ZIP64 header.");
                return false;
            }
            if (!file.seek(static_cast<qint64>(zip64EocdOffset))) {
                error = tr("Could not read the ZIP archive.");
                return false;
            }
            const QByteArray z64 = file.read(56);
            if (z64.size() != 56 || readLE32(z64.constData()) != 0x06064b50u) {
                error = tr("Corrupted ZIP64 header.");
                return false;
            }
            const quint32 z64DiskNum = readLE32(z64.constData() + 16);
            const quint32 z64CdDisk = readLE32(z64.constData() + 20);
            if (z64DiskNum != 0 || z64CdDisk != 0) {
                error = tr("Multi-part ZIP archives are not supported.");
                return false;
            }
            entryCount = readLE64(z64.constData() + 32);
            cdSize = readLE64(z64.constData() + 40);
            cdOffset = readLE64(z64.constData() + 48);
            usedZip64 = true;
        }
    }

    if (!usedZip64) {
        if (diskNumber != 0 || cdStartDisk != 0 || diskEntries != totalEntries) {
            error = tr("Multi-part ZIP archives are not supported.");
            return false;
        }
        entryCount = totalEntries;
        cdSize = size32;
        cdOffset = offset32;
    }

    if (cdOffset > static_cast<quint64>(fileSize) || cdSize > static_cast<quint64>(fileSize) - cdOffset) {
        error = tr("The ZIP central directory extends past the end of the file.");
        return false;
    }
    if (entryCount > static_cast<quint64>(ZipArchiveRecovery::MaxEntries)) {
        error = tr("Archive exceeds the safety limit of 5,000 entries.");
        return false;
    }
    return true;
}

bool containsPath(const QString& parent, const QString& child) {
    const auto a = QDir::cleanPath(parent), b = QDir::cleanPath(child);
    return a.compare(b, Qt::CaseInsensitive) == 0 || b.startsWith(a.endsWith('/') ? a : a + '/', Qt::CaseInsensitive);
}

} // namespace

bool ZipValidation::valid() const {
    return std::ranges::all_of(errors, [](const QString& error) { return error.isEmpty(); });
}

QString ZipArchiveRecovery::compressionMethodName(const quint16 method) {
    switch (method) {
    case 0: return tr("Store");
    case 8: return tr("Deflate");
    case 9: return tr("Deflate64");
    case 12: return tr("BZIP2");
    case 14: return tr("LZMA");
    case 93: return tr("Zstd");
    case 99: return tr("AES encrypted");
    default: return tr("Method %1").arg(method);
    }
}

ZipPlan ZipArchiveRecovery::scan(const QString& archivePath, const Cancellation& cancel, const ZipProgressPtr& progress) {
    ZipPlan plan;
    const QFileInfo info(archivePath);
    if (isLink(info) || !info.isFile()) {
        plan.error = tr("Choose a regular ZIP file, not a directory or link.");
        return plan;
    }
    plan.archivePath = info.canonicalFilePath();
    if (plan.archivePath.isEmpty()) {
        plan.error = tr("The ZIP archive is not accessible.");
        return plan;
    }
    QFile file(plan.archivePath);
    if (!file.open(QIODevice::ReadOnly)) {
        plan.error = tr("The ZIP archive cannot be opened for reading.");
        return plan;
    }
    const qint64 fileSize = file.size();
    plan.archiveSize = fileSize;
    if (fileSize > MaxArchiveBytes) {
        plan.error = tr("Archive exceeds the 512 MiB file size limit.");
        return plan;
    }

    const auto hash = hashFile(file, cancel, progress);
    if (cancelled(cancel)) {
        plan.cancelled = true;
        return plan;
    }
    if (!hash) {
        plan.error = tr("Could not read the ZIP archive.");
        return plan;
    }
    plan.archiveHash = *hash;

    quint64 entryCount = 0, cdSize = 0, cdOffset = 0;
    if (!findCentralDirectory(file, fileSize, entryCount, cdSize, cdOffset, plan.error)) return plan;
    if (progress) progress->total.store(static_cast<int>(entryCount));

    if (!file.seek(static_cast<qint64>(cdOffset))) {
        plan.error = tr("Could not read the ZIP central directory.");
        return plan;
    }
    const QByteArray cdData = file.read(static_cast<qint64>(cdSize));
    if (static_cast<quint64>(cdData.size()) != cdSize) {
        plan.error = tr("Could not read the complete ZIP central directory.");
        return plan;
    }

    QList<ParsedRecord> records;
    records.reserve(static_cast<qsizetype>(entryCount));
    quint64 pos = 0;
    for (quint64 idx = 0; idx < entryCount; ++idx) {
        if (cancelled(cancel)) {
            plan.cancelled = true;
            return plan;
        }
        if (pos + 46 > cdSize) {
            plan.error = tr("Corrupted ZIP central directory entry.");
            return plan;
        }
        const char* hdr = cdData.constData() + pos;
        if (readLE32(hdr) != 0x02014b50u) {
            plan.error = tr("Corrupted ZIP central directory signature.");
            return plan;
        }
        const quint16 versionMadeBy = readLE16(hdr + 4);
        const quint16 flags = readLE16(hdr + 8);
        const quint16 method = readLE16(hdr + 10);
        const quint32 crc = readLE32(hdr + 16);
        quint64 compSize = readLE32(hdr + 20);
        quint64 uncompSize = readLE32(hdr + 24);
        const quint16 nameLen = readLE16(hdr + 28);
        const quint16 extraLen = readLE16(hdr + 30);
        const quint16 commentLen = readLE16(hdr + 32);
        const quint32 extAttr = readLE32(hdr + 38);
        quint64 localOff = readLE32(hdr + 42);

        const quint64 recordTotal = 46ULL + nameLen + extraLen + commentLen;
        if (pos + recordTotal > cdSize) {
            plan.error = tr("Corrupted ZIP central directory entry bounds.");
            return plan;
        }

        const QByteArray rawName(hdr + 46, nameLen);
        const char* extraPtr = hdr + 46 + nameLen;
        QString unicodeExtraPath;

        quint16 ePos = 0;
        while (static_cast<quint32>(ePos) + 4 <= extraLen) {
            const quint16 headerId = readLE16(extraPtr + ePos);
            const quint16 dataSize = readLE16(extraPtr + ePos + 2);
            ePos += 4;
            if (static_cast<quint32>(ePos) + dataSize > extraLen) break;
            const char* dataPtr = extraPtr + ePos;
            if (headerId == 0x0001u) {
                quint16 zPos = 0;
                if (uncompSize == 0xFFFFFFFFu && zPos + 8 <= dataSize) {
                    uncompSize = readLE64(dataPtr + zPos);
                    zPos += 8;
                }
                if (compSize == 0xFFFFFFFFu && zPos + 8 <= dataSize) {
                    compSize = readLE64(dataPtr + zPos);
                    zPos += 8;
                }
                if (localOff == 0xFFFFFFFFu && zPos + 8 <= dataSize) {
                    localOff = readLE64(dataPtr + zPos);
                    zPos += 8;
                }
            } else if (headerId == 0x7075u && dataSize >= 5 && static_cast<unsigned char>(dataPtr[0]) == 1u) {
                const quint32 expectedCrc = readLE32(dataPtr + 1);
                const quint32 actualCrc = static_cast<quint32>(::crc32(
                    0L, reinterpret_cast<const Bytef*>(rawName.constData()), static_cast<uInt>(rawName.size())));
                if (expectedCrc == actualCrc) {
                    const QByteArray utf8Bytes(dataPtr + 5, dataSize - 5);
                    if (const auto decoded = EncodingConverter::decode(utf8Bytes, Encoding::Utf8); decoded && !decoded->isEmpty())
                        unicodeExtraPath = *decoded;
                }
            }
            ePos += dataSize;
        }

        pos += recordTotal;

        const quint8 hostOs = static_cast<quint8>(versionMadeBy >> 8);
        const bool isSymlink = (hostOs == 3) && (((extAttr >> 16) & 0xF000u) == 0xA000u);
        const bool isDirectory = !isSymlink && (rawName.endsWith('/') || (hostOs == 0 && uncompSize == 0 && (extAttr & 0x10u) != 0));

        ParsedRecord rec;
        rec.rawName = rawName;
        rec.directory = isDirectory;
        rec.compressionMethod = method;
        rec.generalFlags = flags;
        rec.crc32 = crc;
        rec.compressedSize = compSize;
        rec.uncompressedSize = uncompSize;
        rec.localHeaderOffset = localOff;

        if (!unicodeExtraPath.isEmpty()) {
            rec.verifiedUtf8Path = unicodeExtraPath;
            rec.fixedSource = ZipNameSource::UnicodeExtraField;
            rec.hasFixedUtf8 = true;
        } else if ((flags & 0x0800u) != 0) {
            if (const auto decoded = EncodingConverter::decode(rawName, Encoding::Utf8)) {
                rec.verifiedUtf8Path = *decoded;
                rec.fixedSource = ZipNameSource::Utf8Flag;
                rec.hasFixedUtf8 = true;
            }
        }

        if (isSymlink) {
            rec.issue = ZipEntryIssue::Symlink;
        } else if ((flags & 0x0001u) != 0 || (flags & 0x0040u) != 0 || method == 99) {
            rec.issue = ZipEntryIssue::Encrypted;
        } else if (!isDirectory && method != 0 && method != 8) {
            rec.issue = ZipEntryIssue::UnsupportedMethod;
        }

        if (!isDirectory && !isSymlink) {
            if (uncompSize > MaxEntryUncompressedBytes) {
                plan.error = tr("An entry exceeds the 256 MiB single-file safety limit.");
                return plan;
            }
            if (uncompSize > MaxTotalUncompressedBytes - plan.totalUncompressedBytes) {
                plan.error = tr("Archive exceeds the 512 MiB total uncompressed safety limit.");
                return plan;
            }
            if (uncompSize > RatioCheckThreshold && (compSize == 0 || uncompSize / compSize > MaxCompressionRatio)) {
                plan.error = tr("Suspicious compression ratio detected (possible zip bomb).");
                return plan;
            }
            plan.totalCompressedBytes += compSize;
            plan.totalUncompressedBytes += uncompSize;
        }

        records.append(std::move(rec));
        if (progress) progress->processed.store(static_cast<int>(idx + 1));
    }

    if (plan.totalUncompressedBytes > RatioCheckThreshold
        && (plan.archiveSize <= 0 || plan.totalUncompressedBytes / static_cast<quint64>(plan.archiveSize) > MaxCompressionRatio)) {
        plan.error = tr("Suspicious archive-wide compression ratio detected (possible zip bomb).");
        return plan;
    }

    // Build directory-first tree keyed by (parentIndex, rawSegmentBytes).
    QHash<QByteArray, int> dirMap;
    QHash<QByteArray, int> fileSeen;

    const auto makeKey = [](const int parent, const QByteArray& segKey) {
        return QByteArray::number(parent) + '\0' + segKey;
    };

    const auto populateSegmentName = [](ZipEntry& entry, const bool fixedUtf8, const QString& fixedText, const ZipNameSource fixedSource) {
        if (entry.unsafeRawPath) {
            entry.selectedName = QString::fromLatin1(entry.rawSegment);
            return;
        }
        if (fixedUtf8) {
            entry.nameSource = isPureAscii(entry.rawSegment) && fixedSource != ZipNameSource::UnicodeExtraField
                ? ZipNameSource::Ascii
                : fixedSource;
            entry.selectedName = fixedText;
            entry.selectedCandidate = -1;
            return;
        }
        if (isPureAscii(entry.rawSegment)) {
            entry.nameSource = ZipNameSource::Ascii;
            entry.selectedName = QString::fromLatin1(entry.rawSegment);
            entry.selectedCandidate = -1;
            return;
        }
        entry.nameSource = ZipNameSource::Detected;
        entry.candidates = detectSegmentCandidates(entry.rawSegment, entry.directory);
        if (!entry.candidates.isEmpty()) {
            entry.selectedCandidate = 0;
            entry.selectedName = entry.candidates[0].name;
        } else {
            entry.selectedCandidate = -1;
            entry.selectedName = QString::fromUtf8(entry.rawSegment);
        }
    };

    for (const auto& rec : records) {
        if (cancelled(cancel)) {
            plan.cancelled = true;
            return plan;
        }

        const QByteArray effectiveBytes = rec.hasFixedUtf8 ? rec.verifiedUtf8Path.toUtf8() : rec.rawName;
        bool unsafe = false;
        QString unsafeReason;
        if (effectiveBytes.isEmpty() || effectiveBytes.contains('\0') || effectiveBytes.startsWith('/') || effectiveBytes.startsWith('\\')) {
            unsafe = true;
            unsafeReason = tr("Unsafe archive path (empty, NUL byte, or absolute path).");
        }

        QByteArray trimmed = effectiveBytes;
        while (rec.directory && trimmed.endsWith('/')) trimmed.chop(1);
        if (!unsafe && trimmed.isEmpty()) {
            unsafe = true;
            unsafeReason = tr("Unsafe archive path (empty root entry).");
        }

        if (unsafe) {
            if (plan.entries.size() >= MaxEntries) {
                plan.error = tr("Archive exceeds the safety limit of 5,000 entries.");
                return plan;
            }
            ZipEntry bad;
            bad.rawPath = rec.rawName;
            bad.rawSegment = rec.rawName;
            bad.parent = -1;
            bad.directory = rec.directory;
            bad.issue = rec.issue;
            bad.compressionMethod = rec.compressionMethod;
            bad.generalFlags = rec.generalFlags;
            bad.crc32 = rec.crc32;
            bad.compressedSize = rec.compressedSize;
            bad.uncompressedSize = rec.uncompressedSize;
            bad.localHeaderOffset = rec.localHeaderOffset;
            bad.unsafeRawPath = true;
            bad.rawError = unsafeReason;
            bad.selectedName = QString::fromUtf8(rec.rawName.isEmpty() ? QByteArrayLiteral("<empty>") : rec.rawName);
            plan.entries.append(std::move(bad));
            continue;
        }

        const QList<QByteArray> segments = trimmed.split('/');
        if (segments.size() > MaxDepth) {
            plan.error = tr("Archive exceeds the maximum directory nesting depth of 32 levels.");
            return plan;
        }

        // Check for empty interior segment (e.g. "a//b") or explicit "." / ".." traversal segments.
        bool hasTraversal = false;
        for (const auto& seg : segments) {
            if (seg.isEmpty() || seg == "." || seg == "..") {
                hasTraversal = true;
                break;
            }
        }
        if (hasTraversal) {
            if (plan.entries.size() >= MaxEntries) {
                plan.error = tr("Archive exceeds the safety limit of 5,000 entries.");
                return plan;
            }
            ZipEntry bad;
            bad.rawPath = rec.rawName;
            bad.rawSegment = rec.rawName;
            bad.parent = -1;
            bad.directory = rec.directory;
            bad.issue = rec.issue;
            bad.compressionMethod = rec.compressionMethod;
            bad.generalFlags = rec.generalFlags;
            bad.crc32 = rec.crc32;
            bad.compressedSize = rec.compressedSize;
            bad.uncompressedSize = rec.uncompressedSize;
            bad.localHeaderOffset = rec.localHeaderOffset;
            bad.unsafeRawPath = true;
            bad.rawError = tr("Unsafe archive path (parent directory traversal or empty segment).");
            bad.selectedName = QString::fromUtf8(rec.rawName);
            plan.entries.append(std::move(bad));
            continue;
        }

        int parentIdx = -1;
        const qsizetype dirDepth = rec.directory ? segments.size() : segments.size() - 1;
        for (qsizetype s = 0; s < dirDepth; ++s) {
            const QByteArray& seg = segments[s];
            const QByteArray key = makeKey(parentIdx, seg);
            if (const auto it = dirMap.constFind(key); it != dirMap.cend()) {
                parentIdx = *it;
                if (rec.directory && s + 1 == dirDepth) {
                    auto& existing = plan.entries[parentIdx];
                    existing.syntheticDirectory = false;
                    if (existing.rawPath.isEmpty()) existing.rawPath = rec.rawName;
                    if (existing.issue == ZipEntryIssue::None && rec.issue != ZipEntryIssue::None) existing.issue = rec.issue;
                }
                continue;
            }
            if (plan.entries.size() >= MaxEntries) {
                plan.error = tr("Archive exceeds the safety limit of 5,000 entries.");
                return plan;
            }
            ZipEntry dirEntry;
            dirEntry.parent = parentIdx;
            dirEntry.directory = true;
            dirEntry.syntheticDirectory = !(rec.directory && s + 1 == dirDepth);
            dirEntry.rawSegment = seg;
            if (!dirEntry.syntheticDirectory) {
                dirEntry.rawPath = rec.rawName;
                dirEntry.issue = rec.issue;
                dirEntry.generalFlags = rec.generalFlags;
            }
            const QString fixedStr = rec.hasFixedUtf8 ? QString::fromUtf8(seg) : QString();
            populateSegmentName(dirEntry, rec.hasFixedUtf8, fixedStr, rec.fixedSource);
            const int newIdx = plan.entries.size();
            plan.entries.append(std::move(dirEntry));
            dirMap.insert(key, newIdx);
            parentIdx = newIdx;
        }

        if (!rec.directory) {
            if (plan.entries.size() >= MaxEntries) {
                plan.error = tr("Archive exceeds the safety limit of 5,000 entries.");
                return plan;
            }
            const QByteArray& leaf = segments.last();
            ZipEntry fileEntry;
            fileEntry.parent = parentIdx;
            fileEntry.directory = false;
            fileEntry.rawPath = rec.rawName;
            fileEntry.rawSegment = leaf;
            fileEntry.issue = rec.issue;
            fileEntry.compressionMethod = rec.compressionMethod;
            fileEntry.generalFlags = rec.generalFlags;
            fileEntry.crc32 = rec.crc32;
            fileEntry.compressedSize = rec.compressedSize;
            fileEntry.uncompressedSize = rec.uncompressedSize;
            fileEntry.localHeaderOffset = rec.localHeaderOffset;
            const QString fixedStr = rec.hasFixedUtf8 ? QString::fromUtf8(leaf) : QString();
            populateSegmentName(fileEntry, rec.hasFixedUtf8, fixedStr, rec.fixedSource);
            const QByteArray fKey = makeKey(parentIdx, leaf);
            if (fileSeen.contains(fKey)) {
                fileEntry.rawError = tr("Duplicate entry in archive.");
            } else {
                fileSeen.insert(fKey, plan.entries.size());
            }
            plan.entries.append(std::move(fileEntry));
        }
    }

    applySiblingPrior(plan.entries);
    if (cancelled(cancel)) plan.cancelled = true;
    return plan;
}

ZipValidation ZipArchiveRecovery::validate(const ZipPlan& plan) {
    ZipValidation result;
    result.errors = QStringList(plan.entries.size(), QString());
    QHash<QString, int> siblingNames;

    for (int i = 0; i < plan.entries.size(); ++i) {
        const auto& e = plan.entries[i];
        QString error;
        if (e.unsafeRawPath) {
            error = e.rawError.isEmpty() ? tr("Unsafe archive path.") : e.rawError;
        } else if (!e.rawError.isEmpty()) {
            error = e.rawError;
        } else if (e.issue == ZipEntryIssue::Symlink) {
            ++result.symlinkCount;
        } else if (e.issue == ZipEntryIssue::Encrypted) {
            error = tr("Encrypted entry is not supported.");
            ++result.issueCount;
        } else if (e.issue == ZipEntryIssue::UnsupportedMethod) {
            error = tr("Unsupported compression method (%1). Only Store and Deflate are supported.")
                .arg(compressionMethodName(e.compressionMethod));
            ++result.issueCount;
        }

        if (error.isEmpty() && e.issue != ZipEntryIssue::Symlink) {
            error = FilenameRecovery::invalidName(e.selectedName);
        }
        if (e.parent < -1 || e.parent >= i || (e.parent >= 0 && !plan.entries[e.parent].directory)) {
            error = tr("Invalid directory hierarchy.");
        } else {
            for (int anc = e.parent; anc >= 0; anc = plan.entries[anc].parent) {
                if (plan.entries[anc].issue == ZipEntryIssue::Symlink) {
                    error = tr("Entry sits beneath a symlink directory and cannot be extracted safely.");
                    break;
                }
            }
        }

        const QString parentPath = (e.parent >= 0 && e.parent < i) ? result.paths[e.parent] : QString();
        const QString fullPath = parentPath.isEmpty() ? e.selectedName : parentPath + '/' + e.selectedName;
        result.paths.append(fullPath);
        result.errors[i] = error;

        if (e.issue != ZipEntryIssue::Symlink && !e.unsafeRawPath) {
            const QString key = QString::number(e.parent) + ':' + e.selectedName.toCaseFolded();
            if (siblingNames.contains(key)) {
                const QString conflict = tr("Name conflict in the same directory (case-insensitive).");
                result.errors[i] = conflict;
                result.errors[siblingNames[key]] = conflict;
            } else {
                siblingNames.insert(key, i);
            }
        }
    }
    return result;
}

void ZipArchiveRecovery::applyRecommendedAll(ZipPlan& plan) {
    for (auto& e : plan.entries) {
        if (e.unsafeRawPath || e.candidates.isEmpty()) continue;
        e.selectedCandidate = 0;
        e.selectedName = e.candidates[0].name;
    }
}

int ZipArchiveRecovery::applyEncodingToDirectory(ZipPlan& plan, const int parentIndex, const Encoding encoding) {
    int changed = 0;
    for (auto& e : plan.entries) {
        if (e.parent != parentIndex || e.unsafeRawPath || e.nameSource != ZipNameSource::Detected) continue;
        for (int c = 0; c < e.candidates.size(); ++c) {
            if (e.candidates[c].encoding == encoding) {
                e.selectedCandidate = c;
                e.selectedName = e.candidates[c].name;
                ++changed;
                break;
            }
        }
    }
    return changed;
}

ZipExtractResult ZipArchiveRecovery::extract(const ZipPlan& plan, const QString& destination,
                                             const Cancellation& cancel, const ZipProgressPtr& progress) {
    ZipExtractResult result;
    const auto fail = [&](const QString& error) {
        result.error = error;
        result.cancelled = cancelled(cancel);
        return result;
    };

    const auto validation = validate(plan);
    if (!plan.error.isEmpty() || plan.cancelled || plan.archivePath.isEmpty() || !validation.valid())
        return fail(tr("The extraction plan contains errors. Fix them or scan the archive again."));

    const QFileInfo target(QDir::cleanPath(QFileInfo(destination).absoluteFilePath()));
    const QString parentDir = QFileInfo(target.absolutePath()).canonicalFilePath();
    if (parentDir.isEmpty() || !FilenameRecovery::invalidName(target.fileName()).isEmpty())
        return fail(tr("Choose a new output directory inside an existing parent directory."));
    result.destination = QDir(parentDir).filePath(target.fileName());
    if (containsPath(result.destination, plan.archivePath))
        return fail(tr("The output directory cannot contain the source archive."));
    if (target.exists() || isLink(target))
        return fail(tr("The output already exists. Choose a new directory; nothing is overwritten."));

    for (const auto& relPath : validation.paths) {
        if (result.destination.size() + relPath.size() + 1 >= 32760)
            return fail(tr("An output path is too long. Choose a shorter destination or name."));
    }

    const QFileInfo srcInfo(plan.archivePath);
    if (isLink(srcInfo) || !srcInfo.isFile())
        return fail(tr("The source ZIP archive changed or is unreadable. Scan again before extracting."));
    QFile archive(plan.archivePath);
    if (!archive.open(QIODevice::ReadOnly))
        return fail(tr("The source ZIP archive cannot be opened."));
    if (archive.size() != plan.archiveSize)
        return fail(tr("The source ZIP archive changed. Scan again before extracting."));
    const auto currentHash = hashFile(archive, cancel, {});
    if (cancelled(cancel)) return fail(tr("Extraction cancelled."));
    if (!currentHash || *currentHash != plan.archiveHash)
        return fail(tr("The source ZIP archive changed. Scan again before extracting."));

    if (!QDir(parentDir).mkdir(target.fileName()))
        return fail(tr("Cannot create the output directory. Nothing is overwritten."));
    result.outputCreated = true;

    if (progress) {
        progress->total.store(plan.entries.size());
        progress->processed.store(0);
        progress->bytes.store(0);
    }

    quint64 totalInflated = 0;
    constexpr int InBufSize = 65536;
    constexpr int OutBufSize = 131072;
    QByteArray inBuf(InBufSize, Qt::Uninitialized);
    QByteArray outBuf(OutBufSize, Qt::Uninitialized);

    for (int i = 0; i < plan.entries.size(); ++i) {
        if (cancelled(cancel)) return fail(tr("Extraction cancelled."));
        const auto& e = plan.entries[i];
        if (e.issue == ZipEntryIssue::Symlink) {
            ++result.skippedSymlinks;
            if (progress) progress->processed.store(i + 1);
            continue;
        }

        if (isLink(QFileInfo(result.destination)) || !QFileInfo(result.destination).isDir())
            return fail(tr("The output directory changed during extraction."));
        for (int anc = e.parent; anc >= 0; anc = plan.entries[anc].parent) {
            const QFileInfo ancInfo(QDir(result.destination).filePath(validation.paths[anc]));
            if (isLink(ancInfo) || !ancInfo.isDir())
                return fail(tr("The output directory changed during extraction."));
        }

        const QString outputPath = QDir(result.destination).filePath(validation.paths[i]);
        if (e.directory) {
            const QFileInfo outInfo(outputPath);
            if (!QDir(outInfo.absolutePath()).mkdir(outInfo.fileName()))
                return fail(tr("Could not create an extracted directory."));
            ++result.createdDirectories;
            if (progress) progress->processed.store(i + 1);
            continue;
        }

        // Read and verify Local File Header.
        if (e.localHeaderOffset + 30 > static_cast<quint64>(plan.archiveSize)
            || !archive.seek(static_cast<qint64>(e.localHeaderOffset))) {
            return fail(tr("Corrupted local file header offset in ZIP archive."));
        }
        const QByteArray lfh = archive.read(30);
        if (lfh.size() != 30 || readLE32(lfh.constData()) != 0x04034b50u)
            return fail(tr("Corrupted local file header signature in ZIP archive."));
        const quint16 localNameLen = readLE16(lfh.constData() + 26);
        const quint16 localExtraLen = readLE16(lfh.constData() + 28);
        const quint64 dataOffset = e.localHeaderOffset + 30ULL + localNameLen + localExtraLen;
        if (dataOffset > static_cast<quint64>(plan.archiveSize)
            || e.compressedSize > static_cast<quint64>(plan.archiveSize) - dataOffset) {
            return fail(tr("Corrupted entry data bounds in ZIP archive."));
        }
        if (!archive.seek(static_cast<qint64>(dataOffset)))
            return fail(tr("Could not seek to entry data in ZIP archive."));

        QFile output(outputPath);
        if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return fail(tr("Could not exclusively create extracted file."));

        const auto writeAll = [&](const char* data, const qsizetype len) -> bool {
            qsizetype written = 0;
            while (written < len) {
                const qint64 n = output.write(data + written, len - written);
                if (n <= 0) return false;
                written += n;
            }
            return true;
        };

        quint32 actualCrc = static_cast<quint32>(::crc32(0L, Z_NULL, 0));
        quint64 entryInflated = 0;
        quint64 remainingComp = e.compressedSize;

        if (e.compressionMethod == 0) {
            if (e.compressedSize != e.uncompressedSize)
                return fail(tr("Stored entry size mismatch in ZIP archive."));
            while (remainingComp > 0) {
                if (cancelled(cancel)) return fail(tr("Extraction cancelled."));
                const qint64 toRead = static_cast<qint64>(std::min<quint64>(remainingComp, InBufSize));
                const qint64 got = archive.read(inBuf.data(), toRead);
                if (got <= 0) return fail(tr("Unexpected end of ZIP archive."));
                entryInflated += static_cast<quint64>(got);
                totalInflated += static_cast<quint64>(got);
                if (entryInflated > MaxEntryUncompressedBytes || totalInflated > MaxTotalUncompressedBytes)
                    return fail(tr("Uncompressed data exceeded the safety limit during extraction."));
                actualCrc = static_cast<quint32>(::crc32(actualCrc, reinterpret_cast<const Bytef*>(inBuf.constData()), static_cast<uInt>(got)));
                if (!writeAll(inBuf.constData(), static_cast<qsizetype>(got)))
                    return fail(tr("Could not write extracted file data."));
                remainingComp -= static_cast<quint64>(got);
                if (progress) progress->bytes.fetch_add(got);
            }
        } else if (e.compressionMethod == 8) {
            z_stream zs{};
            if (::inflateInit2(&zs, -MAX_WBITS) != Z_OK)
                return fail(tr("Could not initialize zlib decompressor."));
            const auto cleanup = [&] { ::inflateEnd(&zs); };

            int zRet = Z_OK;
            while (zRet != Z_STREAM_END) {
                if (cancelled(cancel)) {
                    cleanup();
                    return fail(tr("Extraction cancelled."));
                }
                if (zs.avail_in == 0) {
                    if (remainingComp == 0) {
                        cleanup();
                        return fail(tr("Truncated compressed stream in ZIP archive."));
                    }
                    const qint64 toRead = static_cast<qint64>(std::min<quint64>(remainingComp, InBufSize));
                    const qint64 got = archive.read(inBuf.data(), toRead);
                    if (got <= 0) {
                        cleanup();
                        return fail(tr("Unexpected end of ZIP archive."));
                    }
                    remainingComp -= static_cast<quint64>(got);
                    zs.next_in = reinterpret_cast<Bytef*>(inBuf.data());
                    zs.avail_in = static_cast<uInt>(got);
                }

                zs.next_out = reinterpret_cast<Bytef*>(outBuf.data());
                zs.avail_out = static_cast<uInt>(OutBufSize);
                zRet = ::inflate(&zs, Z_NO_FLUSH);
                if (zRet != Z_OK && zRet != Z_STREAM_END) {
                    cleanup();
                    return fail(tr("Compressed data is corrupted (zlib inflate failed)."));
                }

                const uInt produced = static_cast<uInt>(OutBufSize) - zs.avail_out;
                if (produced > 0) {
                    entryInflated += produced;
                    totalInflated += produced;
                    if (entryInflated > e.uncompressedSize
                        || entryInflated > MaxEntryUncompressedBytes
                        || totalInflated > MaxTotalUncompressedBytes) {
                        cleanup();
                        return fail(tr("Actual decompressed size exceeded declared or safety limits (possible zip bomb)."));
                    }
                    if (entryInflated > RatioCheckThreshold
                        && (e.compressedSize == 0 || entryInflated / e.compressedSize > MaxCompressionRatio)) {
                        cleanup();
                        return fail(tr("Suspicious compression ratio detected during extraction (possible zip bomb)."));
                    }
                    actualCrc = static_cast<quint32>(::crc32(actualCrc, reinterpret_cast<const Bytef*>(outBuf.constData()), produced));
                    if (!writeAll(outBuf.constData(), static_cast<qsizetype>(produced))) {
                        cleanup();
                        return fail(tr("Could not write extracted file data."));
                    }
                    if (progress) progress->bytes.fetch_add(produced);
                }
            }
            cleanup();
        } else {
            return fail(tr("Unsupported compression method (%1).").arg(compressionMethodName(e.compressionMethod)));
        }

        if (entryInflated != e.uncompressedSize)
            return fail(tr("Decompressed size mismatch for %1.").arg(validation.paths[i]));
        if (actualCrc != e.crc32)
            return fail(tr("CRC-32 checksum mismatch for %1 (corrupted archive).").arg(validation.paths[i]));
        if (!output.flush())
            return fail(tr("Could not flush extracted file data."));

        ++result.extractedFiles;
        result.writtenBytes += entryInflated;
        if (progress) progress->processed.store(i + 1);
    }

    result.success = true;
    return result;
}

} // namespace mojibake
