#include "RenamePage.h"
#include "RenameEngine.h"
#include "UiTheme.h"
#include "fun_progress/FunProgressBar.h"

#include <ElaCheckBox.h>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaSpinBox.h>
#include <ElaFlowLayout.h>

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QItemSelectionModel>
#include <QMimeData>
#include <QSet>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace batch_rename {

namespace {

QFormLayout* ruleForm(QWidget* page)
{
    auto* form = new QFormLayout(page);
    form->setContentsMargins(12, 12, 12, 12);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    return form;
}

QString formatBytes(qint64 bytes) {
    if (bytes < 1024) return QString("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024 * 1024 * 1024) return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
    return QString("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

constexpr int kMaxCollectedFiles = 10000;

QString normalizeRenamePath(const QString& path) {
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString renamePathKey(const QString& normalizedPath) {
#ifdef Q_OS_WIN
    return normalizedPath.toCaseFolded();
#else
    return normalizedPath;
#endif
}

void collectFilesFromDirectory(const QString& rootDir,
                               QStringList& outPaths,
                               int maxCount,
                               const std::atomic_bool* cancel = nullptr) {
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return;
    }
    const QFileInfo rootInfo(rootDir);
    if (!rootInfo.exists() || !rootInfo.isDir() || rootInfo.isSymLink() || rootInfo.isJunction()) {
        return;
    }

    QSet<QString> visitedDirs;
    QStringList queue;
    const QString rootCanon = rootInfo.canonicalFilePath();
    if (!rootCanon.isEmpty()) {
        visitedDirs.insert(renamePathKey(rootCanon));
    }
    queue.append(rootInfo.absoluteFilePath());

    for (qsizetype q = 0; q < queue.size() && outPaths.size() < maxCount; ++q) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            return;
        }
        const QDir dir(queue[q]);
        const QFileInfoList entries = dir.entryInfoList(
            QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
            QDir::DirsFirst | QDir::Name);
        for (const QFileInfo& info : entries) {
            if (outPaths.size() >= maxCount || (cancel && cancel->load(std::memory_order_relaxed))) {
                return;
            }
            if (info.isSymLink() || info.isJunction()) {
                continue;
            }
            if (info.isDir()) {
                const QString canon = info.canonicalFilePath();
                const QString key = renamePathKey(canon.isEmpty() ? info.absoluteFilePath() : canon);
                if (!visitedDirs.contains(key)) {
                    visitedDirs.insert(key);
                    queue.append(info.absoluteFilePath());
                }
            } else if (info.isFile()) {
                outPaths.append(info.absoluteFilePath());
            }
        }
    }
}

void applyStatusForeground(QTableWidgetItem* item, RenameItemStatus status) {
    if (!item) return;
    const auto pal = ui::activePalette();
    switch (status) {
    case RenameItemStatus::Conflict:
    case RenameItemStatus::InvalidChars:
    case RenameItemStatus::Error:
        item->setForeground(QBrush(pal.danger));
        break;
    case RenameItemStatus::Success:
        item->setForeground(QBrush(pal.success));
        break;
    case RenameItemStatus::Reverted:
        item->setForeground(QBrush(pal.primary));
        break;
    case RenameItemStatus::Ready:
    default:
        item->setData(Qt::ForegroundRole, QVariant());
        break;
    }
}

void setFormLabelText(QFormLayout* form, QWidget* field, const QString& text) {
    if (!form || !field) return;
    if (auto* label = qobject_cast<QLabel*>(form->labelForField(field))) {
        label->setText(text);
    }
}

} // namespace

RenamePage::RenamePage(QWidget* parent)
    : ToolPage(parent) {
    setObjectName("batchRenamePage");
    setAcceptDrops(true);
    setupUi();

    m_scanWatcher = new QFutureWatcher<QStringList>(this);
    connect(m_scanWatcher, &QFutureWatcher<QStringList>::finished, this, [this] {
        const bool cancelled = m_cancelToken && m_cancelToken->load(std::memory_order_relaxed);
        const QStringList foundFiles = m_scanWatcher->result();
        m_cancelToken.reset();
        setBusy(false);
        if (cancelled) {
            m_statusSummaryLabel->setText(tr("Folder scan cancelled."));
            ui::setTone(m_statusSummaryLabel, ui::Tone::Secondary);
            return;
        }
        if (!foundFiles.isEmpty()) {
            addFilesToList(foundFiles);
        } else {
            refreshPreview();
        }
    });

    m_execWatcher = new QFutureWatcher<ExecutionOutcome>(this);
    connect(m_execWatcher, &QFutureWatcher<ExecutionOutcome>::finished, this, [this] {
        const ExecutionOutcome outcome = m_execWatcher->result();
        m_cancelToken.reset();
        m_previewItems = outcome.items;
        const auto& result = outcome.result;
        m_lastHistory = result.history;

        QStringList newPaths;
        newPaths.reserve(m_previewItems.size());
        for (const auto& item : m_previewItems) {
            newPaths.append(item.originalPath);
        }
        m_filePaths = newPaths;

        setBusy(false);
        m_undoBtn->setEnabled(!m_lastHistory.isEmpty());

        m_previewTable->setRowCount(m_previewItems.size());
        for (int i = 0; i < m_previewItems.size(); ++i) {
            const auto& item = m_previewItems.at(i);
            if (auto* origItem = m_previewTable->item(i, 1)) {
                origItem->setText(item.originalName);
                origItem->setToolTip(QDir::toNativeSeparators(item.originalPath));
            }
            if (auto* statusItem = m_previewTable->item(i, 3)) {
                if (item.status == RenameItemStatus::Success) {
                    statusItem->setText(tr("Success"));
                } else if (item.status == RenameItemStatus::Ready) {
                    statusItem->setText(tr("Ready"));
                } else {
                    statusItem->setText(tr("Error: %1").arg(item.statusMessage));
                }
                applyStatusForeground(statusItem, item.status);
                statusItem->setToolTip(statusItem->text());
            }
        }

        if (outcome.cancelled) {
            m_statusSummaryLabel->setText(tr("Batch rename cancelled. Completed items were rolled back where possible."));
            ui::setTone(m_statusSummaryLabel, m_lastHistory.isEmpty() ? ui::Tone::Secondary : ui::Tone::Danger);
        } else {
            m_statusSummaryLabel->setText(tr("Batch rename completed! Successfully renamed: %1 / %2 file(s).")
                                              .arg(result.successCount)
                                              .arg(result.totalCount));
            ui::setTone(m_statusSummaryLabel, result.failCount == 0 ? ui::Tone::Success : ui::Tone::Danger);
        }
        m_executeBtn->setEnabled(false);
    });

    ui::onThemeChanged(this, [this] { refreshTableColors(); });
    retranslateUi();
}

RenamePage::~RenamePage() {
    if (m_cancelToken) {
        m_cancelToken->store(true, std::memory_order_relaxed);
    }
    if (m_scanWatcher) {
        m_scanWatcher->disconnect(this);
        if (m_scanWatcher->isRunning()) {
            m_scanWatcher->waitForFinished();
        }
    }
    if (m_execWatcher) {
        m_execWatcher->disconnect(this);
        if (m_execWatcher->isRunning()) {
            m_execWatcher->waitForFinished();
        }
    }
}

void RenamePage::setupUi() {
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scrollArea = new ElaScrollArea(this);
    ui::styleToolScrollArea(scrollArea);
    outerLayout->addWidget(scrollArea, 1);

    auto* contentWidget = new QWidget(scrollArea);
    scrollArea->setWidget(contentWidget);
    contentWidget->setAutoFillBackground(false);
    scrollArea->viewport()->setAutoFillBackground(false);

    auto* mainLayout = new QVBoxLayout(contentWidget);
    mainLayout->setContentsMargins(20, 20, 20, 20);
    mainLayout->setSpacing(14);

    // Title & Hint
    m_titleLabel = ui::label({}, 18, ui::Tone::Primary, contentWidget);
    m_titleLabel->setWordWrap(true);
    m_hintLabel = ui::label({}, 10, ui::Tone::Secondary, contentWidget);
    m_hintLabel->setWordWrap(true);
    mainLayout->addWidget(m_titleLabel);
    mainLayout->addWidget(m_hintLabel);

    auto* sourceActions = new ElaFlowLayout(0, 8, 6);
    sourceActions->setIsAnimation(false);
    m_addFilesBtn = new ElaPushButton(contentWidget);
    m_addFolderBtn = new ElaPushButton(contentWidget);
    sourceActions->addWidget(m_addFilesBtn);
    sourceActions->addWidget(m_addFolderBtn);
    mainLayout->addLayout(sourceActions);

    // Rule Tabs
    m_ruleTabs = new QTabWidget(contentWidget);
    m_ruleTabs->setObjectName("renameRules");
    ui::styleTabWidget(m_ruleTabs);

    // ----------------------------------------------------
    // Tab 1: Replace & Regex
    // ----------------------------------------------------
    auto* replaceTabWidget = new QWidget(m_ruleTabs);
    auto* replaceLayout = new QVBoxLayout(replaceTabWidget);
    replaceLayout->setContentsMargins(12, 12, 12, 12);
    replaceLayout->setSpacing(10);

    auto* replaceInputsLayout = new QGridLayout();
    replaceInputsLayout->setHorizontalSpacing(10);
    replaceInputsLayout->setVerticalSpacing(8);

    auto* findLabel = new QLabel(replaceTabWidget);
    findLabel->setObjectName("renameFindLabel");
    findLabel->setText(tr("Find:"));
    m_findEdit = new ElaLineEdit(replaceTabWidget);
    replaceInputsLayout->addWidget(findLabel, 0, 0);
    replaceInputsLayout->addWidget(m_findEdit, 0, 1);

    auto* replaceLabel = new QLabel(replaceTabWidget);
    replaceLabel->setObjectName("renameReplaceLabel");
    replaceLabel->setText(tr("Replace with:"));
    m_replaceEdit = new ElaLineEdit(replaceTabWidget);
    replaceInputsLayout->addWidget(replaceLabel, 1, 0);
    replaceInputsLayout->addWidget(m_replaceEdit, 1, 1);

    replaceLayout->addLayout(replaceInputsLayout);

    auto* replaceOptionsLayout = new ElaFlowLayout(0, 12, 8);
    replaceOptionsLayout->setIsAnimation(false);
    m_caseSensitiveCheck = new ElaCheckBox(tr("Case sensitive"), replaceTabWidget);
    m_regexCheck = new ElaCheckBox(tr("Use regular expression (supports $1, $2)"), replaceTabWidget);
    m_applyExtCheck = new ElaCheckBox(tr("Apply to extension"), replaceTabWidget);
    replaceOptionsLayout->addWidget(m_caseSensitiveCheck);
    replaceOptionsLayout->addWidget(m_regexCheck);
    replaceOptionsLayout->addWidget(m_applyExtCheck);
    replaceLayout->addLayout(replaceOptionsLayout);
    replaceLayout->addStretch();

    m_ruleTabs->addTab(replaceTabWidget, QString());

    // ----------------------------------------------------
    // Tab 2: Insert Prefix / Suffix
    // ----------------------------------------------------
    auto* insertTabWidget = new QWidget(m_ruleTabs);
    auto* insertLayout = new QGridLayout(insertTabWidget);
    insertLayout->setContentsMargins(12, 12, 12, 12);
    insertLayout->setHorizontalSpacing(10);
    insertLayout->setVerticalSpacing(8);

    auto* prefixLabel = new QLabel(insertTabWidget);
    prefixLabel->setObjectName("renamePrefixLabel");
    prefixLabel->setText(tr("Add Prefix:"));
    m_prefixEdit = new ElaLineEdit(insertTabWidget);
    insertLayout->addWidget(prefixLabel, 0, 0);
    insertLayout->addWidget(m_prefixEdit, 0, 1);

    auto* suffixLabel = new QLabel(insertTabWidget);
    suffixLabel->setObjectName("renameSuffixLabel");
    suffixLabel->setText(tr("Add Suffix:"));
    m_suffixEdit = new ElaLineEdit(insertTabWidget);
    insertLayout->addWidget(suffixLabel, 1, 0);
    insertLayout->addWidget(m_suffixEdit, 1, 1);
    insertLayout->setRowStretch(2, 1);

    m_ruleTabs->addTab(insertTabWidget, QString());

    // ----------------------------------------------------
    // Tab 3: Numbering
    // ----------------------------------------------------
    auto* numTabWidget = new QWidget(m_ruleTabs);
    auto* numLayout = ruleForm(numTabWidget);
    numLayout->setObjectName("renameNumForm");

    m_startSpinBox = new ElaSpinBox(numTabWidget);
    m_startSpinBox->setRange(0, 999999);
    m_startSpinBox->setValue(1);
    numLayout->addRow(tr("Start Number:"), m_startSpinBox);

    m_stepSpinBox = new ElaSpinBox(numTabWidget);
    m_stepSpinBox->setRange(1, 1000);
    m_stepSpinBox->setValue(1);
    numLayout->addRow(tr("Step:"), m_stepSpinBox);

    m_digitsSpinBox = new ElaSpinBox(numTabWidget);
    m_digitsSpinBox->setRange(1, 10);
    m_digitsSpinBox->setValue(3);
    numLayout->addRow(tr("Padding Digits:"), m_digitsSpinBox);

    m_numberPosCombo = new ElaComboBox(numTabWidget);
    m_numberPosCombo->addItems({tr("Prefix (e.g. 001_name)"), tr("Suffix (e.g. name_001)"), tr("Replace Name (e.g. 001)")});
    numLayout->addRow(tr("Position:"), m_numberPosCombo);

    m_numberSeparatorEdit = new ElaLineEdit(numTabWidget);
    m_numberSeparatorEdit->setText("_");
    numLayout->addRow(tr("Separator:"), m_numberSeparatorEdit);

    m_ruleTabs->addTab(numTabWidget, QString());

    // ----------------------------------------------------
    // Tab 4: Change Case
    // ----------------------------------------------------
    auto* caseTabWidget = new QWidget(m_ruleTabs);
    auto* caseLayout = ruleForm(caseTabWidget);
    caseLayout->setObjectName("renameCaseForm");

    m_caseTypeCombo = new ElaComboBox(caseTabWidget);
    m_caseTypeCombo->addItems({
        tr("lowercase (e.g. hello world)"),
        tr("UPPERCASE (e.g. HELLO WORLD)"),
        tr("Title Case (e.g. Hello World)"),
        tr("camelCase (e.g. helloWorld)"),
        tr("snake_case (e.g. hello_world)"),
        tr("kebab-case (e.g. hello-world)")
    });
    caseLayout->addRow(tr("Format:"), m_caseTypeCombo);

    m_caseScopeCombo = new ElaComboBox(caseTabWidget);
    m_caseScopeCombo->addItems({
        tr("File Name Only (preserve extension)"),
        tr("Extension Only"),
        tr("Full Name (including extension)")
    });
    caseLayout->addRow(tr("Scope:"), m_caseScopeCombo);

    m_ruleTabs->addTab(caseTabWidget, QString());

    mainLayout->addWidget(m_ruleTabs);

    auto* previewActions = new ElaFlowLayout(0, 8, 6);
    previewActions->setIsAnimation(false);
    m_clearBtn = new ElaPushButton(contentWidget);
    m_removeSelectedBtn = new ElaPushButton(contentWidget);
    m_moveUpBtn = new ElaPushButton(contentWidget);
    m_moveDownBtn = new ElaPushButton(contentWidget);

    previewActions->addWidget(m_removeSelectedBtn);
    previewActions->addWidget(m_moveUpBtn);
    previewActions->addWidget(m_moveDownBtn);
    previewActions->addWidget(m_clearBtn);
    mainLayout->addLayout(previewActions);

    // ----------------------------------------------------
    // Preview Table
    // ----------------------------------------------------
    m_previewTable = new QTableWidget(contentWidget);
    m_previewTable->setObjectName("renamePreview");
    m_previewTable->setColumnCount(6);
    ui::styleTableWidget(m_previewTable);
    m_previewTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_previewTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_previewTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_previewTable->horizontalHeader()->setStretchLastSection(false);
    m_previewTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_previewTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    m_previewTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    m_previewTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    m_previewTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_previewTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_previewTable->setColumnWidth(1, 120);
    m_previewTable->setColumnWidth(2, 120);
    m_previewTable->setColumnWidth(3, 98);
    m_previewTable->setTextElideMode(Qt::ElideMiddle);
    m_previewTable->setMinimumHeight(180);

    mainLayout->addWidget(m_previewTable, 1);

    auto* footer = new QFrame(this);
    ui::styleCard(footer);
    auto* footerLayout = new QVBoxLayout(footer);
    footerLayout->setContentsMargins(16, 8, 16, 8);
    footerLayout->setSpacing(6);
    m_statusSummaryLabel = ui::label({}, 9, ui::Tone::Secondary, footer);
    footerLayout->addWidget(m_statusSummaryLabel);
    m_progressBar = new ui::FunProgressBar(footer);
    m_progressBar->setObjectName(QStringLiteral("renameProgress"));
    m_progressBar->setRange(0, 0);
    m_progressBar->hide();
    footerLayout->addWidget(m_progressBar);
    auto* commitActions = new ElaFlowLayout(0, 8, 6);
    commitActions->setIsAnimation(false);
    m_executeBtn = new ElaPushButton(footer);
    m_executeBtn->setObjectName("renameExecute");
    ui::primaryButton(m_executeBtn);
    m_executeBtn->setEnabled(false);
    m_cancelBtn = new ElaPushButton(footer);
    m_cancelBtn->setObjectName("renameCancel");
    m_cancelBtn->setEnabled(false);
    m_cancelBtn->setVisible(false);
    m_undoBtn = new ElaPushButton(footer);
    m_undoBtn->setEnabled(false);
    commitActions->addWidget(m_executeBtn);
    commitActions->addWidget(m_cancelBtn);
    commitActions->addWidget(m_undoBtn);
    footerLayout->addLayout(commitActions);
    outerLayout->addWidget(footer);

    // ----------------------------------------------------
    // Signal Connections
    // ----------------------------------------------------
    connect(m_ruleTabs, &QTabWidget::currentChanged, this, &RenamePage::onRuleChanged);
    connect(m_previewTable->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &RenamePage::updateFileActions);

    connect(m_findEdit, &ElaLineEdit::textChanged, this, &RenamePage::onRuleChanged);
    connect(m_replaceEdit, &ElaLineEdit::textChanged, this, &RenamePage::onRuleChanged);
    connect(m_caseSensitiveCheck, &ElaCheckBox::toggled, this, &RenamePage::onRuleChanged);
    connect(m_regexCheck, &ElaCheckBox::toggled, this, &RenamePage::onRuleChanged);
    connect(m_applyExtCheck, &ElaCheckBox::toggled, this, &RenamePage::onRuleChanged);

    connect(m_prefixEdit, &ElaLineEdit::textChanged, this, &RenamePage::onRuleChanged);
    connect(m_suffixEdit, &ElaLineEdit::textChanged, this, &RenamePage::onRuleChanged);

    connect(m_startSpinBox, QOverload<int>::of(&ElaSpinBox::valueChanged), this, &RenamePage::onRuleChanged);
    connect(m_stepSpinBox, QOverload<int>::of(&ElaSpinBox::valueChanged), this, &RenamePage::onRuleChanged);
    connect(m_digitsSpinBox, QOverload<int>::of(&ElaSpinBox::valueChanged), this, &RenamePage::onRuleChanged);
    connect(m_numberPosCombo, &ElaComboBox::currentIndexChanged, this, &RenamePage::onRuleChanged);
    connect(m_numberSeparatorEdit, &ElaLineEdit::textChanged, this, &RenamePage::onRuleChanged);

    connect(m_caseTypeCombo, &ElaComboBox::currentIndexChanged, this, &RenamePage::onRuleChanged);
    connect(m_caseScopeCombo, &ElaComboBox::currentIndexChanged, this, &RenamePage::onRuleChanged);

    connect(m_addFilesBtn, &ElaPushButton::clicked, this, &RenamePage::onAddFilesClicked);
    connect(m_addFolderBtn, &ElaPushButton::clicked, this, &RenamePage::onAddFolderClicked);
    connect(m_clearBtn, &ElaPushButton::clicked, this, &RenamePage::onClearClicked);
    connect(m_removeSelectedBtn, &ElaPushButton::clicked, this, &RenamePage::onRemoveSelectedClicked);
    connect(m_moveUpBtn, &ElaPushButton::clicked, this, &RenamePage::onMoveUpClicked);
    connect(m_moveDownBtn, &ElaPushButton::clicked, this, &RenamePage::onMoveDownClicked);

    connect(m_executeBtn, &ElaPushButton::clicked, this, &RenamePage::onExecuteClicked);
    connect(m_cancelBtn, &ElaPushButton::clicked, this, &RenamePage::onCancelClicked);
    connect(m_undoBtn, &ElaPushButton::clicked, this, &RenamePage::onUndoClicked);
}

void RenamePage::retranslateUi() {
    m_titleLabel->setText(tr("Batch Rename"));
    m_hintLabel->setText(tr("Replace text, add numbering, or change case. Preview the new names before applying."));

    m_ruleTabs->setTabText(0, ui::tabText(tr("Replace & Regex")));
    m_ruleTabs->setTabText(1, tr("Insert"));
    m_ruleTabs->setTabText(2, tr("Numbering"));
    m_ruleTabs->setTabText(3, tr("Change Case"));

    m_findEdit->setPlaceholderText(tr("Text to find or regex pattern..."));
    m_replaceEdit->setPlaceholderText(tr("Replacement text (supports $1, $2 for regex groups)..."));
    if (auto* l = findChild<QLabel*>("renameFindLabel")) l->setText(tr("Find:"));
    if (auto* l = findChild<QLabel*>("renameReplaceLabel")) l->setText(tr("Replace with:"));
    m_caseSensitiveCheck->setText(tr("Case sensitive"));
    m_regexCheck->setText(tr("Use regular expression (supports $1, $2)"));
    m_applyExtCheck->setText(tr("Apply to extension"));

    if (auto* l = findChild<QLabel*>("renamePrefixLabel")) l->setText(tr("Add Prefix:"));
    if (auto* l = findChild<QLabel*>("renameSuffixLabel")) l->setText(tr("Add Suffix:"));
    m_prefixEdit->setPlaceholderText(tr("Prefix to prepend..."));
    m_suffixEdit->setPlaceholderText(tr("Suffix to append before extension..."));

    if (auto* numForm = findChild<QFormLayout*>("renameNumForm")) {
        setFormLabelText(numForm, m_startSpinBox, tr("Start Number:"));
        setFormLabelText(numForm, m_stepSpinBox, tr("Step:"));
        setFormLabelText(numForm, m_digitsSpinBox, tr("Padding Digits:"));
        setFormLabelText(numForm, m_numberPosCombo, tr("Position:"));
        setFormLabelText(numForm, m_numberSeparatorEdit, tr("Separator:"));
    }
    if (m_numberPosCombo) {
        const QSignalBlocker blocker(m_numberPosCombo);
        const int idx = m_numberPosCombo->currentIndex();
        m_numberPosCombo->setItemText(0, tr("Prefix (e.g. 001_name)"));
        m_numberPosCombo->setItemText(1, tr("Suffix (e.g. name_001)"));
        m_numberPosCombo->setItemText(2, tr("Replace Name (e.g. 001)"));
        if (idx >= 0) m_numberPosCombo->setCurrentIndex(idx);
    }

    if (auto* caseForm = findChild<QFormLayout*>("renameCaseForm")) {
        setFormLabelText(caseForm, m_caseTypeCombo, tr("Format:"));
        setFormLabelText(caseForm, m_caseScopeCombo, tr("Scope:"));
    }
    if (m_caseTypeCombo) {
        const QSignalBlocker blocker(m_caseTypeCombo);
        const int idx = m_caseTypeCombo->currentIndex();
        m_caseTypeCombo->setItemText(0, tr("lowercase (e.g. hello world)"));
        m_caseTypeCombo->setItemText(1, tr("UPPERCASE (e.g. HELLO WORLD)"));
        m_caseTypeCombo->setItemText(2, tr("Title Case (e.g. Hello World)"));
        m_caseTypeCombo->setItemText(3, tr("camelCase (e.g. helloWorld)"));
        m_caseTypeCombo->setItemText(4, tr("snake_case (e.g. hello_world)"));
        m_caseTypeCombo->setItemText(5, tr("kebab-case (e.g. hello-world)"));
        if (idx >= 0) m_caseTypeCombo->setCurrentIndex(idx);
    }
    if (m_caseScopeCombo) {
        const QSignalBlocker blocker(m_caseScopeCombo);
        const int idx = m_caseScopeCombo->currentIndex();
        m_caseScopeCombo->setItemText(0, tr("File Name Only (preserve extension)"));
        m_caseScopeCombo->setItemText(1, tr("Extension Only"));
        m_caseScopeCombo->setItemText(2, tr("Full Name (including extension)"));
        if (idx >= 0) m_caseScopeCombo->setCurrentIndex(idx);
    }

    m_addFilesBtn->setText(tr("Add Files..."));
    m_addFolderBtn->setText(tr("Add Folder..."));
    m_removeSelectedBtn->setText(tr("Remove Selected"));
    m_moveUpBtn->setText(tr("Move Up"));
    m_moveDownBtn->setText(tr("Move Down"));
    m_clearBtn->setText(tr("Clear All"));

    m_executeBtn->setText(tr("Rename All"));
    m_cancelBtn->setText(tr("Cancel"));
    m_undoBtn->setText(tr("Undo Rename"));

    QStringList headers = {
        tr("#"),
        tr("Original Name"),
        tr("➔ New Name"),
        tr("Status"),
        tr("Directory"),
        tr("Size")
    };
    m_previewTable->setHorizontalHeaderLabels(headers);

    refreshPreview();
}

void RenamePage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
}

RenameRule RenamePage::currentRule() const {
    RenameRule rule;
    const int currentTab = m_ruleTabs->currentIndex();

    if (currentTab == 0) {
        rule.mode = m_regexCheck->isChecked() ? RenameMode::Regex : RenameMode::Replace;
        rule.findText = m_findEdit->text();
        rule.replaceText = m_replaceEdit->text();
        rule.caseSensitive = m_caseSensitiveCheck->isChecked();
        rule.isRegex = m_regexCheck->isChecked();
        rule.applyToExtension = m_applyExtCheck->isChecked();
    } else if (currentTab == 1) {
        rule.mode = RenameMode::Insert;
        rule.prefix = m_prefixEdit->text();
        rule.suffix = m_suffixEdit->text();
    } else if (currentTab == 2) {
        rule.mode = RenameMode::Numbering;
        rule.startNumber = m_startSpinBox->value();
        rule.step = m_stepSpinBox->value();
        rule.paddingDigits = m_digitsSpinBox->value();
        rule.numberPosition = static_cast<NumberPosition>(m_numberPosCombo->currentIndex());
        rule.separator = m_numberSeparatorEdit->text();
    } else if (currentTab == 3) {
        rule.mode = RenameMode::ChangeCase;
        rule.caseTransform = static_cast<CaseTransformType>(m_caseTypeCombo->currentIndex());
        rule.caseScope = static_cast<CaseScope>(m_caseScopeCombo->currentIndex());
    }

    return rule;
}

void RenamePage::onRuleChanged() {
    refreshPreview();
}

void RenamePage::onAddFilesClicked() {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Select Files to Rename"), {}, tr("All Files (*.*)"));
    if (!files.isEmpty()) {
        addFilesToList(files);
    }
}

void RenamePage::onAddFolderClicked() {
    if (m_busy) return;
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Folder to Add"), {}, QFileDialog::ShowDirsOnly);
    if (!dir.isEmpty()) {
        startDirectoryScan({dir});
    }
}

void RenamePage::startDirectoryScan(const QStringList& dirs, const QStringList& directFiles) {
    if (m_busy || !m_scanWatcher) return;
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    const auto token = m_cancelToken;
    setBusy(true, tr("Scanning folder..."));
    m_scanWatcher->setFuture(QtConcurrent::run([dirs, directFiles, token]() {
        QStringList found = directFiles;
        for (const auto& dir : dirs) {
            if (found.size() >= kMaxCollectedFiles || token->load(std::memory_order_relaxed)) {
                break;
            }
            collectFilesFromDirectory(dir, found, kMaxCollectedFiles, token.get());
        }
        return found;
    }));
}

void RenamePage::setBusy(bool busy, const QString& statusText) {
    m_busy = busy;
    m_addFilesBtn->setEnabled(!busy);
    m_addFolderBtn->setEnabled(!busy);
    m_ruleTabs->setEnabled(!busy);
    if (m_cancelBtn) {
        m_cancelBtn->setVisible(busy);
        m_cancelBtn->setEnabled(busy);
    }
    if (busy) {
        m_executeBtn->setEnabled(false);
        m_undoBtn->setEnabled(false);
        m_removeSelectedBtn->setEnabled(false);
        m_moveUpBtn->setEnabled(false);
        m_moveDownBtn->setEnabled(false);
        m_clearBtn->setEnabled(false);
        if (!statusText.isEmpty()) {
            m_statusSummaryLabel->setText(statusText);
            ui::setTone(m_statusSummaryLabel, ui::Tone::Secondary);
        }
    } else {
        m_undoBtn->setEnabled(!m_lastHistory.isEmpty());
        updateFileActions();
    }
    if (m_progressBar) m_progressBar->setVisible(busy);
}

void RenamePage::onCancelClicked() {
    if (m_cancelToken) {
        m_cancelToken->store(true, std::memory_order_relaxed);
    }
    if (m_cancelBtn) {
        m_cancelBtn->setEnabled(false);
    }
    m_statusSummaryLabel->setText(tr("Cancelling..."));
    ui::setTone(m_statusSummaryLabel, ui::Tone::Secondary);
}

void RenamePage::addFilesToList(const QStringList& paths) {
    QSet<QString> seen;
    seen.reserve(m_filePaths.size() + paths.size());
    for (QString& existing : m_filePaths) {
        existing = normalizeRenamePath(existing);
        seen.insert(renamePathKey(existing));
    }

    for (const auto& path : paths) {
        const QString clean = normalizeRenamePath(path);
        const QString key = renamePathKey(clean);
        if (!seen.contains(key)) {
            seen.insert(key);
            m_filePaths.append(clean);
        }
    }
    refreshPreview();
}

void RenamePage::onClearClicked() {
    m_filePaths.clear();
    m_previewItems.clear();
    updateTableDisplay();
}

void RenamePage::onRemoveSelectedClicked() {
    auto selectedItems = m_previewTable->selectionModel()->selectedRows();
    if (selectedItems.isEmpty()) return;

    // Remove in descending index order
    QList<int> rows;
    for (const auto& index : selectedItems) {
        rows.append(index.row());
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());

    for (int row : rows) {
        if (row >= 0 && row < m_filePaths.size()) {
            m_filePaths.removeAt(row);
        }
    }
    refreshPreview();
}

void RenamePage::onMoveUpClicked() {
    auto selectedItems = m_previewTable->selectionModel()->selectedRows();
    if (selectedItems.size() != 1) return;

    int row = selectedItems.first().row();
    if (row > 0 && row < m_filePaths.size()) {
        m_filePaths.swapItemsAt(row, row - 1);
        refreshPreview();
        m_previewTable->selectRow(row - 1);
    }
}

void RenamePage::onMoveDownClicked() {
    auto selectedItems = m_previewTable->selectionModel()->selectedRows();
    if (selectedItems.size() != 1) return;

    int row = selectedItems.first().row();
    if (row >= 0 && row < m_filePaths.size() - 1) {
        m_filePaths.swapItemsAt(row, row + 1);
        refreshPreview();
        m_previewTable->selectRow(row + 1);
    }
}

void RenamePage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void RenamePage::dropEvent(QDropEvent* event) {
    if (m_busy) return;
    const auto urls = event->mimeData()->urls();
    QStringList directFiles;
    QStringList dirs;
    for (const auto& url : urls) {
        if (directFiles.size() >= kMaxCollectedFiles) {
            break;
        }
        if (url.isLocalFile()) {
            const QString localPath = url.toLocalFile();
            const QFileInfo fi(localPath);
            if (fi.isSymLink() || fi.isJunction()) {
                continue;
            }
            if (fi.isDir()) {
                dirs.append(localPath);
            } else if (fi.isFile()) {
                directFiles.append(fi.absoluteFilePath());
            }
        }
    }
    if (!dirs.isEmpty()) {
        startDirectoryScan(dirs, directFiles);
        event->acceptProposedAction();
    } else if (!directFiles.isEmpty()) {
        addFilesToList(directFiles);
        event->acceptProposedAction();
    }
}

void RenamePage::refreshPreview() {
    if (m_filePaths.isEmpty()) {
        m_previewItems.clear();
        updateTableDisplay();
        return;
    }

    const RenameRule rule = currentRule();
    m_previewItems = RenameEngine::generatePreview(m_filePaths, rule);
    updateTableDisplay();
}

void RenamePage::updateTableDisplay() {
    m_previewTable->setRowCount(m_previewItems.size());

    int conflictCount = 0;
    int invalidCount = 0;
    int readyCount = 0;

    for (int i = 0; i < m_previewItems.size(); ++i) {
        const auto& item = m_previewItems.at(i);

        auto* numItem = new QTableWidgetItem(QString::number(i + 1));
        numItem->setTextAlignment(Qt::AlignCenter);
        m_previewTable->setItem(i, 0, numItem);

        auto* origItem = new QTableWidgetItem(item.originalName);
        origItem->setToolTip(QDir::toNativeSeparators(item.originalPath));
        m_previewTable->setItem(i, 1, origItem);

        auto* newItem = new QTableWidgetItem(item.newName);
        newItem->setToolTip(item.newName);
        m_previewTable->setItem(i, 2, newItem);

        auto* statusItem = new QTableWidgetItem();
        if (item.status == RenameItemStatus::Conflict) {
            statusItem->setText(tr("Conflict: %1").arg(item.statusMessage));
            conflictCount++;
        } else if (item.status == RenameItemStatus::InvalidChars) {
            statusItem->setText(tr("Invalid Name: %1").arg(item.statusMessage));
            invalidCount++;
        } else if (item.status == RenameItemStatus::Success) {
            statusItem->setText(tr("Success"));
        } else if (item.status == RenameItemStatus::Reverted) {
            statusItem->setText(tr("Reverted"));
        } else if (item.status == RenameItemStatus::Error) {
            statusItem->setText(tr("Error: %1").arg(item.statusMessage));
            invalidCount++;
        } else {
            statusItem->setText(tr("Ready"));
            readyCount++;
        }
        applyStatusForeground(statusItem, item.status);
        statusItem->setToolTip(statusItem->text());
        m_previewTable->setItem(i, 3, statusItem);

        auto* dirItem = new QTableWidgetItem(QDir::toNativeSeparators(item.originalDir));
        dirItem->setToolTip(dirItem->text());
        m_previewTable->setItem(i, 4, dirItem);

        auto* sizeItem = new QTableWidgetItem(formatBytes(item.fileSizeBytes));
        sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_previewTable->setItem(i, 5, sizeItem);
    }

    // Enable execution only if there are items and no conflicts/invalid chars
    const bool canExecute = !m_previewItems.isEmpty() && conflictCount == 0 && invalidCount == 0;
    m_executeBtn->setEnabled(canExecute);
    updateFileActions();

    if (m_previewItems.isEmpty()) {
        m_statusSummaryLabel->setText(tr("No files added. Click 'Add Files' or drag and drop files/folders here."));
        ui::setTone(m_statusSummaryLabel, ui::Tone::Secondary);
    } else if (conflictCount > 0 || invalidCount > 0) {
        m_statusSummaryLabel->setText(tr("Warning: Found %1 conflict(s) and %2 invalid file name(s). Please resolve before renaming.")
                                          .arg(conflictCount)
                                          .arg(invalidCount));
        ui::setTone(m_statusSummaryLabel, ui::Tone::Danger);
    } else {
        m_statusSummaryLabel->setText(tr("%1 file(s) ready to rename. No conflicts detected.")
                                          .arg(m_previewItems.size()));
        ui::setTone(m_statusSummaryLabel, ui::Tone::Success);
    }
}

void RenamePage::refreshTableColors() {
    for (int i = 0; i < m_previewItems.size() && i < m_previewTable->rowCount(); ++i) {
        applyStatusForeground(m_previewTable->item(i, 3), m_previewItems.at(i).status);
    }
}

void RenamePage::updateFileActions() {
    if (m_busy) {
        m_removeSelectedBtn->setEnabled(false);
        m_moveUpBtn->setEnabled(false);
        m_moveDownBtn->setEnabled(false);
        m_clearBtn->setEnabled(false);
        return;
    }
    const auto rows = m_previewTable->selectionModel()->selectedRows();
    const int row = rows.size() == 1 ? rows.first().row() : -1;
    m_removeSelectedBtn->setEnabled(!rows.isEmpty());
    m_moveUpBtn->setEnabled(row > 0);
    m_moveDownBtn->setEnabled(row >= 0 && row + 1 < m_previewTable->rowCount());
    m_clearBtn->setEnabled(m_previewTable->rowCount() > 0);
}

void RenamePage::onExecuteClicked() {
    if (m_busy || m_previewItems.isEmpty() || !m_execWatcher) return;

    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    const auto token = m_cancelToken;
    QList<FileRenameItem> itemsCopy = m_previewItems;
    setBusy(true, tr("Renaming %1 file(s)...").arg(itemsCopy.size()));
    m_execWatcher->setFuture(QtConcurrent::run([itemsCopy, token]() mutable {
        ExecutionOutcome outcome;
        outcome.items = std::move(itemsCopy);
        outcome.result = RenameEngine::execute(outcome.items, token.get());
        outcome.cancelled = token->load(std::memory_order_relaxed);
        return outcome;
    }));
}

void RenamePage::onUndoClicked() {
    if (m_lastHistory.isEmpty()) return;

    auto result = RenameEngine::rollback(m_lastHistory);
    QHash<QString, QString> paths;
    for (qsizetype i = 0; i < m_lastHistory.size(); ++i) {
        paths.insert(m_lastHistory[i].newPath, result.currentPaths[i]);
    }
    for (auto& path : m_filePaths) {
        path = paths.value(path, path);
    }
    m_lastHistory = std::move(result.pending);
    m_undoBtn->setEnabled(!m_lastHistory.isEmpty());
    refreshPreview();
    if (m_lastHistory.isEmpty()) {
        m_statusSummaryLabel->setText(tr("Rollback completed! Restored %1 file(s) to original names.").arg(result.restoredCount));
        ui::setTone(m_statusSummaryLabel, ui::Tone::Success);
    } else {
        m_statusSummaryLabel->setText(tr("Could not restore %1 file(s). Check the original and current paths, then retry undo.")
                                          .arg(m_lastHistory.size()));
        ui::setTone(m_statusSummaryLabel, ui::Tone::Danger);
    }
}

} // namespace batch_rename
