#pragma once
#include "tool/ToolPage.h"
#include "RenameTypes.h"

#include <QList>
#include <QStringList>

class ElaPushButton;
class ElaLineEdit;
class ElaSpinBox;
class ElaComboBox;
class ElaCheckBox;
class QLabel;
class QTabWidget;
class QTableWidget;
class QTableWidgetItem;

namespace batch_rename {

class RenamePage : public ToolPage {
    Q_OBJECT
public:
    explicit RenamePage(QWidget* parent = nullptr);
    ~RenamePage() override = default;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    void onAddFilesClicked();
    void onAddFolderClicked();
    void onClearClicked();
    void onRemoveSelectedClicked();
    void onMoveUpClicked();
    void onMoveDownClicked();
    void onRuleChanged();
    void onExecuteClicked();
    void onUndoClicked();

private:
    void setupUi();
    void retranslateUi();
    void addFilesToList(const QStringList& paths);
    void refreshPreview();
    void updateTableDisplay();
    void updateFileActions();
    RenameRule currentRule() const;

    // Header labels
    QLabel* m_titleLabel = nullptr;
    QLabel* m_hintLabel = nullptr;

    // Tab & rule widgets
    QTabWidget* m_ruleTabs = nullptr;

    // Tab 1: Replace & Regex
    ElaLineEdit* m_findEdit = nullptr;
    ElaLineEdit* m_replaceEdit = nullptr;
    ElaCheckBox* m_caseSensitiveCheck = nullptr;
    ElaCheckBox* m_regexCheck = nullptr;
    ElaCheckBox* m_applyExtCheck = nullptr;

    // Tab 2: Insert
    ElaLineEdit* m_prefixEdit = nullptr;
    ElaLineEdit* m_suffixEdit = nullptr;

    // Tab 3: Numbering
    ElaSpinBox* m_startSpinBox = nullptr;
    ElaSpinBox* m_stepSpinBox = nullptr;
    ElaSpinBox* m_digitsSpinBox = nullptr;
    ElaComboBox* m_numberPosCombo = nullptr;
    ElaLineEdit* m_numberSeparatorEdit = nullptr;

    // Tab 4: Change Case
    ElaComboBox* m_caseTypeCombo = nullptr;
    ElaComboBox* m_caseScopeCombo = nullptr;

    // Action buttons
    ElaPushButton* m_addFilesBtn = nullptr;
    ElaPushButton* m_addFolderBtn = nullptr;
    ElaPushButton* m_clearBtn = nullptr;
    ElaPushButton* m_removeSelectedBtn = nullptr;
    ElaPushButton* m_moveUpBtn = nullptr;
    ElaPushButton* m_moveDownBtn = nullptr;

    ElaPushButton* m_executeBtn = nullptr;
    ElaPushButton* m_undoBtn = nullptr;
    QLabel* m_statusSummaryLabel = nullptr;

    // Preview table
    QTableWidget* m_previewTable = nullptr;

    // Data state
    QStringList m_filePaths;
    QList<FileRenameItem> m_previewItems;
    QList<RenameHistoryEntry> m_lastHistory;
    bool m_hasExecuted = false;
};

} // namespace batch_rename
