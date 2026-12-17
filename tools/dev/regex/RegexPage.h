#pragma once
#include "tool/ToolPage.h"
#include "RegexTypes.h"
#include <QFutureWatcher>
#include <QList>
#include <QTimer>
#include <atomic>
#include <cstdint>
#include <memory>

class ElaLineEdit;
class ElaPlainTextEdit;
class ElaPushButton;
class ElaCheckBox;
class ElaComboBox;
class ElaSpinBox;
class QLabel;
class QTabWidget;
class QTableWidget;
class QListWidget;

namespace regex_tool {

class RegexPage : public ToolPage {
    Q_OBJECT
public:
    explicit RegexPage(QWidget* parent = nullptr);
    ~RegexPage() override;

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onRunTest();
    void onCopyPattern();
    void onCopyMatches();
    void onCopyReplaced();
    void onClearTest();

    // Block Builder slots
    void onAddBlock();
    void onRemoveSelectedBlock();
    void onMoveBlockUp();
    void onMoveBlockDown();
    void onClearBlocks();
    void onSendBlockToTester();
    void onBlockSelectionChanged();

    // Wizard slots
    void onUpdateDelimPreview();
    void onUpdatePrefixPreview();
    void onGenerateBetweenDelimiters();
    void onGeneratePrefixNumberSuffix();
    void onLoadPreset(const QString& pattern);

    // Explainer slots
    void onExplainPattern();
    void onSyncFromTester();

private:
    void retranslateUi();
    void setupTesterTab();
    void setupBlockBuilderTab();
    void setupWizardTab();
    void setupExplainerTab();

    void updateBlockPreview();
    void refreshBlockList();
    void refreshPresetsTable();
    void startTestNow();
    void applyTestResult(const RegexResult& res);

    QTabWidget* m_tabWidget = nullptr;

    // --- Tab 1: Tester ---
    QLabel* m_title = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_patternLabel = nullptr;
    QLabel* m_testTextLabel = nullptr;
    QLabel* m_replaceLabel = nullptr;
    QLabel* m_matchesHeaderLabel = nullptr;
    QLabel* m_statusLabel = nullptr;

    ElaLineEdit* m_patternEdit = nullptr;
    ElaCheckBox* m_chkCaseInsensitive = nullptr;
    ElaCheckBox* m_chkMultiline = nullptr;
    ElaCheckBox* m_chkDotAll = nullptr;

    ElaPlainTextEdit* m_testText = nullptr;

    ElaLineEdit* m_replaceEdit = nullptr;
    ElaPlainTextEdit* m_replacedText = nullptr;

    QTableWidget* m_matchesTable = nullptr;
    QList<RegexMatch> m_lastMatches;
    RegexResult m_lastResult;
    bool m_hasResult = false;
    struct TestRunResult {
        uint64_t revision = 0;
        RegexResult result;
    };

    QTimer m_testDebounceTimer;
    QFutureWatcher<TestRunResult> m_testWatcher;
    std::shared_ptr<std::atomic_uint64_t> m_generation = std::make_shared<std::atomic_uint64_t>(0);
    uint64_t m_testRevision = 0;

    ElaPushButton* m_copyPatternBtn = nullptr;
    ElaPushButton* m_copyMatchesBtn = nullptr;
    ElaPushButton* m_copyReplacedBtn = nullptr;
    ElaPushButton* m_clearTestBtn = nullptr;

    // --- Tab 2: Block Builder ---
    QLabel* m_blockTypeLabel = nullptr;
    QLabel* m_quantifierLabel = nullptr;
    QLabel* m_blockCountLabel = nullptr;
    QLabel* m_blockResultLabel = nullptr;

    ElaComboBox* m_blockTypeCombo = nullptr;
    ElaLineEdit* m_blockCustomEdit = nullptr;
    ElaComboBox* m_quantifierCombo = nullptr;
    ElaSpinBox* m_minCountSpin = nullptr;
    ElaSpinBox* m_maxCountSpin = nullptr;
    ElaCheckBox* m_chkGroup = nullptr;
    ElaPushButton* m_addBlockBtn = nullptr;

    QListWidget* m_blockListWidget = nullptr;
    ElaPushButton* m_moveUpBlockBtn = nullptr;
    ElaPushButton* m_moveDownBlockBtn = nullptr;
    ElaPushButton* m_removeBlockBtn = nullptr;
    ElaPushButton* m_clearBlocksBtn = nullptr;

    ElaCheckBox* m_chkStartOfLine = nullptr;
    ElaCheckBox* m_chkEndOfLine = nullptr;

    ElaLineEdit* m_blockResultEdit = nullptr;
    ElaPushButton* m_copyBlockPatternBtn = nullptr;
    ElaPushButton* m_sendBlockToTesterBtn = nullptr;

    QList<RegexBlock> m_blocks;

    // --- Tab 3: Wizard & Presets ---
    QLabel* m_delimiterWizardTitle = nullptr;
    QLabel* m_prefixWizardTitle = nullptr;
    QLabel* m_presetsTitle = nullptr;

    ElaLineEdit* m_delimLeftEdit = nullptr;
    ElaLineEdit* m_delimRightEdit = nullptr;
    ElaCheckBox* m_chkIncludeDelims = nullptr;
    ElaCheckBox* m_chkGreedyDelims = nullptr;
    QLabel* m_delimPreviewLabel = nullptr;
    ElaPushButton* m_btnGenDelims = nullptr;

    ElaLineEdit* m_prefixEdit = nullptr;
    ElaSpinBox* m_prefixMinDigits = nullptr;
    ElaSpinBox* m_prefixMaxDigits = nullptr;
    ElaLineEdit* m_suffixEdit = nullptr;
    QLabel* m_prefixPreviewLabel = nullptr;
    ElaPushButton* m_btnGenPrefix = nullptr;

    QTableWidget* m_presetsTable = nullptr;

    // --- Tab 4: Explainer ---
    QLabel* m_explainTitle = nullptr;
    ElaLineEdit* m_explainPatternEdit = nullptr;
    ElaPushButton* m_syncFromTesterBtn = nullptr;
    ElaPushButton* m_explainBtn = nullptr;
    QTableWidget* m_explainTable = nullptr;
};

} // namespace regex_tool
