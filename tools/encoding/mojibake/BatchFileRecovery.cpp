#include "BatchFileRecovery.h"
#include "FilenameRecovery.h"
#include "util/CoreUtils.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <algorithm>
namespace mojibake {
namespace {
QString tr(const char* text) { return QCoreApplication::translate("mojibake::BatchFileRecovery", text); }
bool cancelled(const Cancellation& token) { return token && token->load(); }
bool link(const QFileInfo& info) { return info.isSymLink() || info.isJunction(); }
bool containsPath(const QString& parent, const QString& child) {
    const auto a = QDir::cleanPath(parent), b = QDir::cleanPath(child);
    return a.compare(b, Qt::CaseInsensitive) == 0 || b.startsWith(a.endsWith('/') ? a : a + '/', Qt::CaseInsensitive);
}
bool matchesExtension(const QString& fileName, const QStringList& extensions) {
    if (extensions.isEmpty()) return true;
    const int dot = fileName.lastIndexOf('.');
    if (dot <= 0 || dot + 1 >= fileName.size()) return false;
    return extensions.contains(fileName.mid(dot + 1).toLower());
}
bool samePath(const QList<Transformation>& a, const QList<Transformation>& b) {
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); ++i) {
        if (a[i].encodeAs != b[i].encodeAs || a[i].decodeAs != b[i].decodeAs ||
            a[i].segmented != b[i].segmented || a[i].partial != b[i].partial ||
            a[i].lossy != b[i].lossy || a[i].escape != b[i].escape)
            return false;
    }
    return true;
}
struct ScannedNode {
    QString relativePath;
    int parent = -1;
    bool directory = false;
    qint64 size = 0;
    QByteArray hash;
};
struct TreeSnapshot {
    QString root, error;
    QList<ScannedNode> nodes;
    qint64 totalBytes = 0;
    bool cancelled = false;
};
TreeSnapshot scanSnapshot(const QString& root, const Cancellation& cancel, const BatchProgressPtr& progress) {
    TreeSnapshot snap;
    const QFileInfo rootInfo(root);
    if (link(rootInfo) || !rootInfo.isDir()) {
        snap.error = tr("Choose a regular directory, not a link or junction.");
        return snap;
    }
    snap.root = rootInfo.canonicalFilePath();
    if (snap.root.isEmpty()) {
        snap.error = tr("The source directory is not accessible.");
        return snap;
    }
    struct Pending { QString path; int parent, depth; };
    QList<Pending> pending{{.path = snap.root, .parent = -1, .depth = 0}};
    while (!pending.isEmpty()) {
        const auto current = pending.takeLast();
        if (const QFileInfo directory(current.path); link(directory) || !directory.isDir() || !directory.isReadable()) {
            snap.error = tr("A source directory changed or cannot be read.");
            break;
        }
        QDirIterator iterator(current.path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        QList<QFileInfo> children;
        while (iterator.hasNext()) {
            if (cancelled(cancel)) { snap.cancelled = true; return snap; }
            iterator.next();
            children.append(iterator.fileInfo());
        }
        std::ranges::sort(children, [](const QFileInfo& a, const QFileInfo& b) {
            if (a.isDir() != b.isDir()) return a.isDir() > b.isDir();
            return a.fileName().compare(b.fileName(), Qt::CaseInsensitive) < 0;
        });
        for (const auto& info : children) {
            if (cancelled(cancel)) { snap.cancelled = true; return snap; }
            if (snap.nodes.size() >= BatchFileRecovery::MaxEntries || current.depth >= BatchFileRecovery::MaxDepth) {
                snap.error = tr("Scan limit reached: 1,000 entries, 32 levels or 256 MiB. Choose a smaller directory.");
                return snap;
            }
            if (link(info) || (!info.isDir() && !info.isFile())) {
                snap.error = tr("Links, junctions and special files are not supported. Choose a directory without them.");
                return snap;
            }
            ScannedNode node;
            node.parent = current.parent;
            node.directory = info.isDir();
            node.relativePath = QDir(snap.root).relativeFilePath(info.absoluteFilePath());
            if (!node.directory) {
                QFile file(info.absoluteFilePath());
                if (!file.open(QIODevice::ReadOnly)) {
                    snap.error = tr("A source file cannot be read.");
                    return snap;
                }
                if (file.size() > BatchFileRecovery::MaxTotalBytes - snap.totalBytes) {
                    snap.error = tr("Scan limit reached: 1,000 entries, 32 levels or 256 MiB. Choose a smaller directory.");
                    return snap;
                }
                QCryptographicHash hash(QCryptographicHash::Sha256);
                while (!file.atEnd()) {
                    if (cancelled(cancel)) { snap.cancelled = true; return snap; }
                    const auto chunk = file.read(1024 * 1024);
                    if (file.error() != QFileDevice::NoError) {
                        snap.error = tr("A source file cannot be read.");
                        return snap;
                    }
                    node.size += chunk.size();
                    if (node.size > BatchFileRecovery::MaxTotalBytes - snap.totalBytes) {
                        snap.error = tr("Scan limit reached: 1,000 entries, 32 levels or 256 MiB. Choose a smaller directory.");
                        return snap;
                    }
                    hash.addData(chunk);
                }
                node.hash = hash.result();
                snap.totalBytes += node.size;
            }
            const int index = snap.nodes.size();
            snap.nodes.append(std::move(node));
            if (info.isDir()) pending.append({.path = info.absoluteFilePath(), .parent = index, .depth = current.depth + 1});
            if (progress) {
                progress->total.store(snap.nodes.size());
                progress->bytes.store(snap.totalBytes);
            }
        }
    }
    if (cancelled(cancel)) snap.cancelled = true;
    return snap;
}
bool sameSource(const BatchPlan& plan, const TreeSnapshot& snap) {
    if (!snap.error.isEmpty() || snap.cancelled || plan.root != snap.root || plan.entries.size() != snap.nodes.size()) return false;
    QHash<QString, const BatchEntry*> byPath;
    byPath.reserve(plan.entries.size());
    for (const auto& entry : plan.entries) byPath.insert(entry.relativePath, &entry);
    for (const auto& node : snap.nodes) {
        const auto it = byPath.constFind(node.relativePath);
        if (it == byPath.cend() || (*it)->directory != node.directory || (*it)->size != node.size || (*it)->hash != node.hash)
            return false;
    }
    return true;
}
bool resolveWriteBom(const BatchEntry& entry, const BatchExportOptions& options) {
    const bool supported = !ByteEncodingAnalyzer::bom(options.outputEncoding).isEmpty();
    if (!supported) return false;
    switch (options.bomPolicy) {
    case BomPolicy::PreserveSource: return entry.bomEncoding.has_value();
    case BomPolicy::Strip: return false;
    case BomPolicy::Write: return true;
    }
    return false;
}
}

bool BatchEntry::hasRepair() const {
    const auto* c = currentCandidate();
    return c != nullptr && (!c->repairPath.isEmpty() || c->mixedEncodings);
}
const BatchCandidateSummary* BatchEntry::currentCandidate() const {
    return selectedCandidate >= 0 && selectedCandidate < candidates.size() ? &candidates[selectedCandidate] : nullptr;
}

QStringList BatchFileRecovery::parseExtensions(const QString& raw) {
    QStringList result;
    const auto parts = raw.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    for (auto part : parts) {
        part = part.trimmed().toLower();
        while (part.startsWith('*') || part.startsWith('.')) part.remove(0, 1);
        if (!part.isEmpty() && !result.contains(part)) result.append(part);
    }
    return result;
}

BatchPlan BatchFileRecovery::scan(const QString& root, const std::optional<Encoding> forcedEncoding,
                                  const QStringList& extensions, const Cancellation& cancel,
                                  const BatchProgressPtr& progress) {
    BatchPlan plan;
    plan.forcedEncoding = forcedEncoding;
    plan.extensions = extensions;
    const auto snap = scanSnapshot(root, cancel, progress);
    plan.root = snap.root;
    plan.totalBytes = snap.totalBytes;
    plan.cancelled = snap.cancelled;
    plan.error = snap.error;
    if (!plan.error.isEmpty() || plan.cancelled) return plan;

    if (progress) {
        progress->total.store(snap.nodes.size());
        progress->processed.store(0);
    }
    plan.entries.reserve(snap.nodes.size());
    for (int i = 0; i < snap.nodes.size(); ++i) {
        if (cancelled(cancel)) { plan.cancelled = true; return plan; }
        const auto& node = snap.nodes[i];
        BatchEntry entry;
        entry.relativePath = node.relativePath;
        entry.parent = node.parent;
        entry.directory = node.directory;
        entry.size = node.size;
        entry.hash = node.hash;
        if (node.directory) {
            entry.state = BatchFileState::Directory;
        } else if (!matchesExtension(QFileInfo(node.relativePath).fileName(), extensions)) {
            entry.state = BatchFileState::FilteredOut;
        } else if (node.size > ByteEncodingAnalyzer::MaxFileBytes) {
            entry.state = BatchFileState::TooLarge;
        } else {
            const auto sourcePath = QDir(plan.root).filePath(node.relativePath);
            QFile file(sourcePath);
            if (!file.open(QIODevice::ReadOnly)) {
                plan.error = tr("A source file cannot be read.");
                return plan;
            }
            const auto bytes = file.read(ByteEncodingAnalyzer::MaxFileBytes + 1);
            if (file.error() != QFileDevice::NoError || bytes.size() != node.size ||
                QCryptographicHash::hash(bytes, QCryptographicHash::Sha256) != node.hash) {
                plan.error = tr("The source tree changed during scanning. Scan again.");
                return plan;
            }
            const auto analyzed = ByteEncodingAnalyzer::analyze(bytes, forcedEncoding, cancel);
            if (analyzed.cancelled || cancelled(cancel)) { plan.cancelled = true; return plan; }
            entry.bomEncoding = analyzed.bomEncoding;
            entry.preferredEncoding = analyzed.preferredEncoding;
            entry.inverseRepairSkipped = analyzed.inverseRepairSkipped;
            if (analyzed.probablyBinary) {
                entry.state = BatchFileState::Binary;
            } else if (analyzed.invalidBom) {
                entry.state = BatchFileState::InvalidBom;
            } else if (analyzed.candidates.isEmpty()) {
                entry.state = BatchFileState::NoCandidates;
            } else {
                entry.state = BatchFileState::Ready;
                entry.selectedCandidate = 0;
                entry.convert = true;
                entry.candidates.reserve(analyzed.candidates.size());
                for (const auto& c : analyzed.candidates) {
                    BatchCandidateSummary summary;
                    summary.encoding = c.encoding;
                    summary.aliases = c.aliases;
                    summary.repairPath = c.repairPath;
                    summary.score = c.score;
                    summary.reversible = c.reversible;
                    summary.anomalies = c.anomalies;
                    summary.lossy = !c.repairPath.isEmpty() && c.repairPath.last().lossy;
                    summary.mixedEncodings = c.mixedEncodings;
                    summary.mixedEncodingList = c.mixedEncodingList;
                    summary.characterCount = c.text.size();
                    summary.preview = c.text.left(PreviewCharacters);
                    entry.candidates.append(std::move(summary));
                }
            }
        }
        plan.entries.append(std::move(entry));
        if (progress) progress->processed.store(i + 1);
    }
    if (cancelled(cancel)) plan.cancelled = true;
    return plan;
}

QString BatchFileRecovery::validateExport(const BatchPlan& plan, const BatchExportOptions& options) {
    if (!plan.error.isEmpty() || plan.cancelled || plan.root.isEmpty())
        return tr("Scan a valid source directory before exporting.");
    if (options.bomPolicy == BomPolicy::Write && ByteEncodingAnalyzer::bom(options.outputEncoding).isEmpty())
        return tr("The selected output encoding does not support a BOM. Choose Preserve source BOM or No BOM.");
    int converted = 0, copyable = 0;
    for (int i = 0; i < plan.entries.size(); ++i) {
        const auto& e = plan.entries[i];
        if (e.parent < -1 || e.parent >= i || (e.parent >= 0 && !plan.entries[e.parent].directory))
            return tr("Invalid directory hierarchy.");
        if (e.directory) continue;
        if (e.convert) {
            if (e.state != BatchFileState::Ready || e.selectedCandidate < 0 || e.selectedCandidate >= e.candidates.size())
                return tr("A selected file has no valid candidate to convert.");
            ++converted;
        } else if (options.copyNonConverted) {
            ++copyable;
        }
    }
    if (converted == 0 && copyable == 0)
        return tr("Select at least one file to convert or enable copying non-converted files.");
    return {};
}

BatchExportResult BatchFileRecovery::exportCopy(const BatchPlan& plan, const QString& destination,
                                                const BatchExportOptions& options,
                                                const Cancellation& cancel,
                                                const BatchProgressPtr& progress) {
    BatchExportResult result;
    auto fail = [&](const QString& error) {
        result.error = error;
        result.cancelled = cancelled(cancel);
        return result;
    };
    if (const auto err = validateExport(plan, options); !err.isEmpty()) return fail(err);

    const QFileInfo target(QDir::cleanPath(QFileInfo(destination).absoluteFilePath()));
    const auto parent = QFileInfo(target.absolutePath()).canonicalFilePath();
    if (parent.isEmpty() || !FilenameRecovery::invalidName(target.fileName()).isEmpty())
        return fail(tr("Choose a new output directory inside an existing parent directory."));
    result.destination = QDir(parent).filePath(target.fileName());
    if (containsPath(plan.root, result.destination) || containsPath(result.destination, plan.root))
        return fail(tr("The output must be outside the source directory and cannot contain it."));
    if (target.exists() || link(target))
        return fail(tr("The output already exists. Choose a new directory; nothing is overwritten."));

    const auto before = scanSnapshot(plan.root, cancel, {});
    if (cancelled(cancel)) return fail(tr("Export cancelled."));
    if (!sameSource(plan, before))
        return fail(tr("The source tree changed or is unreadable. Scan again before exporting."));

    // Determine which directories are needed when skipping non-converted files.
    QList<bool> includeEntry(plan.entries.size(), false);
    for (int i = 0; i < plan.entries.size(); ++i) {
        const auto& e = plan.entries[i];
        if (e.directory) {
            if (options.copyNonConverted) includeEntry[i] = true;
        } else if (e.convert || options.copyNonConverted) {
            includeEntry[i] = true;
            for (int p = e.parent; p >= 0 && !includeEntry[p]; p = plan.entries[p].parent)
                includeEntry[p] = true;
        }
    }
    for (int i = 0; i < plan.entries.size(); ++i) {
        if (!includeEntry[i]) continue;
        if (result.destination.size() + plan.entries[i].relativePath.size() + 1 >= 32760)
            return fail(tr("An output path is too long. Choose a shorter destination."));
    }

    if (!QDir(parent).mkdir(target.fileName()))
        return fail(tr("Cannot create the output directory. Nothing is overwritten."));
    result.outputCreated = true;

    if (progress) {
        progress->total.store(plan.entries.size());
        progress->processed.store(0);
        progress->bytes.store(0);
    }

    for (int i = 0; i < plan.entries.size(); ++i) {
        if (cancelled(cancel)) return fail(tr("Export cancelled."));
        const auto& e = plan.entries[i];
        if (!includeEntry[i]) {
            if (!e.directory) ++result.skippedFiles;
            if (progress) progress->processed.store(i + 1);
            continue;
        }

        const auto sourcePath = QDir(plan.root).filePath(e.relativePath);
        const QFileInfo source(sourcePath);
        const auto outputPath = QDir(result.destination).filePath(e.relativePath);
        if (link(QFileInfo(result.destination)) || !QFileInfo(result.destination).isDir())
            return fail(tr("The output directory changed during export. Stop and choose a new destination."));
        for (int idx = e.parent; idx >= 0; idx = plan.entries[idx].parent) {
            if (const QFileInfo ancestor(QDir(result.destination).filePath(plan.entries[idx].relativePath)); link(ancestor) || !ancestor.isDir())
                return fail(tr("The output directory changed during export. Stop and choose a new destination."));
            if (const QFileInfo srcAncestor(QDir(plan.root).filePath(plan.entries[idx].relativePath)); link(srcAncestor) || !srcAncestor.isDir())
                return fail(tr("The source tree changed or is unreadable. Scan again before exporting."));
        }
        if (link(QFileInfo(plan.root)) || link(source) || e.directory != source.isDir())
            return fail(tr("The source tree changed or is unreadable. Scan again before exporting."));

        if (e.directory) {
            const QFileInfo out(outputPath);
            if (!QDir(out.absolutePath()).mkdir(out.fileName()))
                return fail(tr("Could not create an output subdirectory."));
            ++result.directoriesCreated;
        } else if (e.convert) {
            QFile input(sourcePath);
            if (!input.open(QIODevice::ReadOnly))
                return fail(tr("Could not read source file: %1").arg(e.relativePath));
            const auto raw = input.read(ByteEncodingAnalyzer::MaxFileBytes + 1);
            if (input.error() != QFileDevice::NoError || raw.size() != e.size ||
                QCryptographicHash::hash(raw, QCryptographicHash::Sha256) != e.hash)
                return fail(tr("The source tree changed or is unreadable. Scan again before exporting."));
            input.close();

            const auto analyzed = ByteEncodingAnalyzer::analyze(raw, plan.forcedEncoding, cancel);
            if (analyzed.cancelled || cancelled(cancel)) return fail(tr("Export cancelled."));
            if (e.selectedCandidate < 0 || e.selectedCandidate >= analyzed.candidates.size())
                return fail(tr("Analysis changed unexpectedly for %1. Scan again.").arg(e.relativePath));
            const auto& cand = analyzed.candidates[e.selectedCandidate];
            const auto& planned = e.candidates[e.selectedCandidate];
            if (cand.encoding != planned.encoding || cand.mixedEncodings != planned.mixedEncodings || !samePath(cand.repairPath, planned.repairPath))
                return fail(tr("Analysis changed unexpectedly for %1. Scan again.").arg(e.relativePath));

            const bool writeBom = resolveWriteBom(e, options);
            const auto encoded = RecoveryOperation::output(cand.text, options.outputEncoding, writeBom, options.newlines);
            if (!encoded)
                return fail(tr("Could not encode %1 as %2 without loss.")
                                .arg(e.relativePath, EncodingConverter::name(options.outputEncoding)));

            const auto saved = toolbox::saveBytesNewOnly(outputPath, *encoded);
            if (saved == toolbox::SaveBytesStatus::OpenFailed)
                return fail(tr("Cannot create output file %1. Existing files are never overwritten.").arg(e.relativePath));
            if (saved == toolbox::SaveBytesStatus::WriteFailed)
                return fail(tr("Could not write the complete converted file: %1").arg(e.relativePath));

            ++result.convertedFiles;
            if (progress) progress->bytes.fetch_add(encoded->size());
        } else {
            QFile input(sourcePath), output(outputPath);
            if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
                return fail(tr("Could not read a source file or exclusively create its copy: %1").arg(e.relativePath));
            QCryptographicHash hash(QCryptographicHash::Sha256);
            qint64 bytes = 0;
            while (!input.atEnd()) {
                if (cancelled(cancel)) return fail(tr("Export cancelled."));
                const auto chunk = input.read(1024 * 1024);
                if (input.error() != QFileDevice::NoError || bytes + chunk.size() > e.size)
                    return fail(tr("The source tree changed or is unreadable. Scan again before exporting."));
                qsizetype written = 0;
                while (written < chunk.size()) {
                    const auto n = output.write(chunk.constData() + written, chunk.size() - written);
                    if (n <= 0) return fail(tr("Could not write the complete copied file: %1").arg(e.relativePath));
                    written += n;
                }
                hash.addData(chunk);
                bytes += chunk.size();
                if (progress) progress->bytes.fetch_add(chunk.size());
            }
            if (bytes != e.size || hash.result() != e.hash)
                return fail(tr("The source tree changed or is unreadable. Scan again before exporting."));
            if (!output.flush())
                return fail(tr("Could not write the complete copied file: %1").arg(e.relativePath));
            ++result.copiedFiles;
        }
        if (progress) progress->processed.store(i + 1);
    }

    const auto after = scanSnapshot(plan.root, cancel, {});
    if (cancelled(cancel)) return fail(tr("Export cancelled."));
    if (!sameSource(plan, after))
        return fail(tr("The source tree changed during export. The output may be incomplete; scan again."));

    result.success = true;
    return result;
}
}
