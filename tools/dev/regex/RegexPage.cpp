#include "RegexPage.h"
#include "RegexEngine.h"
#include "UiTheme.h"

#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaCheckBox.h>
#include <ElaComboBox.h>
#include <ElaSpinBox.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>

namespace regex_tool {

RegexPage::RegexPage(QWidget* parent) : ToolPage(parent)
{
    setObjectName("regexPage");

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    ui::styleToolScrollArea(scroll);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(20, 20, 20, 20);
    contentLayout->setSpacing(16);

    // Title and Description
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_description = ui::label({}, 10, ui::Tone::Secondary, content);
    m_description->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_description);

    // Tab widget
    m_tabWidget = new QTabWidget(content);
    m_tabWidget->setObjectName("regexModes");
    ui::styleTabWidget(m_tabWidget);
    contentLayout->addWidget(m_tabWidget, 1);

    setupTesterTab();
    setupBlockBuilderTab();
    setupWizardTab();
    setupExplainerTab();

    retranslateUi();

    m_testDebounceTimer.setSingleShot(true);
    m_testDebounceTimer.setInterval(120);
    connect(&m_testDebounceTimer, &QTimer::timeout, this, &RegexPage::startTestNow);
    connect(&m_testWatcher, &QFutureWatcher<TestRunResult>::finished, this, [this]() {
        const TestRunResult runResult = m_testWatcher.result();
        if (runResult.revision != m_testRevision) {
            return;
        }
        applyTestResult(runResult.result);
    });

    // Default sample pattern and text
    {
        const QSignalBlocker b1(m_patternEdit);
        const QSignalBlocker b2(m_testText);
        const QSignalBlocker b3(m_replaceEdit);
        m_patternEdit->setText("\\b(?<area>\\d{3,4})-(?<num>\\d{7,8})\\b");
        m_testText->setPlainText("Office Beijing: 010-88888888\nService line: 021-12345678\nMobile (should not match): 13800138000");
        m_replaceEdit->setText("[$1] $2");
    }
    startTestNow();
    ui::onThemeChanged(this, [this] {
        if (!m_hasResult || !m_lastResult.isValid) return;
        const auto pal = ui::activePalette();
        QColor matchBg = pal.primary;
        matchBg.setAlpha(pal.surfaceBg.lightness() < 128 ? 80 : 52);
        const int highlightCount = static_cast<int>(std::min<qsizetype>(m_lastMatches.size(), 500));
        QList<QTextEdit::ExtraSelection> extraSelections;
        extraSelections.reserve(highlightCount);
        for (int i = 0; i < highlightCount; ++i) {
            const auto& m = m_lastMatches[i];
            QTextEdit::ExtraSelection sel;
            sel.cursor = m_testText->textCursor();
            sel.cursor.setPosition(m.start);
            sel.cursor.setPosition(m.start + m.length, QTextCursor::KeepAnchor);
            sel.format.setBackground(matchBg);
            extraSelections.append(sel);
        }
        m_testText->setExtraSelections(extraSelections);
    });
}

RegexPage::~RegexPage()
{
    m_testDebounceTimer.stop();
    ++m_testRevision;
    if (m_generation) {
        m_generation->store(m_testRevision, std::memory_order_relaxed);
    }
    m_testWatcher.disconnect(this);
    if (m_testWatcher.isRunning()) {
        m_testWatcher.waitForFinished();
    }
}

void RegexPage::setupTesterTab()
{
    auto* tab = new QWidget(m_tabWidget);
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    m_patternLabel = ui::label({}, 10, ui::Tone::Secondary, tab);
    layout->addWidget(m_patternLabel);

    auto* patternRow = new QHBoxLayout;
    patternRow->setSpacing(8);

    m_patternEdit = new ElaLineEdit(tab);
    m_patternEdit->setFont(ui::monoFont(10));
    patternRow->addWidget(m_patternEdit, 1);

    m_copyPatternBtn = new ElaPushButton(tab);
    m_copyPatternBtn->setCursor(Qt::PointingHandCursor);
    patternRow->addWidget(m_copyPatternBtn);
    layout->addLayout(patternRow);

    // Flags flow
    auto* flagsRow = new ElaFlowLayout(0, 12, 8);
    flagsRow->setIsAnimation(false);
    m_chkCaseInsensitive = new ElaCheckBox(tab);
    flagsRow->addWidget(m_chkCaseInsensitive);

    m_chkMultiline = new ElaCheckBox(tab);
    flagsRow->addWidget(m_chkMultiline);

    m_chkDotAll = new ElaCheckBox(tab);
    flagsRow->addWidget(m_chkDotAll);

    layout->addLayout(flagsRow);

    m_statusLabel = ui::label({}, 9, ui::Tone::Secondary, tab);
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    // Test text area
    m_testTextLabel = ui::label({}, 10, ui::Tone::Secondary, tab);
    layout->addWidget(m_testTextLabel);

    m_testText = new ElaPlainTextEdit(tab);
    m_testText->setFont(ui::monoFont(10));
    m_testText->setMinimumHeight(100);
    layout->addWidget(m_testText);

    // Replacement row
    m_replaceLabel = ui::label({}, 10, ui::Tone::Secondary, tab);
    layout->addWidget(m_replaceLabel);

    m_replaceEdit = new ElaLineEdit(tab);
    m_replaceEdit->setFont(ui::monoFont(10));
    layout->addWidget(m_replaceEdit);

    m_replacedText = new ElaPlainTextEdit(tab);
    m_replacedText->setReadOnly(true);
    m_replacedText->setFont(ui::monoFont(10));
    m_replacedText->setMinimumHeight(60);
    layout->addWidget(m_replacedText);

    m_copyReplacedBtn = new ElaPushButton(tab);
    m_copyReplacedBtn->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_copyReplacedBtn, 0, Qt::AlignLeft);

    // Matches header & buttons
    auto* matchHeaderRow = new ElaFlowLayout(0, 8, 6);
    matchHeaderRow->setIsAnimation(false);
    m_matchesHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, tab);
    matchHeaderRow->addWidget(m_matchesHeaderLabel);

    m_copyMatchesBtn = new ElaPushButton(tab);
    m_copyMatchesBtn->setCursor(Qt::PointingHandCursor);
    matchHeaderRow->addWidget(m_copyMatchesBtn);

    m_clearTestBtn = new ElaPushButton(tab);
    m_clearTestBtn->setCursor(Qt::PointingHandCursor);
    matchHeaderRow->addWidget(m_clearTestBtn);
    layout->addLayout(matchHeaderRow);

    m_matchesTable = new QTableWidget(0, 4, tab);
    ui::styleTableWidget(m_matchesTable);
    m_matchesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_matchesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_matchesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_matchesTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_matchesTable->setMinimumHeight(160);
    layout->addWidget(m_matchesTable);

    connect(m_patternEdit, &ElaLineEdit::textChanged, this, &RegexPage::onRunTest);
    connect(m_testText, &ElaPlainTextEdit::textChanged, this, &RegexPage::onRunTest);
    connect(m_replaceEdit, &ElaLineEdit::textChanged, this, &RegexPage::onRunTest);
    connect(m_chkCaseInsensitive, &ElaCheckBox::toggled, this, &RegexPage::onRunTest);
    connect(m_chkMultiline, &ElaCheckBox::toggled, this, &RegexPage::onRunTest);
    connect(m_chkDotAll, &ElaCheckBox::toggled, this, &RegexPage::onRunTest);

    connect(m_copyPatternBtn, &ElaPushButton::clicked, this, &RegexPage::onCopyPattern);
    connect(m_copyMatchesBtn, &ElaPushButton::clicked, this, &RegexPage::onCopyMatches);
    connect(m_copyReplacedBtn, &ElaPushButton::clicked, this, &RegexPage::onCopyReplaced);
    connect(m_clearTestBtn, &ElaPushButton::clicked, this, &RegexPage::onClearTest);

    m_tabWidget->addTab(tab, QString());
}

void RegexPage::setupBlockBuilderTab()
{
    auto* tab = new QWidget(m_tabWidget);
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    // Add block controls
    auto* form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);

    m_blockTypeLabel = ui::label({}, 9, ui::Tone::Secondary, tab);
    m_blockTypeCombo = new ElaComboBox(tab);
    m_blockTypeLabel->setBuddy(m_blockTypeCombo);

    m_blockCustomEdit = new ElaLineEdit(tab);
    m_blockCustomEdit->hide();

    connect(m_blockTypeCombo, &ElaComboBox::currentIndexChanged, this, [this](int index) {
        m_blockCustomEdit->setVisible(index == 6);
    });

    form->addRow(m_blockTypeLabel, m_blockTypeCombo);
    form->addRow(m_blockCustomEdit);

    m_quantifierLabel = ui::label({}, 9, ui::Tone::Secondary, tab);
    m_quantifierCombo = new ElaComboBox(tab);
    m_quantifierLabel->setBuddy(m_quantifierCombo);
    form->addRow(m_quantifierLabel, m_quantifierCombo);
    layout->addLayout(form);

    m_minCountSpin = new ElaSpinBox(tab);
    m_minCountSpin->setRange(1, 100);
    m_minCountSpin->setValue(1);
    m_minCountSpin->setEnabled(false);

    m_maxCountSpin = new ElaSpinBox(tab);
    m_maxCountSpin->setRange(1, 100);
    m_maxCountSpin->setValue(3);
    m_maxCountSpin->setEnabled(false);

    auto* countRow = new QWidget(tab);
    auto* countLayout = new QHBoxLayout(countRow);
    countLayout->setContentsMargins(0, 0, 0, 0);
    auto* rangeSeparator = new QLabel(QStringLiteral("–"), countRow);
    countLayout->addWidget(m_minCountSpin);
    countLayout->addWidget(rangeSeparator);
    countLayout->addWidget(m_maxCountSpin);
    countLayout->addStretch();
    countRow->hide();
    layout->addWidget(countRow);
    connect(m_quantifierCombo, &ElaComboBox::currentIndexChanged, this, [this, countRow, rangeSeparator](int index) {
        m_minCountSpin->setEnabled(index == 4 || index == 5);
        m_maxCountSpin->setEnabled(index == 5);
        m_maxCountSpin->setVisible(index == 5);
        rangeSeparator->setVisible(index == 5);
        countRow->setVisible(index == 4 || index == 5);
    });
    connect(m_minCountSpin, QOverload<int>::of(&ElaSpinBox::valueChanged), this, [this](int val) {
        if (m_maxCountSpin->value() < val) {
            m_maxCountSpin->setValue(val);
        }
    });
    connect(m_maxCountSpin, QOverload<int>::of(&ElaSpinBox::valueChanged), this, [this](int val) {
        if (m_minCountSpin->value() > val) {
            m_minCountSpin->setValue(val);
        }
    });

    auto* addActions = new ElaFlowLayout(0, 8, 6);
    addActions->setIsAnimation(false);
    m_chkGroup = new ElaCheckBox(tab);
    addActions->addWidget(m_chkGroup);

    m_addBlockBtn = new ElaPushButton(tab);
    m_addBlockBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_addBlockBtn);
    connect(m_addBlockBtn, &ElaPushButton::clicked, this, &RegexPage::onAddBlock);
    addActions->addWidget(m_addBlockBtn);
    layout->addLayout(addActions);

    // Block list widget
    m_blockListWidget = new QListWidget(tab);
    m_blockListWidget->setMinimumHeight(140);
    layout->addWidget(m_blockListWidget);

    auto* blockActionsRow = new ElaFlowLayout(0, 8, 8);
    blockActionsRow->setIsAnimation(false);
    m_moveUpBlockBtn = new ElaPushButton(tab);
    m_moveUpBlockBtn->setCursor(Qt::PointingHandCursor);
    connect(m_moveUpBlockBtn, &ElaPushButton::clicked, this, &RegexPage::onMoveBlockUp);
    blockActionsRow->addWidget(m_moveUpBlockBtn);

    m_moveDownBlockBtn = new ElaPushButton(tab);
    m_moveDownBlockBtn->setCursor(Qt::PointingHandCursor);
    connect(m_moveDownBlockBtn, &ElaPushButton::clicked, this, &RegexPage::onMoveBlockDown);
    blockActionsRow->addWidget(m_moveDownBlockBtn);

    m_removeBlockBtn = new ElaPushButton(tab);
    m_removeBlockBtn->setCursor(Qt::PointingHandCursor);
    connect(m_removeBlockBtn, &ElaPushButton::clicked, this, &RegexPage::onRemoveSelectedBlock);
    blockActionsRow->addWidget(m_removeBlockBtn);

    m_clearBlocksBtn = new ElaPushButton(tab);
    m_clearBlocksBtn->setCursor(Qt::PointingHandCursor);
    connect(m_clearBlocksBtn, &ElaPushButton::clicked, this, &RegexPage::onClearBlocks);
    blockActionsRow->addWidget(m_clearBlocksBtn);

    m_chkStartOfLine = new ElaCheckBox(tab);
    connect(m_chkStartOfLine, &ElaCheckBox::toggled, this, &RegexPage::updateBlockPreview);
    blockActionsRow->addWidget(m_chkStartOfLine);

    m_chkEndOfLine = new ElaCheckBox(tab);
    connect(m_chkEndOfLine, &ElaCheckBox::toggled, this, &RegexPage::updateBlockPreview);
    blockActionsRow->addWidget(m_chkEndOfLine);

    layout->addLayout(blockActionsRow);

    // Block result row
    m_blockResultLabel = ui::label({}, 10, ui::Tone::Secondary, tab);
    layout->addWidget(m_blockResultLabel);

    auto* resultActions = new ElaFlowLayout(0, 8, 6);
    resultActions->setIsAnimation(false);
    m_blockResultEdit = new ElaLineEdit(tab);
    m_blockResultEdit->setReadOnly(true);
    m_blockResultEdit->setFont(ui::monoFont(10));
    layout->addWidget(m_blockResultEdit);

    m_copyBlockPatternBtn = new ElaPushButton(tab);
    m_copyBlockPatternBtn->setCursor(Qt::PointingHandCursor);
    connect(m_copyBlockPatternBtn, &ElaPushButton::clicked, this, [this]() {
        if (!m_blockResultEdit->text().isEmpty()) {
            QGuiApplication::clipboard()->setText(m_blockResultEdit->text());
            m_copyBlockPatternBtn->setText(tr("Copied!"));
            QTimer::singleShot(1200, m_copyBlockPatternBtn, [btn = m_copyBlockPatternBtn]() {
                if (btn) btn->setText(tr("Copy Pattern"));
            });
        }
    });
    resultActions->addWidget(m_copyBlockPatternBtn);

    m_sendBlockToTesterBtn = new ElaPushButton(tab);
    m_sendBlockToTesterBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_sendBlockToTesterBtn);
    connect(m_sendBlockToTesterBtn, &ElaPushButton::clicked, this, &RegexPage::onSendBlockToTester);
    resultActions->addWidget(m_sendBlockToTesterBtn);
    layout->addLayout(resultActions);
    layout->addStretch();

    m_tabWidget->addTab(tab, QString());
}

void RegexPage::setupWizardTab()
{
    auto* tab = new QWidget(m_tabWidget);
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    // Scenario 1: Between Delimiters
    m_delimiterWizardTitle = ui::label({}, 11, ui::Tone::Primary, tab);
    m_delimiterWizardTitle->setWordWrap(true);
    layout->addWidget(m_delimiterWizardTitle);

    auto* delimInputs = new QHBoxLayout;
    delimInputs->setSpacing(8);
    m_delimLeftEdit = new ElaLineEdit(tab);
    delimInputs->addWidget(m_delimLeftEdit, 1);

    m_delimRightEdit = new ElaLineEdit(tab);
    delimInputs->addWidget(m_delimRightEdit, 1);
    layout->addLayout(delimInputs);

    auto* delimOptions = new ElaFlowLayout(0, 8, 6);
    delimOptions->setIsAnimation(false);
    m_chkIncludeDelims = new ElaCheckBox(tab);
    delimOptions->addWidget(m_chkIncludeDelims);

    m_chkGreedyDelims = new ElaCheckBox(tab);
    delimOptions->addWidget(m_chkGreedyDelims);
    layout->addLayout(delimOptions);

    m_btnGenDelims = new ElaPushButton(tab);
    m_btnGenDelims->setCursor(Qt::PointingHandCursor);
    connect(m_btnGenDelims, &ElaPushButton::clicked, this, &RegexPage::onGenerateBetweenDelimiters);
    ui::primaryButton(m_btnGenDelims);

    m_delimPreviewLabel = ui::label({}, 9, ui::Tone::Secondary, tab);
    m_delimPreviewLabel->setWordWrap(true);
    m_delimPreviewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_delimPreviewLabel);
    layout->addWidget(m_btnGenDelims, 0, Qt::AlignLeft);

    connect(m_delimLeftEdit, &ElaLineEdit::textChanged, this, &RegexPage::onUpdateDelimPreview);
    connect(m_delimRightEdit, &ElaLineEdit::textChanged, this, &RegexPage::onUpdateDelimPreview);
    connect(m_chkIncludeDelims, &ElaCheckBox::toggled, this, &RegexPage::onUpdateDelimPreview);
    connect(m_chkGreedyDelims, &ElaCheckBox::toggled, this, &RegexPage::onUpdateDelimPreview);

    layout->addSpacing(8);

    // Scenario 2: Prefix + digits + suffix
    m_prefixWizardTitle = ui::label({}, 11, ui::Tone::Primary, tab);
    m_prefixWizardTitle->setWordWrap(true);
    layout->addWidget(m_prefixWizardTitle);

    auto* prefixInputs = new QHBoxLayout;
    prefixInputs->setSpacing(8);
    m_prefixEdit = new ElaLineEdit(tab);
    prefixInputs->addWidget(m_prefixEdit, 1);
    m_suffixEdit = new ElaLineEdit(tab);
    prefixInputs->addWidget(m_suffixEdit, 1);
    layout->addLayout(prefixInputs);

    auto* digitRange = new QHBoxLayout;
    m_prefixMinDigits = new ElaSpinBox(tab);
    m_prefixMinDigits->setRange(1, 30);
    m_prefixMinDigits->setValue(4);
    digitRange->addWidget(m_prefixMinDigits);

    digitRange->addWidget(new QLabel(QStringLiteral("–"), tab));

    m_prefixMaxDigits = new ElaSpinBox(tab);
    m_prefixMaxDigits->setRange(1, 30);
    m_prefixMaxDigits->setValue(8);
    digitRange->addWidget(m_prefixMaxDigits);
    digitRange->addStretch();
    layout->addLayout(digitRange);

    m_btnGenPrefix = new ElaPushButton(tab);
    m_btnGenPrefix->setCursor(Qt::PointingHandCursor);
    connect(m_btnGenPrefix, &ElaPushButton::clicked, this, &RegexPage::onGeneratePrefixNumberSuffix);
    ui::primaryButton(m_btnGenPrefix);

    m_prefixPreviewLabel = ui::label({}, 9, ui::Tone::Secondary, tab);
    m_prefixPreviewLabel->setWordWrap(true);
    m_prefixPreviewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_prefixPreviewLabel);
    layout->addWidget(m_btnGenPrefix, 0, Qt::AlignLeft);

    connect(m_prefixEdit, &ElaLineEdit::textChanged, this, &RegexPage::onUpdatePrefixPreview);
    connect(m_prefixMinDigits, QOverload<int>::of(&ElaSpinBox::valueChanged), this, [this](int val) {
        if (m_prefixMaxDigits->value() < val) {
            m_prefixMaxDigits->setValue(val);
        }
        onUpdatePrefixPreview();
    });
    connect(m_prefixMaxDigits, QOverload<int>::of(&ElaSpinBox::valueChanged), this, [this](int val) {
        if (m_prefixMinDigits->value() > val) {
            m_prefixMinDigits->setValue(val);
        }
        onUpdatePrefixPreview();
    });
    connect(m_suffixEdit, &ElaLineEdit::textChanged, this, &RegexPage::onUpdatePrefixPreview);

    layout->addSpacing(8);

    // Scenario 3: Built-in Templates
    m_presetsTitle = ui::label({}, 11, ui::Tone::Primary, tab);
    layout->addWidget(m_presetsTitle);

    m_presetsTable = new QTableWidget(0, 5, tab);
    ui::styleTableWidget(m_presetsTable);
    m_presetsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_presetsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_presetsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_presetsTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_presetsTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_presetsTable->setMinimumHeight(200);

    refreshPresetsTable();
    layout->addWidget(m_presetsTable);

    m_tabWidget->addTab(tab, QString());
}

void RegexPage::refreshPresetsTable()
{
    m_presetsTable->setRowCount(0);
    QList<RegexTemplate> tmpls = RegexEngine::getBuiltinTemplates();
    for (int r = 0; r < tmpls.size(); ++r) {
        const auto& t = tmpls[r];
        m_presetsTable->insertRow(r);
        m_presetsTable->setItem(r, 0, new QTableWidgetItem(t.category));
        m_presetsTable->setItem(r, 1, new QTableWidgetItem(t.name));
        m_presetsTable->setItem(r, 2, new QTableWidgetItem(t.pattern));
        m_presetsTable->setItem(r, 3, new QTableWidgetItem(t.description));

        auto* loadBtn = new ElaPushButton(m_presetsTable);
        loadBtn->setText(tr("Load into Tester"));
        loadBtn->setCursor(Qt::PointingHandCursor);
        connect(loadBtn, &ElaPushButton::clicked, this, [this, pat = t.pattern, ex = t.example]() {
            m_patternEdit->setText(pat);
            m_testText->setPlainText(ex);
            m_tabWidget->setCurrentIndex(0);
        });
        m_presetsTable->setCellWidget(r, 4, loadBtn);
    }
}

void RegexPage::setupExplainerTab()
{
    auto* tab = new QWidget(m_tabWidget);
    auto* layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    m_explainTitle = ui::label({}, 11, ui::Tone::Primary, tab);
    layout->addWidget(m_explainTitle);

    auto* actions = new ElaFlowLayout(0, 8, 6);
    actions->setIsAnimation(false);
    m_explainPatternEdit = new ElaLineEdit(tab);
    m_explainPatternEdit->setFont(ui::monoFont(10));
    layout->addWidget(m_explainPatternEdit);

    m_syncFromTesterBtn = new ElaPushButton(tab);
    m_syncFromTesterBtn->setCursor(Qt::PointingHandCursor);
    connect(m_syncFromTesterBtn, &ElaPushButton::clicked, this, &RegexPage::onSyncFromTester);
    actions->addWidget(m_syncFromTesterBtn);

    m_explainBtn = new ElaPushButton(tab);
    m_explainBtn->setObjectName("regexExplain");
    m_explainBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_explainBtn);
    connect(m_explainBtn, &ElaPushButton::clicked, this, &RegexPage::onExplainPattern);
    actions->addWidget(m_explainBtn);
    layout->addLayout(actions);

    m_explainTable = new QTableWidget(0, 2, tab);
    ui::styleTableWidget(m_explainTable);
    m_explainTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_explainTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_explainTable->setMinimumHeight(240);
    layout->addWidget(m_explainTable);

    m_tabWidget->addTab(tab, QString());
}

void RegexPage::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ToolPage::changeEvent(event);
}

void RegexPage::onRunTest()
{
    m_testDebounceTimer.start();
}

void RegexPage::startTestNow()
{
    m_testDebounceTimer.stop();
    const QString pattern = m_patternEdit->text();
    const QString text = m_testText->toPlainText();
    const QString replacement = m_replaceEdit->text();

    const bool ci = m_chkCaseInsensitive->isChecked();
    const bool ml = m_chkMultiline->isChecked();
    const bool dotAll = m_chkDotAll->isChecked();

    const uint64_t rev = ++m_testRevision;
    if (m_generation) {
        m_generation->store(rev, std::memory_order_relaxed);
    }
    const auto generation = m_generation;
    m_testWatcher.setFuture(QtConcurrent::run([pattern, text, replacement, ci, ml, dotAll, rev, generation]() {
        TestRunResult runResult;
        runResult.revision = rev;
        if (generation && generation->load(std::memory_order_relaxed) != rev) {
            return runResult;
        }
        runResult.result = RegexEngine::test(pattern, text, replacement, ci, ml, dotAll);
        return runResult;
    }));
}

void RegexPage::applyTestResult(const RegexResult& res)
{
    constexpr int kMaxHighlightSelections = 500;
    constexpr int kMaxMatchTableRows = 500;

    m_lastResult = res;
    m_hasResult = true;
    m_lastMatches = res.matches;

    if (!res.isValid) {
        m_statusLabel->setText(tr("Syntax error (offset %1): %2").arg(res.errorOffset).arg(res.errorString));
        m_matchesTable->setRowCount(0);
        m_replacedText->clear();
        m_testText->setExtraSelections({});
        return;
    }

    const int displayRows = static_cast<int>(std::min<qsizetype>(res.matches.size(), kMaxMatchTableRows));
    if (res.matchCount > displayRows) {
        m_statusLabel->setText(tr("Total matches: %1 (showing first %2)").arg(res.matchCount).arg(displayRows));
    } else {
        m_statusLabel->setText(tr("Total matches: %1").arg(res.matchCount));
    }
    m_replacedText->setPlainText(res.replacedText);

    // Real-time highlight matches in test editor (capped to prevent UI freeze)
    const auto pal = ui::activePalette();
    QColor matchBg = pal.primary;
    matchBg.setAlpha(pal.surfaceBg.lightness() < 128 ? 80 : 52);
    const int highlightCount = static_cast<int>(std::min<qsizetype>(res.matches.size(), kMaxHighlightSelections));
    QList<QTextEdit::ExtraSelection> extraSelections;
    extraSelections.reserve(highlightCount);
    for (int i = 0; i < highlightCount; ++i) {
        const auto& m = res.matches[i];
        QTextEdit::ExtraSelection sel;
        sel.cursor = m_testText->textCursor();
        sel.cursor.setPosition(m.start);
        sel.cursor.setPosition(m.start + m.length, QTextCursor::KeepAnchor);
        sel.format.setBackground(matchBg);
        extraSelections.append(sel);
    }
    m_testText->setExtraSelections(extraSelections);

    m_matchesTable->setUpdatesEnabled(false);
    m_matchesTable->setRowCount(displayRows);
    for (int r = 0; r < displayRows; ++r) {
        const auto& m = res.matches[r];
        m_matchesTable->setItem(r, 0, new QTableWidgetItem(QString::number(m.index)));
        m_matchesTable->setItem(r, 1, new QTableWidgetItem(QString("[%1, %2]").arg(m.start).arg(m.start + m.length)));
        m_matchesTable->setItem(r, 2, new QTableWidgetItem(m.value));
        m_matchesTable->setItem(r, 3, new QTableWidgetItem(m.groups.join(" | ")));
    }
    m_matchesTable->setUpdatesEnabled(true);
}

void RegexPage::onCopyPattern()
{
    QString text = m_patternEdit->text();
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        m_copyPatternBtn->setText(tr("Copied!"));
        QTimer::singleShot(1200, m_copyPatternBtn, [btn = m_copyPatternBtn]() {
            if (btn) btn->setText(tr("Copy Pattern"));
        });
    }
}

void RegexPage::onCopyMatches()
{
    QStringList lines;
    for (int r = 0; r < m_matchesTable->rowCount(); ++r) {
        auto* item = m_matchesTable->item(r, 2);
        if (item) lines.append(item->text());
    }
    if (!lines.isEmpty()) {
        QGuiApplication::clipboard()->setText(lines.join("\n"));
        m_copyMatchesBtn->setText(tr("Copied!"));
        QTimer::singleShot(1200, m_copyMatchesBtn, [btn = m_copyMatchesBtn]() {
            if (btn) btn->setText(tr("Copy All Matches"));
        });
    }
}

void RegexPage::onCopyReplaced()
{
    QString text = m_replacedText->toPlainText();
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        m_copyReplacedBtn->setText(tr("Copied!"));
        QTimer::singleShot(1200, m_copyReplacedBtn, [btn = m_copyReplacedBtn]() {
            if (btn) btn->setText(tr("Copy Replaced"));
        });
    }
}

void RegexPage::onClearTest()
{
    m_testDebounceTimer.stop();
    ++m_testRevision;
    if (m_generation) {
        m_generation->store(m_testRevision, std::memory_order_relaxed);
    }
    m_hasResult = false;
    m_lastResult = {};
    {
        const QSignalBlocker b1(m_patternEdit);
        const QSignalBlocker b2(m_testText);
        const QSignalBlocker b3(m_replaceEdit);
        m_patternEdit->clear();
        m_testText->clear();
        m_replaceEdit->clear();
    }
    m_testText->setExtraSelections({});
    m_lastMatches.clear();
    m_replacedText->clear();
    m_matchesTable->setRowCount(0);
    m_statusLabel->setText(tr("Ready"));
}

void RegexPage::refreshBlockList()
{
    m_blockListWidget->clear();
    for (int i = 0; i < m_blocks.size(); ++i) {
        const auto& block = m_blocks[i];
        QString desc;
        switch (block.type) {
        case BlockType::Digits: desc = tr("Digits (0-9)"); break;
        case BlockType::Letters: desc = tr("Letters (a-z, A-Z)"); break;
        case BlockType::Chinese: desc = tr("Chinese (CJK)"); break;
        case BlockType::AnyChar: desc = tr("Any Character"); break;
        case BlockType::Whitespace: desc = tr("Whitespace"); break;
        case BlockType::WordChar: desc = tr("Word Character"); break;
        case BlockType::CustomText: desc = tr("Text \"%1\"").arg(block.customText); break;
        }

        QString quant;
        switch (block.quantifier) {
        case QuantifierType::Once: quant = tr("1 time"); break;
        case QuantifierType::OneOrMore: quant = tr("1+ times (+)"); break;
        case QuantifierType::ZeroOrMore: quant = tr("0+ times (*)"); break;
        case QuantifierType::Optional: quant = tr("Optional (?)"); break;
        case QuantifierType::ExactCount: quant = tr("Exactly %1 times").arg(block.minCount); break;
        case QuantifierType::RangeCount: quant = tr("%1 to %2 times").arg(block.minCount).arg(block.maxCount); break;
        }

        QList<RegexBlock> single = {block};
        QString snippet = RegexEngine::buildFromBlocks(single);

        QString itemText = QString("%1: %2 | %3%4  ->  [%5]")
            .arg(tr("Block #%1").arg(i + 1))
            .arg(desc)
            .arg(quant)
            .arg(block.isGroup ? tr(" [Capture Group]") : "")
            .arg(snippet);
        m_blockListWidget->addItem(itemText);
    }
}

void RegexPage::onAddBlock()
{
    RegexBlock block;
    block.type = static_cast<BlockType>(m_blockTypeCombo->currentIndex());
    if (block.type == BlockType::CustomText) {
        block.customText = m_blockCustomEdit->text();
        if (block.customText.isEmpty()) return;
    }
    block.quantifier = static_cast<QuantifierType>(m_quantifierCombo->currentIndex());
    block.minCount = m_minCountSpin->value();
    block.maxCount = m_maxCountSpin->value();
    block.isGroup = m_chkGroup->isChecked();

    m_blocks.append(block);
    refreshBlockList();
    updateBlockPreview();
}

void RegexPage::onRemoveSelectedBlock()
{
    int row = m_blockListWidget->currentRow();
    if (row >= 0 && row < m_blocks.size()) {
        m_blocks.removeAt(row);
        refreshBlockList();
        updateBlockPreview();
    }
}

void RegexPage::onMoveBlockUp()
{
    int row = m_blockListWidget->currentRow();
    if (row > 0 && row < m_blocks.size()) {
        m_blocks.swapItemsAt(row, row - 1);
        refreshBlockList();
        m_blockListWidget->setCurrentRow(row - 1);
        updateBlockPreview();
    }
}

void RegexPage::onMoveBlockDown()
{
    int row = m_blockListWidget->currentRow();
    if (row >= 0 && row < m_blocks.size() - 1) {
        m_blocks.swapItemsAt(row, row + 1);
        refreshBlockList();
        m_blockListWidget->setCurrentRow(row + 1);
        updateBlockPreview();
    }
}

void RegexPage::onClearBlocks()
{
    m_blocks.clear();
    refreshBlockList();
    updateBlockPreview();
}

void RegexPage::onSendBlockToTester()
{
    QString pattern = m_blockResultEdit->text();
    if (!pattern.isEmpty()) {
        m_patternEdit->setText(pattern);
        m_tabWidget->setCurrentIndex(0);
    }
}

void RegexPage::onBlockSelectionChanged()
{
    // optional hook
}

void RegexPage::updateBlockPreview()
{
    bool start = m_chkStartOfLine->isChecked();
    bool end = m_chkEndOfLine->isChecked();
    QString pat = RegexEngine::buildFromBlocks(m_blocks, start, end);
    m_blockResultEdit->setText(pat);
}

void RegexPage::onUpdateDelimPreview()
{
    QString left = m_delimLeftEdit->text();
    QString right = m_delimRightEdit->text();
    bool inc = m_chkIncludeDelims->isChecked();
    bool greedy = m_chkGreedyDelims->isChecked();

    if (left.isEmpty() && right.isEmpty()) {
        m_delimPreviewLabel->setText(tr("Live preview: (Enter delimiters above)"));
        return;
    }
    QString pattern = RegexEngine::buildBetweenDelimiter(left, right, inc, greedy);
    m_delimPreviewLabel->setText(tr("Live preview: %1").arg(pattern));
}

void RegexPage::onUpdatePrefixPreview()
{
    QString prefix = m_prefixEdit->text();
    int minD = m_prefixMinDigits->value();
    int maxD = m_prefixMaxDigits->value();
    QString suffix = m_suffixEdit->text();
    QString pattern = RegexEngine::buildPrefixNumberSuffix(prefix, minD, maxD, suffix);
    m_prefixPreviewLabel->setText(tr("Live preview: %1").arg(pattern));
}

void RegexPage::onGenerateBetweenDelimiters()
{
    QString left = m_delimLeftEdit->text();
    QString right = m_delimRightEdit->text();
    bool inc = m_chkIncludeDelims->isChecked();
    bool greedy = m_chkGreedyDelims->isChecked();

    if (left.isEmpty() || right.isEmpty()) return;

    QString pattern = RegexEngine::buildBetweenDelimiter(left, right, inc, greedy);
    m_patternEdit->setText(pattern);
    m_tabWidget->setCurrentIndex(0);
}

void RegexPage::onGeneratePrefixNumberSuffix()
{
    QString prefix = m_prefixEdit->text();
    int minD = m_prefixMinDigits->value();
    int maxD = m_prefixMaxDigits->value();
    QString suffix = m_suffixEdit->text();

    QString pattern = RegexEngine::buildPrefixNumberSuffix(prefix, minD, maxD, suffix);
    m_patternEdit->setText(pattern);
    m_tabWidget->setCurrentIndex(0);
}

void RegexPage::onLoadPreset(const QString& pattern)
{
    m_patternEdit->setText(pattern);
    m_tabWidget->setCurrentIndex(0);
}

void RegexPage::onSyncFromTester()
{
    QString pat = m_patternEdit->text();
    if (!pat.isEmpty()) {
        m_explainPatternEdit->setText(pat);
        onExplainPattern();
    }
}

void RegexPage::onExplainPattern()
{
    QString pattern = m_explainPatternEdit->text();
    if (pattern.isEmpty()) {
        pattern = m_patternEdit->text();
        m_explainPatternEdit->setText(pattern);
    }
    if (pattern.isEmpty()) return;

    QList<RegexExplanationItem> items = RegexEngine::explain(pattern);
    m_explainTable->setRowCount(0);
    for (int r = 0; r < items.size(); ++r) {
        m_explainTable->insertRow(r);
        auto* tokenItem = new QTableWidgetItem(items[r].token);
        tokenItem->setFont(ui::monoFont(10, true));
        m_explainTable->setItem(r, 0, tokenItem);
        m_explainTable->setItem(r, 1, new QTableWidgetItem(items[r].explanation));
    }
}

void RegexPage::retranslateUi()
{
    m_title->setText(tr("Regular Expression Assistant"));
    m_description->setText(tr("Live regex tester, modular block builder, scenario wizards, and plain-human syntax explainer."));

    m_tabWidget->setTabText(0, ui::tabText(tr("Tester & Replace")));
    m_tabWidget->setTabText(1, tr("Visual Block Builder"));
    m_tabWidget->setTabText(2, ui::tabText(tr("Wizards & Presets")));
    m_tabWidget->setTabText(3, tr("Syntax Explainer"));

    // Tab 1
    m_patternLabel->setText(tr("Regular Expression:"));
    m_patternEdit->setPlaceholderText(tr("Enter regular expression (e.g. \\d+, [a-z]+)..."));
    m_copyPatternBtn->setText(tr("Copy Pattern"));
    m_chkCaseInsensitive->setText(tr("Case Insensitive (i)"));
    m_chkMultiline->setText(tr("Multiline (m)"));
    m_chkDotAll->setText(tr("Dot Matches All (s)"));
    if (!m_hasResult) {
        m_statusLabel->setText(tr("Ready"));
    } else if (!m_lastResult.isValid) {
        m_statusLabel->setText(tr("Syntax error (offset %1): %2").arg(m_lastResult.errorOffset).arg(m_lastResult.errorString));
    } else {
        const int displayRows = m_matchesTable->rowCount();
        if (m_lastResult.matchCount > displayRows) {
            m_statusLabel->setText(tr("Total matches: %1 (showing first %2)").arg(m_lastResult.matchCount).arg(displayRows));
        } else {
            m_statusLabel->setText(tr("Total matches: %1").arg(m_lastResult.matchCount));
        }
    }

    m_testTextLabel->setText(tr("Test Text:"));
    m_testText->setPlaceholderText(tr("Paste or enter test text here..."));
    m_replaceLabel->setText(tr("Replacement Expression:"));
    m_replaceEdit->setPlaceholderText(tr("Replacement expression (e.g. $1, [redacted])..."));
    m_copyReplacedBtn->setText(tr("Copy Replaced"));

    m_matchesHeaderLabel->setText(tr("Match Details:"));
    m_copyMatchesBtn->setText(tr("Copy All Matches"));
    m_clearTestBtn->setText(tr("Clear"));
    m_matchesTable->setHorizontalHeaderLabels({tr("#"), tr("Span"), tr("Matched Content"), tr("Capture Groups")});

    // Tab 2
    m_blockTypeLabel->setText(tr("Match Content:"));
    {
        const QSignalBlocker blocker(m_blockTypeCombo);
        int currentType = m_blockTypeCombo->currentIndex();
        m_blockTypeCombo->clear();
        m_blockTypeCombo->addItems({
            tr("Digits (0-9, \\d)"),
            tr("Letters (a-zA-Z)"),
            tr("Chinese Characters (CJK)"),
            tr("Any Character (.)"),
            tr("Whitespace (\\s)"),
            tr("Word Character (\\w)"),
            tr("Custom Text")
        });
        if (currentType >= 0 && currentType < m_blockTypeCombo->count()) {
            m_blockTypeCombo->setCurrentIndex(currentType);
        }
    }
    m_blockCustomEdit->setPlaceholderText(tr("Enter specific characters or words..."));

    m_quantifierLabel->setText(tr("Occurrence:"));
    {
        const QSignalBlocker blocker(m_quantifierCombo);
        int currentQuant = m_quantifierCombo->currentIndex();
        m_quantifierCombo->clear();
        m_quantifierCombo->addItems({
            tr("Exactly 1 time"),
            tr("At least 1 time (+)"),
            tr("0 or more times (*)"),
            tr("Optional (0 or 1 time, ?)"),
            tr("Exact N times {n}"),
            tr("N to M times {n,m}")
        });
        if (currentQuant >= 0 && currentQuant < m_quantifierCombo->count()) {
            m_quantifierCombo->setCurrentIndex(currentQuant);
        }
    }

    m_chkGroup->setText(tr("Capture as group ()"));
    m_addBlockBtn->setText(tr("Add Block"));
    m_moveUpBlockBtn->setText(tr("Move Up"));
    m_moveDownBlockBtn->setText(tr("Move Down"));
    m_removeBlockBtn->setText(tr("Remove Selected"));
    m_clearBlocksBtn->setText(tr("Clear All Blocks"));
    m_chkStartOfLine->setText(tr("Line Start (^)"));
    m_chkEndOfLine->setText(tr("Line End ($)"));
    m_blockResultLabel->setText(tr("Generated Regular Expression:"));
    m_copyBlockPatternBtn->setText(tr("Copy Pattern"));
    m_sendBlockToTesterBtn->setText(tr("Send to Tester"));
    refreshBlockList();

    // Tab 3
    m_delimiterWizardTitle->setText(tr("Wizard 1: Extract Content Between Two Delimiters"));
    m_delimLeftEdit->setPlaceholderText(tr("Left delimiter (e.g. [, \", <tag>)"));
    m_delimRightEdit->setPlaceholderText(tr("Right delimiter (e.g. ], \", </tag>)"));
    m_chkIncludeDelims->setText(tr("Include Delimiters"));
    m_chkGreedyDelims->setText(tr("Greedy Mode (Outermost)"));
    ui::setButtonText(m_btnGenDelims, tr("Generate & Send to Tester"));

    m_prefixWizardTitle->setText(tr("Wizard 2: Fixed Prefix + Number Range + Suffix"));
    m_prefixEdit->setPlaceholderText(tr("Prefix (e.g. ORD-, ID:)"));
    m_suffixEdit->setPlaceholderText(tr("Suffix (e.g. .txt, optional)"));
    ui::setButtonText(m_btnGenPrefix, tr("Generate & Send to Tester"));

    m_presetsTitle->setText(tr("High-Frequency Practical Regex Templates"));
    m_presetsTable->setHorizontalHeaderLabels({tr("Category"), tr("Name"), tr("Pattern"), tr("Description"), tr("Action")});
    refreshPresetsTable();
    onUpdateDelimPreview();
    onUpdatePrefixPreview();

    // Tab 4
    m_explainTitle->setText(tr("Reverse Humanizer / Syntax Explainer"));
    m_explainPatternEdit->setPlaceholderText(tr("Input or paste a regular expression to explain..."));
    m_syncFromTesterBtn->setText(tr("Load from Tester"));
    m_explainBtn->setText(tr("Explain Pattern"));
    m_explainTable->setHorizontalHeaderLabels({tr("Token / Sub-pattern"), tr("Plain-Human Explanation")});
    if (m_explainTable->rowCount() > 0) {
        onExplainPattern();
    }
}

} // namespace regex_tool
