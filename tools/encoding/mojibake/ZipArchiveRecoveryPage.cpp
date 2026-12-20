#include "ZipArchiveRecoveryPage.h"
#include "UiTheme.h"
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaProgressBar.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>
#include <ElaTreeView.h>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMimeData>
#include <QPointer>
#include <QStandardItemModel>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>
#include <array>

using namespace mojibake;

namespace {

QString singleZipFile(const QMimeData* mime) {
    if (!mime || !mime->hasUrls() || mime->urls().size() != 1 || !mime->urls().first().isLocalFile()) return {};
    const QString path = mime->urls().first().toLocalFile();
    const QFileInfo info(path);
    return info.isFile() && !info.isSymLink() && !info.isJunction()
        && info.suffix().compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0
        ? path
        : QString();
}

QString formatSize(const quint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024ULL * 1024) return QStringLiteral("%1 KiB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2);
}

QString formatHex(const QByteArray& bytes) {
    QStringList parts;
    const qsizetype limit = std::min<qsizetype>(bytes.size(), 64);
    for (qsizetype i = 0; i < limit; ++i)
        parts << QStringLiteral("%1").arg(static_cast<unsigned char>(bytes[i]), 2, 16, QChar('0')).toUpper();
    if (bytes.size() > limit) parts << QStringLiteral("…");
    return parts.join(' ');
}

} // namespace

ZipArchiveRecoveryPage::ZipArchiveRecoveryPage(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {32, 12, 32, 28}, 14);
    Q_UNUSED(scroll);
    const auto button = [content](const char* name) {
        auto* b = new ElaPushButton(content);
        b->setObjectName(name);
        return b;
    };

    // Step 1: source ZIP archive.
    auto* sourceCard = ui::makeCard(content);
    auto* sourceLayout = new QVBoxLayout(sourceCard);
    sourceLayout->setContentsMargins(18, 14, 18, 16);
    sourceLayout->setSpacing(8);
    m_title = ui::label({}, 12, ui::Tone::Primary, sourceCard);
    m_description = ui::label({}, 9, ui::Tone::Secondary, sourceCard);
    m_open = button("zipOpen");
    ui::primaryButton(m_open);
    m_open->setMinimumWidth(120);
    m_rescan = button("zipRescan");
    m_cancel = button("zipCancel");
    m_cancel->hide();
    m_path = ui::label({}, 10, ui::Tone::Secondary, sourceCard);
    m_path->setObjectName("zipPath");
    m_path->setTextFormat(Qt::PlainText);
    m_path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* actions = new QHBoxLayout;
    actions->setSpacing(8);
    actions->addWidget(m_open);
    actions->addWidget(m_rescan);
    actions->addWidget(m_cancel);
    actions->addSpacing(8);
    actions->addWidget(m_path, 1);

    m_status = ui::label({}, 10, ui::Tone::Secondary, sourceCard);
    m_status->setObjectName("zipStatus");
    m_status->setTextFormat(Qt::PlainText);
    m_progress = new ElaProgressBar(sourceCard);
    m_progress->setObjectName("zipProgress");
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(6);
    m_progress->hide();

    sourceLayout->addWidget(m_title);
    sourceLayout->addWidget(m_description);
    sourceLayout->addLayout(actions);
    sourceLayout->addWidget(m_status);
    sourceLayout->addWidget(m_progress);
    layout->addWidget(sourceCard);

    // Step 2: review decoded paths and extract safely.
    auto* planCard = ui::makeCard(content);
    auto* planLayout = new QVBoxLayout(planCard);
    planLayout->setContentsMargins(18, 14, 18, 16);
    planLayout->setSpacing(10);
    m_planLabel = ui::label({}, 12, ui::Tone::Primary, planCard);

    m_applyRecommended = button("zipApplyRecommended");
    m_folderEncLabel = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_folderEncoding = new ElaComboBox(planCard);
    m_folderEncoding->setObjectName("zipFolderEncoding");
    const std::array<Encoding, 7> encChoices{
        Encoding::Utf8, Encoding::Gbk, Encoding::ShiftJis, Encoding::Big5,
        Encoding::EucKr, Encoding::Windows1252, Encoding::Latin1
    };
    const auto supported = EncodingConverter::supported(false);
    for (const Encoding e : encChoices) {
        if (supported.contains(e)) m_folderEncoding->addItem(EncodingConverter::name(e), static_cast<int>(e));
    }
    m_applyFolderEncoding = button("zipApplyFolderEncoding");
    m_summary = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_summary->setObjectName("zipSummary");

    auto* bulkRow = new QHBoxLayout;
    bulkRow->setSpacing(8);
    bulkRow->addWidget(m_applyRecommended);
    bulkRow->addSpacing(8);
    bulkRow->addWidget(m_folderEncLabel);
    bulkRow->addWidget(m_folderEncoding);
    bulkRow->addWidget(m_applyFolderEncoding);
    bulkRow->addStretch();
    bulkRow->addWidget(m_summary);

    m_tree = new ElaTreeView(planCard);
    m_tree->setObjectName("zipTree");
    m_tree->setMinimumHeight(250);
    m_tree->setAnimated(false);
    m_tree->setIndentation(24);
    m_tree->setUniformRowHeights(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setExpandsOnDoubleClick(true);
    m_model = new QStandardItemModel(this);
    m_tree->setModel(m_model);
    m_tree->header()->setSectionResizeMode(QHeaderView::Interactive);
    m_tree->header()->setStretchLastSection(true);

    auto* candidatesRow = new QHBoxLayout;
    candidatesRow->setSpacing(8);
    for (int i = 0; i < 5; ++i) {
        auto* b = button(qPrintable(QStringLiteral("zipCandidate%1").arg(i + 1)));
        b->setCheckable(true);
        b->setFixedHeight(60);
        b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        auto font = b->font();
        font.setPixelSize(12);
        b->setFont(font);
        m_candidates[i] = b;
        candidatesRow->addWidget(b, 1);
        connect(b, &ElaPushButton::clicked, this, [this, i] {
            if (m_selected >= 0 && m_selected < m_plan.entries.size()
                && i < m_plan.entries[m_selected].candidates.size()) {
                setName(m_plan.entries[m_selected].candidates[i].name, i);
            }
        });
    }

    m_nameLabel = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_name = new ElaLineEdit(planCard);
    m_name->setObjectName("zipProposedName");
    m_applyName = button("zipApplyName");
    m_resetName = button("zipResetName");
    auto* nameRow = new QHBoxLayout;
    nameRow->setSpacing(8);
    nameRow->addWidget(m_nameLabel);
    nameRow->addWidget(m_name, 1);
    nameRow->addWidget(m_applyName);
    nameRow->addWidget(m_resetName);

    m_details = new ElaPlainTextEdit(planCard);
    m_details->setObjectName("zipDetails");
    m_details->setReadOnly(true);
    m_details->setMinimumHeight(130);

    m_export = button("zipExport");
    ui::primaryButton(m_export);

    planLayout->addWidget(m_planLabel);
    planLayout->addLayout(bulkRow);
    planLayout->addWidget(m_tree);
    planLayout->addLayout(candidatesRow);
    planLayout->addLayout(nameRow);
    planLayout->addWidget(m_details);
    planLayout->addWidget(m_export, 0, Qt::AlignLeft);
    layout->addWidget(planCard, 1);

    connect(m_open, &ElaPushButton::clicked, this, [this] {
        QPointer<ZipArchiveRecoveryPage> safeThis(this);
        const QString path = QFileDialog::getOpenFileName(this, tr("Choose a ZIP archive"), {}, tr("ZIP archives (*.zip);;All files (*)"));
        if (safeThis && !path.isEmpty()) safeThis->openArchive(path);
    });
    connect(m_rescan, &ElaPushButton::clicked, this, [this] { openArchive(m_archivePath); });
    connect(m_cancel, &ElaPushButton::clicked, this, [this] { if (m_cancelToken) m_cancelToken->store(true); });
    connect(m_applyRecommended, &ElaPushButton::clicked, this, [this] {
        if (busy() || m_plan.entries.isEmpty()) return;
        ZipArchiveRecovery::applyRecommendedAll(m_plan);
        m_extractResult = {};
        refreshPlan();
        refresh();
    });
    connect(m_applyFolderEncoding, &ElaPushButton::clicked, this, [this] {
        if (busy() || m_plan.entries.isEmpty() || m_folderEncoding->count() == 0) return;
        int targetParent = -1;
        if (m_selected >= 0 && m_selected < m_plan.entries.size()) {
            targetParent = m_plan.entries[m_selected].directory ? m_selected : m_plan.entries[m_selected].parent;
        }
        const auto enc = static_cast<Encoding>(m_folderEncoding->currentData().toInt());
        if (ZipArchiveRecovery::applyEncodingToDirectory(m_plan, targetParent, enc) > 0) {
            m_extractResult = {};
            refreshPlan();
            refresh();
        }
    });
    connect(m_applyName, &ElaPushButton::clicked, this, [this] { setName(m_name->text(), -1); });
    connect(m_name, &QLineEdit::returnPressed, this, [this] { setName(m_name->text(), -1); });
    connect(m_resetName, &ElaPushButton::clicked, this, [this] {
        if (busy() || m_selected < 0 || m_selected >= m_plan.entries.size()) return;
        const auto& e = m_plan.entries[m_selected];
        if (!e.candidates.isEmpty()) setName(e.candidates[0].name, 0);
        else if (e.nameSource == ZipNameSource::Ascii) setName(QString::fromLatin1(e.rawSegment), -1);
        else setName(QString::fromUtf8(e.rawSegment), -1);
    });
    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& index) {
        selectEntry(index.isValid() ? index.siblingAtColumn(0).data(Qt::UserRole).toInt() : -1);
    });
    connect(m_export, &ElaPushButton::clicked, this, [this] {
        QPointer<ZipArchiveRecoveryPage> safeThis(this);
        const QFileInfo source(m_plan.archivePath);
        QFileDialog dialog(nullptr, tr("Extract to a new directory"), source.dir().filePath(source.completeBaseName() + QStringLiteral(".extracted")));
        if (testAttribute(Qt::WA_DontShowOnScreen)) dialog.setAttribute(Qt::WA_DontShowOnScreen);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setFileMode(QFileDialog::AnyFile);
        dialog.setOption(QFileDialog::DontConfirmOverwrite);
        if (dialog.exec() == QDialog::Accepted && safeThis && !dialog.selectedFiles().isEmpty())
            safeThis->extractTo(dialog.selectedFiles().first());
    });
    connect(&m_scan, &QFutureWatcher<ZipPlan>::finished, this, [this] {
        m_scanning = false;
        m_plan = m_scan.result();
        m_timer.stop();
        rebuildTree();
        refresh();
    });
    connect(&m_extract, &QFutureWatcher<ZipExtractResult>::finished, this, [this] {
        m_extracting = false;
        m_extractResult = m_extract.result();
        m_timer.stop();
        refresh();
    });
    m_timer.setInterval(200);
    connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this] { refresh(); });
    retranslate();
}

ZipArchiveRecoveryPage::~ZipArchiveRecoveryPage() {
    m_timer.stop();
    if (m_cancelToken) m_cancelToken->store(true);
    static_cast<void>(m_scan.disconnect(this));
    static_cast<void>(m_extract.disconnect(this));
    if (m_scan.isRunning()) { m_scan.cancel(); m_scan.waitForFinished(); }
    if (m_extract.isRunning()) { m_extract.cancel(); m_extract.waitForFinished(); }
}

bool ZipArchiveRecoveryPage::busy() const { return m_scanning || m_extracting; }

void ZipArchiveRecoveryPage::openArchive(const QString& path) {
    if (path.isEmpty() || busy()) return;
    m_archivePath = path;
    m_plan = {};
    m_extractResult = {};
    m_selected = -1;
    m_model->removeRows(0, m_model->rowCount());
    m_rows.clear();
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_scanProgress = std::make_shared<ZipProgress>();
    const auto cancel = m_cancelToken;
    const auto progress = m_scanProgress;
    m_scanning = true;
    m_scan.setFuture(QtConcurrent::run([path, cancel, progress] {
        return ZipArchiveRecovery::scan(path, cancel, progress);
    }));
    m_timer.start();
    refresh();
}

void ZipArchiveRecoveryPage::extractTo(const QString& destination) {
    if (destination.isEmpty() || busy() || !m_plan.error.isEmpty() || m_plan.cancelled
        || m_plan.archivePath.isEmpty() || !ZipArchiveRecovery::validate(m_plan).valid()) {
        return;
    }
    m_extractResult = {};
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_extractProgress = std::make_shared<ZipProgress>();
    const auto plan = m_plan;
    const auto cancel = m_cancelToken;
    const auto progress = m_extractProgress;
    m_extracting = true;
    m_extract.setFuture(QtConcurrent::run([plan, destination, cancel, progress] {
        return ZipArchiveRecovery::extract(plan, destination, cancel, progress);
    }));
    m_timer.start();
    refresh();
}

QString ZipArchiveRecoveryPage::encodingLabel(const ZipEntry& e) const {
    if (e.unsafeRawPath) return tr("Unsafe path");
    if (const auto* c = e.currentCandidate()) {
        const QString name = EncodingConverter::name(c->encoding);
        return c->siblingBoosted ? tr("%1 (sibling prior)").arg(name) : name;
    }
    if (e.nameSource == ZipNameSource::Detected) return tr("Manual");
    switch (e.nameSource) {
    case ZipNameSource::Ascii: return tr("ASCII");
    case ZipNameSource::Utf8Flag: return tr("UTF-8 (Bit 11)");
    case ZipNameSource::UnicodeExtraField: return tr("UTF-8 (0x7075)");
    case ZipNameSource::Detected: return tr("Manual");
    }
    return {};
}

void ZipArchiveRecoveryPage::rebuildTree() {
    m_model->removeRows(0, m_model->rowCount());
    m_rows.clear();
    m_selected = -1;
    if (!m_plan.error.isEmpty() || m_plan.cancelled) return;
    for (int i = 0; i < m_plan.entries.size(); ++i) {
        const auto& e = m_plan.entries[i];
        auto* item = new QStandardItem(e.selectedName);
        item->setData(i, Qt::UserRole);
        if (e.directory) {
            auto font = item->font();
            font.setBold(true);
            item->setFont(font);
        }
        QList<QStandardItem*> row{
            item,
            new QStandardItem(encodingLabel(e)),
            new QStandardItem(),
            new QStandardItem(e.directory ? tr("Folder") : formatSize(e.uncompressedSize))
        };
        if (e.parent >= 0 && e.parent < m_rows.size()) m_rows[e.parent]->appendRow(row);
        else m_model->appendRow(row);
        m_rows.append(item);
    }
    m_tree->expandToDepth(1);
    m_tree->setColumnWidth(0, 240);
    m_tree->setColumnWidth(1, 165);
    m_tree->setColumnWidth(2, 180);
    refreshPlan();
    if (!m_rows.isEmpty()) m_tree->setCurrentIndex(m_rows.first()->index());
}

void ZipArchiveRecoveryPage::refreshPlan() {
    const auto validation = ZipArchiveRecovery::validate(m_plan);
    for (int i = 0; i < m_rows.size() && i < m_plan.entries.size(); ++i) {
        const auto& e = m_plan.entries[i];
        const auto* parent = m_rows[i]->parent();
        const int row = m_rows[i]->row();
        auto* encItem = parent ? parent->child(row, 1) : m_model->item(row, 1);
        auto* statusItem = parent ? parent->child(row, 2) : m_model->item(row, 2);
        auto* sizeItem = parent ? parent->child(row, 3) : m_model->item(row, 3);
        m_rows[i]->setText(e.selectedName);
        m_rows[i]->setToolTip(validation.paths[i]);
        if (encItem) {
            encItem->setText(encodingLabel(e));
            encItem->setToolTip(encItem->text());
        }
        if (statusItem) {
            QString st;
            if (!validation.errors[i].isEmpty()) st = validation.errors[i];
            else if (e.issue == ZipEntryIssue::Symlink) st = tr("Ignored (symlink)");
            else st = e.directory ? tr("Create folder") : tr("Ready");
            statusItem->setText(st);
            statusItem->setToolTip(st);
        }
        if (sizeItem) {
            sizeItem->setText(e.directory ? tr("Folder") : formatSize(e.uncompressedSize));
        }
    }
}

void ZipArchiveRecoveryPage::setName(const QString& name, const int candidateIndex) {
    if (busy() || m_selected < 0 || m_selected >= m_plan.entries.size()) return;
    auto& e = m_plan.entries[m_selected];
    if (e.unsafeRawPath) return;
    e.selectedName = name;
    if (candidateIndex >= 0 && candidateIndex < e.candidates.size()) {
        e.selectedCandidate = candidateIndex;
    } else {
        e.selectedCandidate = -1;
        for (int c = 0; c < e.candidates.size(); ++c) {
            if (e.candidates[c].name == name) {
                e.selectedCandidate = c;
                break;
            }
        }
    }
    m_name->setText(name);
    m_extractResult = {};
    refreshPlan();
    refresh();
}

void ZipArchiveRecoveryPage::selectEntry(const int index) {
    m_selected = index;
    if (index >= 0 && index < m_plan.entries.size()) m_name->setText(m_plan.entries[index].selectedName);
    refresh();
}

void ZipArchiveRecoveryPage::refresh() {
    const bool working = busy();
    const auto validation = ZipArchiveRecovery::validate(m_plan);
    const bool hasPlan = !m_plan.archivePath.isEmpty() && m_plan.error.isEmpty() && !m_plan.cancelled;

    m_open->setEnabled(!working);
    m_rescan->setEnabled(!working && !m_archivePath.isEmpty());
    m_tree->setEnabled(!working);
    m_cancel->setVisible(working);
    m_applyRecommended->setEnabled(!working && hasPlan && !m_plan.entries.isEmpty());
    m_folderEncoding->setEnabled(!working && hasPlan && !m_plan.entries.isEmpty());
    m_applyFolderEncoding->setEnabled(!working && hasPlan && !m_plan.entries.isEmpty());
    m_export->setEnabled(!working && hasPlan && validation.valid());

    const bool selected = m_selected >= 0 && m_selected < m_plan.entries.size();
    const ZipEntry* entry = selected ? &m_plan.entries[m_selected] : nullptr;
    const bool editable = selected && !working && !entry->unsafeRawPath && entry->issue != ZipEntryIssue::Symlink;
    m_name->setEnabled(editable);
    m_applyName->setEnabled(editable);
    m_resetName->setEnabled(editable);

    m_path->setText(m_archivePath.isEmpty() ? tr("No ZIP archive selected.") : m_archivePath);

    int detectedCount = 0, errorCount = 0, fileCount = 0;
    for (int i = 0; i < m_plan.entries.size(); ++i) {
        if (!m_plan.entries[i].directory) ++fileCount;
        if (m_plan.entries[i].nameSource == ZipNameSource::Detected) ++detectedCount;
        if (!validation.errors[i].isEmpty()) ++errorCount;
    }
    m_summary->setText(hasPlan
        ? tr("%1 entries (%2 files) · %3 decoded · %4 errors%5")
            .arg(m_plan.entries.size()).arg(fileCount).arg(detectedCount).arg(errorCount)
            .arg(validation.symlinkCount > 0 ? tr(" · %1 symlinks ignored").arg(validation.symlinkCount) : QString())
        : QString());

    if (m_scanning) {
        const int done = m_scanProgress ? m_scanProgress->processed.load() : 0;
        const int total = m_scanProgress ? m_scanProgress->total.load() : 0;
        m_status->setText(tr("Inspecting ZIP central directory and detecting segment encodings: %1 / %2…").arg(done).arg(total));
        m_progress->setVisible(true);
        m_progress->setRange(0, std::max(1, total));
        m_progress->setValue(done);
    } else if (m_extracting) {
        const int done = m_extractProgress ? m_extractProgress->processed.load() : 0;
        const int total = m_extractProgress ? m_extractProgress->total.load() : 0;
        const double mib = m_extractProgress ? static_cast<double>(m_extractProgress->bytes.load()) / (1024.0 * 1024.0) : 0.0;
        m_status->setText(tr("Verifying and extracting safely: %1 / %2 entries (%3 MiB)…").arg(done).arg(total).arg(mib, 0, 'f', 1));
        m_progress->setVisible(true);
        m_progress->setRange(0, std::max(1, total));
        m_progress->setValue(done);
    } else {
        m_progress->hide();
        if (!m_extractResult.error.isEmpty()) {
            m_status->setText(m_extractResult.error + (m_extractResult.outputCreated
                ? tr(" Partial output remains at %1; choose a new destination for another attempt.").arg(m_extractResult.destination)
                : QString()));
        } else if (m_extractResult.success) {
            m_status->setText(tr("Extracted safely to %1 (%2 files, %3 folders%4).")
                .arg(m_extractResult.destination).arg(m_extractResult.extractedFiles).arg(m_extractResult.createdDirectories)
                .arg(m_extractResult.skippedSymlinks > 0 ? tr(", %1 symlinks skipped").arg(m_extractResult.skippedSymlinks) : QString()));
        } else if (!m_plan.error.isEmpty()) {
            m_status->setText(m_plan.error);
        } else if (m_plan.cancelled) {
            m_status->setText(tr("Operation cancelled; no complete plan is available."));
        } else if (hasPlan) {
            m_status->setText(tr("Scanned %1 (%2 uncompressed). Review decoded paths before extracting.")
                .arg(formatSize(static_cast<quint64>(m_plan.archiveSize)), formatSize(m_plan.totalUncompressedBytes)));
        } else {
            m_status->setText(tr("Choose or drop a ZIP archive. Raw filename bytes are decoded per path segment without touching the archive."));
        }
    }

    for (int i = 0; i < 5; ++i) {
        const bool available = entry && !entry->unsafeRawPath && i < entry->candidates.size();
        auto* b = m_candidates[i];
        b->setEnabled(available && !working && entry->issue != ZipEntryIssue::Symlink);
        b->setChecked(available && entry->selectedCandidate == i);
        if (available) {
            const auto& c = entry->candidates[i];
            const QString encName = EncodingConverter::name(c.encoding);
            b->setText(QStringLiteral("%1\n%2 · %3 / 100")
                .arg(b->fontMetrics().elidedText(c.name, Qt::ElideMiddle, std::max(60, b->width() - 16)))
                .arg(encName)
                .arg(c.score, 0, 'f', 1));
            b->setToolTip(QStringLiteral("%1 (%2)").arg(c.name, encName));
        } else {
            b->setText(tr("Candidate %1\nUnavailable").arg(i + 1));
            b->setToolTip({});
        }
        ui::styleSegmentedButton(b, b->isChecked());
    }

    if (!entry) {
        m_name->clear();
        m_details->clear();
        return;
    }
    if (!m_name->hasFocus() || working) m_name->setText(entry->selectedName);

    QStringList details;
    details << tr("Planned relative path: %1").arg(validation.paths[m_selected]);
    details << tr("Encoding source: %1").arg(encodingLabel(*entry));
    details << tr("Raw segment bytes (%1 B): %2").arg(entry->rawSegment.size()).arg(formatHex(entry->rawSegment));
    if (!entry->directory) {
        details << tr("Compression: %1 · Compressed: %2 · Uncompressed: %3 · CRC-32: %4")
            .arg(ZipArchiveRecovery::compressionMethodName(entry->compressionMethod),
                 formatSize(entry->compressedSize),
                 formatSize(entry->uncompressedSize),
                 QStringLiteral("0x%1").arg(entry->crc32, 8, 16, QChar('0')).toUpper());
    } else if (entry->syntheticDirectory) {
        details << tr("Implicit parent folder synthesized from archive file paths.");
    }
    if (!validation.errors[m_selected].isEmpty()) {
        details << tr("Error: %1").arg(validation.errors[m_selected]);
    }
    if (entry->issue == ZipEntryIssue::Symlink) {
        details << tr("Security notice: Symbolic link entries are ignored and never created during extraction.");
    }
    for (int i = 0; i < entry->candidates.size(); ++i) {
        const auto& c = entry->candidates[i];
        details << tr("Candidate %1: %2 [%3, %4 / 100%5]")
            .arg(i + 1).arg(c.name, EncodingConverter::name(c.encoding))
            .arg(c.score, 0, 'f', 1)
            .arg(c.siblingBoosted ? tr(", sibling prior") : QString());
    }
    details << tr("Extraction stays offline, verifies SHA-256 and CRC-32, blocks path traversal and zip bombs, and writes exclusively to a new directory.");
    m_details->setPlainText(details.join('\n'));
}

void ZipArchiveRecoveryPage::dragEnterEvent(QDragEnterEvent* event) {
    if (!singleZipFile(event->mimeData()).isEmpty()) event->acceptProposedAction();
}

void ZipArchiveRecoveryPage::dropEvent(QDropEvent* event) {
    const QString path = singleZipFile(event->mimeData());
    if (path.isEmpty()) return;
    event->acceptProposedAction();
    openArchive(path);
}

void ZipArchiveRecoveryPage::retranslate() {
    m_title->setText(tr("1  Choose a ZIP archive with mixed filename encodings"));
    m_description->setText(tr("Inspect raw ZIP central directory bytes locally, detect encodings per path segment (UTF-8, GBK, Shift-JIS, Big5, EUC-KR), and extract safely to a new directory. Supports Store and Deflate; limits: 5,000 entries, 32 levels, 512 MiB."));
    m_open->setText(tr("Choose ZIP…"));
    m_rescan->setText(tr("Scan again"));
    m_cancel->setText(tr("Cancel"));
    m_planLabel->setText(tr("2  Review decoded paths and extract safely"));
    m_applyRecommended->setText(tr("Apply all recommended"));
    m_folderEncLabel->setText(tr("Folder encoding"));
    m_applyFolderEncoding->setText(tr("Apply to folder"));
    m_nameLabel->setText(tr("Proposed name"));
    m_applyName->setText(tr("Apply to plan"));
    m_resetName->setText(tr("Reset segment"));
    m_export->setText(tr("Extract to new directory…"));
    m_model->setHorizontalHeaderLabels({tr("Decoded name"), tr("Encoding / source"), tr("Status"), tr("Size")});
    refreshPlan();
    refresh();
}

void ZipArchiveRecoveryPage::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) retranslate();
}
