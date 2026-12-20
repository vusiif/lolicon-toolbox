#include "BatchFileRecoveryPage.h"
#include "UiTheme.h"
#include <ElaCheckBox.h>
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
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMimeData>
#include <QPointer>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>
using namespace mojibake;
namespace {
QString singleDirectory(const QMimeData* mime) {
    if (!mime || !mime->hasUrls() || mime->urls().size() != 1 || !mime->urls().first().isLocalFile()) return {};
    const auto path = mime->urls().first().toLocalFile();
    const QFileInfo info(path);
    return info.isDir() && !info.isSymLink() && !info.isJunction() ? path : QString();
}
QString formatSize(const qint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QStringLiteral("%1 KiB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2);
}
}
BatchFileRecoveryPage::BatchFileRecoveryPage(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {32, 12, 32, 28}, 14);
    Q_UNUSED(scroll);
    const auto button = [content](const char* name) {
        auto* b = new ElaPushButton(content);
        b->setObjectName(name);
        return b;
    };

    // Step 1: source directory and scan filters.
    auto* sourceCard = ui::makeCard(content);
    auto* sourceLayout = new QVBoxLayout(sourceCard);
    sourceLayout->setContentsMargins(18, 14, 18, 16);
    sourceLayout->setSpacing(8);
    m_title = ui::label({}, 12, ui::Tone::Primary, sourceCard);
    m_description = ui::label({}, 9, ui::Tone::Secondary, sourceCard);
    m_open = button("batchOpen");
    ui::primaryButton(m_open);
    m_open->setMinimumWidth(120);
    m_rescan = button("batchRescan");
    m_cancel = button("batchCancel");
    m_cancel->hide();
    m_path = ui::label({}, 10, ui::Tone::Secondary, sourceCard);
    m_path->setTextFormat(Qt::PlainText);
    m_path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* actions = new QHBoxLayout;
    actions->setSpacing(8);
    actions->addWidget(m_open);
    actions->addWidget(m_rescan);
    actions->addWidget(m_cancel);
    actions->addSpacing(8);
    actions->addWidget(m_path, 1);

    m_sourceLabel = ui::label({}, 10, ui::Tone::Secondary, sourceCard);
    m_source = new ElaComboBox(sourceCard);
    m_source->setObjectName("batchSourceEncoding");
    m_source->addItem({}, -1);
    for (auto e : EncodingConverter::supported()) m_source->addItem(EncodingConverter::name(e), static_cast<int>(e));
    m_filterLabel = ui::label({}, 10, ui::Tone::Secondary, sourceCard);
    m_filter = new ElaLineEdit(sourceCard);
    m_filter->setObjectName("batchExtensionFilter");
    auto* filterRow = new QHBoxLayout;
    filterRow->setSpacing(8);
    filterRow->addWidget(m_sourceLabel);
    filterRow->addWidget(m_source);
    filterRow->addSpacing(12);
    filterRow->addWidget(m_filterLabel);
    filterRow->addWidget(m_filter, 1);

    m_status = ui::label({}, 10, ui::Tone::Secondary, sourceCard);
    m_status->setObjectName("batchStatus");
    m_status->setTextFormat(Qt::PlainText);
    m_progress = new ElaProgressBar(sourceCard);
    m_progress->setObjectName("batchProgress");
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(6);
    m_progress->hide();

    sourceLayout->addWidget(m_title);
    sourceLayout->addWidget(m_description);
    sourceLayout->addLayout(actions);
    sourceLayout->addLayout(filterRow);
    sourceLayout->addWidget(m_status);
    sourceLayout->addWidget(m_progress);
    layout->addWidget(sourceCard);

    // Step 2: review plan, inspect candidates, and export copy.
    auto* planCard = ui::makeCard(content);
    auto* planLayout = new QVBoxLayout(planCard);
    planLayout->setContentsMargins(18, 14, 18, 16);
    planLayout->setSpacing(10);
    m_planLabel = ui::label({}, 12, ui::Tone::Primary, planCard);

    m_selectAll = button("batchSelectAll");
    m_selectRepaired = button("batchSelectRepaired");
    m_deselectAll = button("batchDeselectAll");
    m_summary = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_summary->setObjectName("batchSummary");
    auto* bulkRow = new QHBoxLayout;
    bulkRow->setSpacing(8);
    bulkRow->addWidget(m_selectAll);
    bulkRow->addWidget(m_selectRepaired);
    bulkRow->addWidget(m_deselectAll);
    bulkRow->addStretch();
    bulkRow->addWidget(m_summary);

    m_tree = new ElaTreeView(planCard);
    m_tree->setObjectName("batchTree");
    m_tree->setMinimumHeight(240);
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
        auto* b = button(qPrintable(QStringLiteral("batchCandidate%1").arg(i + 1)));
        b->setCheckable(true);
        b->setFixedHeight(58);
        b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        auto font = b->font();
        font.setPixelSize(12);
        b->setFont(font);
        m_candidates[i] = b;
        candidatesRow->addWidget(b, 1);
        connect(b, &ElaPushButton::clicked, this, [this, i] { setSelectedCandidate(i); });
    }

    m_previewLabel = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_preview = new ElaPlainTextEdit(planCard);
    m_preview->setObjectName("batchPreview");
    m_preview->setReadOnly(true);
    m_preview->setMinimumHeight(110);
    m_details = new ElaPlainTextEdit(planCard);
    m_details->setObjectName("batchDetails");
    m_details->setReadOnly(true);
    m_details->setMinimumHeight(90);

    m_outputLabel = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_output = new ElaComboBox(planCard);
    m_output->setObjectName("batchOutputEncoding");
    for (auto e : EncodingConverter::supported()) m_output->addItem(EncodingConverter::name(e), static_cast<int>(e));
    m_output->setCurrentIndex(std::max(0, m_output->findData(static_cast<int>(Encoding::Utf8))));

    m_newlineLabel = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_newlines = new ElaComboBox(planCard);
    m_newlines->setObjectName("batchNewlines");
    for (int i = 0; i < 3; ++i) m_newlines->addItem({}, i);

    m_bomLabel = ui::label({}, 10, ui::Tone::Secondary, planCard);
    m_bomPolicy = new ElaComboBox(planCard);
    m_bomPolicy->setObjectName("batchBomPolicy");
    m_bomPolicy->addItem({}, static_cast<int>(BomPolicy::PreserveSource));
    m_bomPolicy->addItem({}, static_cast<int>(BomPolicy::Strip));
    m_bomPolicy->addItem({}, static_cast<int>(BomPolicy::Write));

    auto* exportRow1 = new QHBoxLayout;
    exportRow1->setSpacing(8);
    exportRow1->addWidget(m_outputLabel);
    exportRow1->addWidget(m_output);
    exportRow1->addSpacing(12);
    exportRow1->addWidget(m_newlineLabel);
    exportRow1->addWidget(m_newlines);
    exportRow1->addSpacing(12);
    exportRow1->addWidget(m_bomLabel);
    exportRow1->addWidget(m_bomPolicy);
    exportRow1->addStretch();

    m_copyUnchanged = new ElaCheckBox(planCard);
    m_copyUnchanged->setObjectName("batchCopyUnchanged");
    m_copyUnchanged->setChecked(true);
    m_export = button("batchExport");
    ui::primaryButton(m_export);
    auto* exportRow2 = new QHBoxLayout;
    exportRow2->setSpacing(12);
    exportRow2->addWidget(m_export);
    exportRow2->addWidget(m_copyUnchanged);
    exportRow2->addStretch();

    planLayout->addWidget(m_planLabel);
    planLayout->addLayout(bulkRow);
    planLayout->addWidget(m_tree);
    planLayout->addLayout(candidatesRow);
    planLayout->addWidget(m_previewLabel);
    planLayout->addWidget(m_preview);
    planLayout->addWidget(m_details);
    planLayout->addLayout(exportRow1);
    planLayout->addLayout(exportRow2);
    layout->addWidget(planCard, 1);

    connect(m_open, &ElaPushButton::clicked, this, [this] {
        QPointer<BatchFileRecoveryPage> safeThis(this);
        if (const auto path = QFileDialog::getExistingDirectory(this, tr("Choose the source directory")); safeThis && !path.isEmpty())
            safeThis->scanDirectory(path);
    });
    connect(m_rescan, &ElaPushButton::clicked, this, [this] { scanDirectory(m_directory); });
    connect(m_cancel, &ElaPushButton::clicked, this, [this] { if (m_cancelToken) m_cancelToken->store(true); });
    connect(m_source, &QComboBox::currentIndexChanged, this, [this] { if (!m_directory.isEmpty() && !busy()) scanDirectory(m_directory); });
    connect(m_filter, &QLineEdit::returnPressed, this, [this] { if (!m_directory.isEmpty() && !busy()) scanDirectory(m_directory); });
    connect(m_selectAll, &ElaPushButton::clicked, this, [this] { setBulkSelection(true, false); });
    connect(m_selectRepaired, &ElaPushButton::clicked, this, [this] { setBulkSelection(true, true); });
    connect(m_deselectAll, &ElaPushButton::clicked, this, [this] { setBulkSelection(false, false); });
    connect(m_output, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(m_newlines, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(m_bomPolicy, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(m_copyUnchanged, &QCheckBox::toggled, this, [this] { refreshRows(); refresh(); });
    connect(m_model, &QStandardItemModel::itemChanged, this, [this](QStandardItem* item) {
        if (m_updatingModel || !item || item->column() != 0 || !item->isCheckable()) return;
        const int idx = item->data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= m_plan.entries.size()) return;
        m_plan.entries[idx].convert = (item->checkState() == Qt::Checked);
        m_exportResult = {};
        refreshRows();
        refresh();
    });
    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& index) {
        selectEntry(index.isValid() ? index.siblingAtColumn(0).data(Qt::UserRole).toInt() : -1);
    });
    connect(m_export, &ElaPushButton::clicked, this, [this] {
        QPointer<BatchFileRecoveryPage> safeThis(this);
        const QFileInfo source(m_plan.root);
        QFileDialog dialog(nullptr, tr("Create a converted directory copy"), source.dir().filePath(source.fileName() + ".converted"));
        if (testAttribute(Qt::WA_DontShowOnScreen)) dialog.setAttribute(Qt::WA_DontShowOnScreen);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setFileMode(QFileDialog::AnyFile);
        dialog.setOption(QFileDialog::DontConfirmOverwrite);
        if (dialog.exec() == QDialog::Accepted && safeThis && !dialog.selectedFiles().isEmpty())
            safeThis->exportCopy(dialog.selectedFiles().first());
    });
    connect(&m_scan, &QFutureWatcher<BatchPlan>::finished, this, [this] {
        m_scanning = false;
        m_plan = m_scan.result();
        m_timer.stop();
        rebuildTree();
        refresh();
    });
    connect(&m_exportWatcher, &QFutureWatcher<BatchExportResult>::finished, this, [this] {
        m_exporting = false;
        m_exportResult = m_exportWatcher.result();
        m_timer.stop();
        refresh();
    });
    m_timer.setInterval(200);
    connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this] { refresh(); });
    retranslate();
}

BatchFileRecoveryPage::~BatchFileRecoveryPage() {
    m_timer.stop();
    if (m_cancelToken) m_cancelToken->store(true);
    static_cast<void>(m_scan.disconnect(this));
    static_cast<void>(m_exportWatcher.disconnect(this));
    if (m_scan.isRunning()) { m_scan.cancel(); m_scan.waitForFinished(); }
    if (m_exportWatcher.isRunning()) { m_exportWatcher.cancel(); m_exportWatcher.waitForFinished(); }
}

bool BatchFileRecoveryPage::busy() const { return m_scanning || m_exporting; }

std::optional<Encoding> BatchFileRecoveryPage::forcedEncoding() const {
    return m_source->currentData().toInt() < 0 ? std::nullopt : std::optional{static_cast<Encoding>(m_source->currentData().toInt())};
}

BatchExportOptions BatchFileRecoveryPage::exportOptions() const {
    return {
        .outputEncoding = static_cast<Encoding>(m_output->currentData().toInt()),
        .bomPolicy = static_cast<BomPolicy>(m_bomPolicy->currentData().toInt()),
        .newlines = static_cast<Newlines>(m_newlines->currentData().toInt()),
        .copyNonConverted = m_copyUnchanged->isChecked(),
    };
}

void BatchFileRecoveryPage::scanDirectory(const QString& path) {
    if (path.isEmpty() || busy()) return;
    m_directory = path;
    m_plan = {};
    m_exportResult = {};
    m_selected = -1;
    m_model->removeRows(0, m_model->rowCount());
    m_rows.clear();
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_scanProgress = std::make_shared<BatchProgress>();
    const auto forced = forcedEncoding();
    const auto extensions = BatchFileRecovery::parseExtensions(m_filter->text());
    const auto cancel = m_cancelToken;
    const auto progress = m_scanProgress;
    m_scanning = true;
    m_scan.setFuture(QtConcurrent::run([path, forced, extensions, cancel, progress] {
        return BatchFileRecovery::scan(path, forced, extensions, cancel, progress);
    }));
    m_timer.start();
    refresh();
}

void BatchFileRecoveryPage::exportCopy(const QString& destination) {
    const auto options = exportOptions();
    if (destination.isEmpty() || busy() || !BatchFileRecovery::validateExport(m_plan, options).isEmpty()) return;
    m_exportResult = {};
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_exportProgress = std::make_shared<BatchProgress>();
    const auto plan = m_plan;
    const auto cancel = m_cancelToken;
    const auto progress = m_exportProgress;
    m_exporting = true;
    m_exportWatcher.setFuture(QtConcurrent::run([plan, destination, options, cancel, progress] {
        return BatchFileRecovery::exportCopy(plan, destination, options, cancel, progress);
    }));
    m_timer.start();
    refresh();
}

QString BatchFileRecoveryPage::candidateLabel(const BatchCandidateSummary& c) const {
    if (c.repairPath.isEmpty()) {
        if (c.mixedEncodings && !c.mixedEncodingList.isEmpty()) {
            QStringList names;
            for (const auto e : c.mixedEncodingList) names << EncodingConverter::name(e);
            return tr("Mixed (%1)").arg(names.join(" + "));
        }
        return EncodingConverter::name(c.encoding);
    }
    if (c.lossy) return tr("Rebuilt GBK (lossy)");
    QStringList steps;
    for (const auto& step : c.repairPath) {
        if (step.escape == EscapeKind::HtmlEntity) steps << tr("HTML entities");
        else if (step.escape == EscapeKind::JsonUnicode) steps << tr("JSON escapes");
        else steps << tr("%1 as %2").arg(EncodingConverter::name(step.decodeAs), EncodingConverter::name(step.encodeAs));
    }
    return EncodingConverter::name(c.encoding) + QStringLiteral(" · ") + steps.join(QStringLiteral(" → "));
}

QString BatchFileRecoveryPage::stateLabel(const BatchEntry& e) const {
    switch (e.state) {
    case BatchFileState::Directory: return tr("Folder");
    case BatchFileState::Binary: return tr("Binary");
    case BatchFileState::TooLarge: return tr("> 10 MiB");
    case BatchFileState::InvalidBom: return tr("BOM mismatch");
    case BatchFileState::NoCandidates: return tr("No valid decoding");
    case BatchFileState::FilteredOut: return tr("Filtered out");
    case BatchFileState::Ready:
        if (const auto* c = e.currentCandidate()) return candidateLabel(*c);
        return tr("Ready");
    }
    return {};
}

QString BatchFileRecoveryPage::actionLabel(const BatchEntry& e) const {
    if (e.directory) return m_copyUnchanged->isChecked() ? tr("Create folder") : tr("If needed");
    if (e.convert && e.state == BatchFileState::Ready)
        return e.hasRepair() ? tr("Repair & convert") : tr("Convert encoding");
    return m_copyUnchanged->isChecked() ? tr("Copy original") : tr("Skip");
}

void BatchFileRecoveryPage::rebuildTree() {
    m_updatingModel = true;
    m_model->removeRows(0, m_model->rowCount());
    m_rows.clear();
    m_selected = -1;
    if (m_plan.error.isEmpty() && !m_plan.cancelled) {
        for (int i = 0; i < m_plan.entries.size(); ++i) {
            const auto& e = m_plan.entries[i];
            auto* item = new QStandardItem(e.relativePath.section('/', -1));
            item->setData(i, Qt::UserRole);
            if (e.directory) {
                auto font = item->font();
                font.setBold(true);
                item->setFont(font);
            } else if (e.state == BatchFileState::Ready) {
                item->setCheckable(true);
                item->setCheckState(e.convert ? Qt::Checked : Qt::Unchecked);
            }
            QList<QStandardItem*> row{
                item,
                new QStandardItem(stateLabel(e)),
                new QStandardItem(actionLabel(e)),
                new QStandardItem(e.directory ? QString() : formatSize(e.size))
            };
            if (e.parent >= 0 && e.parent < m_rows.size()) m_rows[e.parent]->appendRow(row);
            else m_model->appendRow(row);
            m_rows.append(item);
        }
        m_tree->expandToDepth(1);
        m_tree->setColumnWidth(0, 240);
        m_tree->setColumnWidth(1, 210);
        m_tree->setColumnWidth(2, 130);
    }
    m_updatingModel = false;
    refreshRows();
    if (!m_rows.isEmpty()) m_tree->setCurrentIndex(m_rows.first()->index());
}

void BatchFileRecoveryPage::refreshRows() {
    m_updatingModel = true;
    for (int i = 0; i < m_rows.size() && i < m_plan.entries.size(); ++i) {
        const auto& e = m_plan.entries[i];
        const auto* parent = m_rows[i]->parent();
        const int row = m_rows[i]->row();
        auto* detected = parent ? parent->child(row, 1) : m_model->item(row, 1);
        auto* action = parent ? parent->child(row, 2) : m_model->item(row, 2);
        if (m_rows[i]->isCheckable()) m_rows[i]->setCheckState(e.convert ? Qt::Checked : Qt::Unchecked);
        m_rows[i]->setToolTip(e.relativePath);
        if (detected) {
            detected->setText(stateLabel(e));
            detected->setToolTip(detected->text());
        }
        if (action) {
            action->setText(actionLabel(e));
            action->setToolTip(action->text());
        }
    }
    m_updatingModel = false;
}

void BatchFileRecoveryPage::selectEntry(const int index) {
    m_selected = index;
    refresh();
}

void BatchFileRecoveryPage::setSelectedCandidate(const int candidateIndex) {
    if (busy() || m_selected < 0 || m_selected >= m_plan.entries.size()) return;
    auto& e = m_plan.entries[m_selected];
    if (e.state != BatchFileState::Ready || candidateIndex < 0 || candidateIndex >= e.candidates.size()) return;
    e.selectedCandidate = candidateIndex;
    e.convert = true;
    m_exportResult = {};
    refreshRows();
    refresh();
}

void BatchFileRecoveryPage::setBulkSelection(const bool selectAll, const bool repairedOnly) {
    if (busy()) return;
    for (auto& e : m_plan.entries) {
        if (e.state != BatchFileState::Ready) continue;
        if (!selectAll) e.convert = false;
        else if (repairedOnly) e.convert = e.hasRepair();
        else e.convert = true;
    }
    m_exportResult = {};
    refreshRows();
    refresh();
}

void BatchFileRecoveryPage::refresh() {
    const bool working = busy();
    const auto options = exportOptions();
    const bool bomSupported = !ByteEncodingAnalyzer::bom(options.outputEncoding).isEmpty();
    if (!bomSupported && options.bomPolicy == BomPolicy::Write) {
        const QSignalBlocker block(m_bomPolicy);
        m_bomPolicy->setCurrentIndex(0);
    }
    const auto validationError = BatchFileRecovery::validateExport(m_plan, exportOptions());

    m_open->setEnabled(!working);
    m_rescan->setEnabled(!working && !m_directory.isEmpty());
    m_source->setEnabled(!working);
    m_filter->setEnabled(!working);
    m_tree->setEnabled(!working);
    m_output->setEnabled(!working);
    m_newlines->setEnabled(!working);
    m_bomPolicy->setEnabled(!working);
    m_copyUnchanged->setEnabled(!working);
    m_cancel->setVisible(working);

    const bool hasPlan = !m_plan.root.isEmpty() && m_plan.error.isEmpty() && !m_plan.cancelled;
    int readyCount = 0, convertCount = 0, repairedCount = 0, otherCount = 0;
    for (const auto& e : m_plan.entries) {
        if (e.directory) continue;
        if (e.state == BatchFileState::Ready) {
            ++readyCount;
            if (e.convert) ++convertCount;
            if (e.hasRepair()) ++repairedCount;
        } else {
            ++otherCount;
        }
    }
    m_selectAll->setEnabled(!working && hasPlan && readyCount > 0);
    m_selectRepaired->setEnabled(!working && hasPlan && repairedCount > 0);
    m_deselectAll->setEnabled(!working && hasPlan && convertCount > 0);
    m_export->setEnabled(!working && hasPlan && validationError.isEmpty());

    m_path->setText(m_directory.isEmpty() ? tr("No directory selected.") : m_directory);
    m_summary->setText(hasPlan
        ? tr("%1 selected to convert (%2 repaired) · %3 text · %4 other").arg(convertCount).arg(repairedCount).arg(readyCount).arg(otherCount)
        : QString());

    if (m_scanning) {
        const int done = m_scanProgress ? m_scanProgress->processed.load() : 0;
        const int total = m_scanProgress ? m_scanProgress->total.load() : 0;
        const double mib = m_scanProgress ? static_cast<double>(m_scanProgress->bytes.load()) / (1024.0 * 1024.0) : 0.0;
        m_status->setText(tr("Scanning and analyzing files locally: %1 / %2 entries (%3 MiB)…").arg(done).arg(total).arg(mib, 0, 'f', 1));
        m_progress->setVisible(true);
        m_progress->setRange(0, std::max(1, total));
        m_progress->setValue(done);
    } else if (m_exporting) {
        const int done = m_exportProgress ? m_exportProgress->processed.load() : 0;
        const int total = m_exportProgress ? m_exportProgress->total.load() : 0;
        const double mib = m_exportProgress ? static_cast<double>(m_exportProgress->bytes.load()) / (1024.0 * 1024.0) : 0.0;
        m_status->setText(tr("Verifying and writing converted copy: %1 / %2 entries (%3 MiB)…").arg(done).arg(total).arg(mib, 0, 'f', 1));
        m_progress->setVisible(true);
        m_progress->setRange(0, std::max(1, total));
        m_progress->setValue(done);
    } else {
        m_progress->hide();
        if (!m_exportResult.error.isEmpty()) {
            m_status->setText(m_exportResult.error + (m_exportResult.outputCreated
                ? tr(" Partial output remains at %1; choose a new destination for another attempt.").arg(m_exportResult.destination)
                : QString()));
        } else if (m_exportResult.success) {
            m_status->setText(tr("Created directory copy: %1 (%2 converted, %3 copied verbatim, %4 skipped). Source files were preserved.")
                .arg(m_exportResult.destination).arg(m_exportResult.convertedFiles).arg(m_exportResult.copiedFiles).arg(m_exportResult.skippedFiles));
        } else if (!m_plan.error.isEmpty()) {
            m_status->setText(m_plan.error);
        } else if (m_plan.cancelled) {
            m_status->setText(tr("Scan cancelled; no complete plan is available."));
        } else if (hasPlan) {
            m_status->setText(tr("Scanned %1 entries (%2 MiB). Review selected files and candidates before exporting.")
                .arg(m_plan.entries.size()).arg(static_cast<double>(m_plan.totalBytes) / (1024.0 * 1024.0), 0, 'f', 1));
        } else {
            m_status->setText(tr("Choose or drop a directory. Files are analyzed locally; source files are never modified."));
        }
    }

    const bool selected = m_selected >= 0 && m_selected < m_plan.entries.size();
    const BatchEntry* entry = selected ? &m_plan.entries[m_selected] : nullptr;
    for (int i = 0; i < 5; ++i) {
        const bool available = entry && entry->state == BatchFileState::Ready && i < entry->candidates.size();
        auto* b = m_candidates[i];
        b->setEnabled(available && !working);
        b->setChecked(available && entry->selectedCandidate == i);
        if (available) {
            const auto label = candidateLabel(entry->candidates[i]);
            b->setText(QStringLiteral("%1\n%2 / 100")
                .arg(b->fontMetrics().elidedText(label, Qt::ElideMiddle, std::max(60, b->width() - 16)))
                .arg(entry->candidates[i].score, 0, 'f', 1));
            b->setToolTip(label);
        } else {
            b->setText(tr("Candidate %1\nUnavailable").arg(i + 1));
            b->setToolTip({});
        }
        ui::styleSegmentedButton(b, b->isChecked());
    }

    if (!entry) {
        m_preview->clear();
        m_details->clear();
        return;
    }
    const auto* cand = entry->currentCandidate();
    m_preview->setPlainText(cand ? cand->preview : QString());
    QStringList details{
        tr("Relative path: %1").arg(entry->relativePath),
        tr("Status: %1 · Action: %2").arg(stateLabel(*entry), actionLabel(*entry)),
    };
    if (!entry->directory) details << tr("File size: %1").arg(formatSize(entry->size));
    if (entry->bomEncoding) details << tr("Source BOM: %1").arg(EncodingConverter::name(*entry->bomEncoding));
    if (entry->preferredEncoding) details << tr("Byte evidence prefers %1.").arg(EncodingConverter::name(*entry->preferredEncoding));
    if (cand) {
        QStringList aliases;
        for (const auto e : cand->aliases) aliases << EncodingConverter::name(e);
        if (!aliases.isEmpty()) details << tr("Equivalent encodings: %1").arg(aliases.join(QStringLiteral(", ")));
        details << tr("Decoded characters: %1 · Score: %2 / 100 · Inverse verified: %3")
            .arg(cand->characterCount).arg(cand->score, 0, 'f', 1).arg(cand->reversible ? tr("Yes") : tr("No; partial or lossy"));
        if (cand->lossy) details << tr("Lossy GBK recovery: lost bytes are marked as □ and cannot be uniquely restored locally.");
        if (cand->characterCount > cand->preview.size())
            details << tr("Preview shows the first %1 characters. Export writes the complete file.").arg(cand->preview.size());
    }
    if (entry->inverseRepairSkipped)
        details << tr("For files larger than 1 MiB, only direct encoding detection was performed.");
    details << tr("All batch processing stays offline. Source files are verified by SHA-256 before and after export.");
    m_details->setPlainText(details.join('\n'));
}

void BatchFileRecoveryPage::dragEnterEvent(QDragEnterEvent* event) {
    if (!singleDirectory(event->mimeData()).isEmpty()) event->acceptProposedAction();
}

void BatchFileRecoveryPage::dropEvent(QDropEvent* event) {
    const auto path = singleDirectory(event->mimeData());
    if (path.isEmpty()) return;
    event->acceptProposedAction();
    scanDirectory(path);
}

void BatchFileRecoveryPage::retranslate() {
    m_title->setText(tr("1  Choose a directory for batch conversion"));
    m_description->setText(tr("Scan a directory locally to detect encodings and repair mojibake in text files, then export to a new directory. Limits: 1,000 entries, 32 levels, 256 MiB total, 10 MiB per text file. Links are not followed."));
    m_open->setText(tr("Choose directory"));
    m_rescan->setText(tr("Scan again"));
    m_cancel->setText(tr("Cancel"));
    m_sourceLabel->setText(tr("Source encoding"));
    m_source->setItemText(0, tr("Automatic comparison"));
    m_filterLabel->setText(tr("Extensions"));
    m_filter->setPlaceholderText(tr("e.g. txt, md, csv (empty = all text files)"));
    m_planLabel->setText(tr("2  Review files and export a converted copy"));
    m_selectAll->setText(tr("Select all text"));
    m_selectRepaired->setText(tr("Select repaired only"));
    m_deselectAll->setText(tr("Deselect all"));
    m_model->setHorizontalHeaderLabels({tr("File / Folder"), tr("Detected encoding / repair"), tr("Action"), tr("Size")});
    m_previewLabel->setText(tr("Selected file preview"));
    m_preview->setPlaceholderText(tr("Select a scanned text file to inspect its decoded preview."));
    m_outputLabel->setText(tr("Output encoding"));
    m_newlineLabel->setText(tr("Output newlines"));
    m_newlines->setItemText(0, tr("Preserve original"));
    m_newlines->setItemText(1, QStringLiteral("LF"));
    m_newlines->setItemText(2, QStringLiteral("CRLF"));
    m_bomLabel->setText(tr("BOM"));
    m_bomPolicy->setItemText(0, tr("Preserve source BOM"));
    m_bomPolicy->setItemText(1, tr("No BOM"));
    m_bomPolicy->setItemText(2, tr("Write BOM"));
    m_copyUnchanged->setText(tr("Copy non-converted files verbatim"));
    m_export->setText(tr("Create converted directory copy…"));
    refreshRows();
    refresh();
}

void BatchFileRecoveryPage::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) retranslate();
}
