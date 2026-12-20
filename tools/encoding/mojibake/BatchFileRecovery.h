#pragma once
#include "ByteEncodingAnalyzer.h"
#include "RecoveryOperation.h"
#include <QStringList>
#include <atomic>
#include <memory>
#include <optional>
namespace mojibake {
enum class BatchFileState {
    Directory,
    Ready,
    Binary,
    TooLarge,
    InvalidBom,
    NoCandidates,
    FilteredOut
};
enum class BomPolicy {
    PreserveSource,
    Strip,
    Write
};
struct BatchCandidateSummary {
    Encoding encoding = Encoding::Utf8;
    QList<Encoding> aliases;
    QList<Transformation> repairPath;
    double score = 0;
    bool reversible = true;
    int anomalies = 0;
    bool lossy = false;
    bool mixedEncodings = false;
    QList<Encoding> mixedEncodingList;
    qsizetype characterCount = 0;
    QString preview;
};
struct BatchEntry {
    QString relativePath;
    int parent = -1;
    bool directory = false;
    qint64 size = 0;
    QByteArray hash;
    BatchFileState state = BatchFileState::Directory;
    std::optional<Encoding> bomEncoding;
    std::optional<Encoding> preferredEncoding;
    bool inverseRepairSkipped = false;
    QList<BatchCandidateSummary> candidates;
    int selectedCandidate = -1;
    bool convert = false;
    bool hasRepair() const;
    const BatchCandidateSummary* currentCandidate() const;
};
struct BatchPlan {
    QString root, error;
    std::optional<Encoding> forcedEncoding;
    QStringList extensions;
    QList<BatchEntry> entries;
    qint64 totalBytes = 0;
    bool cancelled = false;
};
struct BatchExportOptions {
    Encoding outputEncoding = Encoding::Utf8;
    BomPolicy bomPolicy = BomPolicy::PreserveSource;
    Newlines newlines = Newlines::Preserve;
    bool copyNonConverted = true;
};
struct BatchExportResult {
    bool success = false, cancelled = false, outputCreated = false;
    QString destination, error;
    int convertedFiles = 0;
    int copiedFiles = 0;
    int skippedFiles = 0;
    int directoriesCreated = 0;
};
struct BatchProgress {
    std::atomic_int processed{0};
    std::atomic_int total{0};
    std::atomic<qint64> bytes{0};
};
using BatchProgressPtr = std::shared_ptr<BatchProgress>;

class BatchFileRecovery {
public:
    static constexpr int MaxEntries = 1000, MaxDepth = 32;
    static constexpr qint64 MaxTotalBytes = 256 * 1024 * 1024;
    static constexpr qsizetype PreviewCharacters = 4096;

    static QStringList parseExtensions(const QString& raw);
    static BatchPlan scan(const QString& root, std::optional<Encoding> forcedEncoding = {},
                          const QStringList& extensions = {}, const Cancellation& cancel = {},
                          const BatchProgressPtr& progress = {});
    static QString validateExport(const BatchPlan& plan, const BatchExportOptions& options);
    static BatchExportResult exportCopy(const BatchPlan& plan, const QString& destination,
                                        const BatchExportOptions& options,
                                        const Cancellation& cancel = {},
                                        const BatchProgressPtr& progress = {});
};
}
