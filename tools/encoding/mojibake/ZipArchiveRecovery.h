#pragma once
#include "MojibakeCandidate.h"
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <atomic>
#include <memory>

namespace mojibake {

enum class ZipNameSource {
    Ascii,
    Utf8Flag,
    UnicodeExtraField,
    Detected,
};

enum class ZipEntryIssue {
    None,
    Symlink,
    Encrypted,
    UnsupportedMethod,
};

struct ZipNameCandidate {
    QString name;
    Encoding encoding = Encoding::Utf8;
    double score = 0.0;
    bool siblingBoosted = false;
};

struct ZipEntry {
    QByteArray rawPath;
    QByteArray rawSegment;
    QString selectedName;
    int parent = -1;
    bool directory = false;
    bool syntheticDirectory = false;
    ZipNameSource nameSource = ZipNameSource::Detected;
    ZipEntryIssue issue = ZipEntryIssue::None;
    quint16 compressionMethod = 0;
    quint16 generalFlags = 0;
    quint32 crc32 = 0;
    quint64 compressedSize = 0;
    quint64 uncompressedSize = 0;
    quint64 localHeaderOffset = 0;
    QList<ZipNameCandidate> candidates;
    int selectedCandidate = -1;
    bool unsafeRawPath = false;
    QString rawError;

    const ZipNameCandidate* currentCandidate() const {
        return selectedCandidate >= 0 && selectedCandidate < candidates.size()
            ? &candidates[selectedCandidate]
            : nullptr;
    }
};

struct ZipPlan {
    QString archivePath;
    QString error;
    QByteArray archiveHash;
    qint64 archiveSize = 0;
    quint64 totalCompressedBytes = 0;
    quint64 totalUncompressedBytes = 0;
    QList<ZipEntry> entries;
    bool cancelled = false;
};

struct ZipValidation {
    QStringList paths;
    QStringList errors;
    int symlinkCount = 0;
    int issueCount = 0;
    bool valid() const;
};

struct ZipExtractResult {
    bool success = false;
    bool cancelled = false;
    bool outputCreated = false;
    QString destination;
    QString error;
    int extractedFiles = 0;
    int createdDirectories = 0;
    int skippedSymlinks = 0;
    quint64 writtenBytes = 0;
};

struct ZipProgress {
    std::atomic_int processed{0};
    std::atomic_int total{0};
    std::atomic<qint64> bytes{0};
};

using ZipProgressPtr = std::shared_ptr<ZipProgress>;

class ZipArchiveRecovery {
public:
    static constexpr int MaxEntries = 5000;
    static constexpr int MaxDepth = 32;
    static constexpr qint64 MaxArchiveBytes = 512LL * 1024 * 1024;
    static constexpr quint64 MaxTotalUncompressedBytes = 512ULL * 1024 * 1024;
    static constexpr quint64 MaxEntryUncompressedBytes = 256ULL * 1024 * 1024;
    static constexpr quint64 MaxCompressionRatio = 100;
    static constexpr quint64 RatioCheckThreshold = 1024ULL * 1024;

    static ZipPlan scan(const QString& archivePath, const Cancellation& cancel = {}, const ZipProgressPtr& progress = {});
    static ZipValidation validate(const ZipPlan& plan);
    static ZipExtractResult extract(const ZipPlan& plan, const QString& destination,
                                    const Cancellation& cancel = {}, const ZipProgressPtr& progress = {});
    static QString compressionMethodName(quint16 method);
    static void applyRecommendedAll(ZipPlan& plan);
    static int applyEncodingToDirectory(ZipPlan& plan, int parentIndex, Encoding encoding);
};

} // namespace mojibake
