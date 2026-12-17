#pragma once
#include "tool/ToolPage.h"
#include "TreeTypes.h"
#include <QFutureWatcher>
#include <atomic>
#include <cstdint>
#include <memory>

class ElaLineEdit;
class ElaPushButton;
class ElaPlainTextEdit;
class ElaCheckBox;
class ElaComboBox;
class ElaSlider;
class QLabel;

namespace tree_generator {

class TreePage : public ToolPage {
    Q_OBJECT
public:
    explicit TreePage(QWidget* parent = nullptr);
    ~TreePage() override;

protected:
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void onBrowsePath();
    void onGenerateTree();
    void onCopyResult();
    void onSaveToFile();
    void onClear();

private:
    enum class StatsState {
        Empty,
        SelectFolder,
        Scanning,
        Error,
        Ready,
        ExportOpenError,
        ExportWriteError
    };

    void retranslateUi();
    void updateStatsLabel();
    TreeOptions buildOptions() const;

    QLabel* m_title = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_pathLabel = nullptr;
    QLabel* m_depthLabel = nullptr;
    QLabel* m_depthValueLabel = nullptr;
    QLabel* m_formatLabel = nullptr;
    QLabel* m_customFilterLabel = nullptr;
    QLabel* m_statsLabel = nullptr;

    ElaLineEdit* m_pathEdit = nullptr;
    ElaPushButton* m_browseBtn = nullptr;

    ElaSlider* m_depthSlider = nullptr;
    ElaComboBox* m_formatCombo = nullptr;

    ElaCheckBox* m_chkIgnoreCommon = nullptr;
    ElaCheckBox* m_chkGitignore = nullptr;
    ElaCheckBox* m_chkDirsOnly = nullptr;
    ElaCheckBox* m_chkShowHidden = nullptr;
    ElaCheckBox* m_chkShowSize = nullptr;
    ElaCheckBox* m_chkShowIcons = nullptr;

    ElaLineEdit* m_customExcludeEdit = nullptr;
    ElaLineEdit* m_customIncludeEdit = nullptr;

    ElaPushButton* m_generateBtn = nullptr;
    ElaPushButton* m_copyBtn = nullptr;
    ElaPushButton* m_saveBtn = nullptr;
    ElaPushButton* m_clearBtn = nullptr;

    ElaPlainTextEdit* m_resultText = nullptr;

    QFutureWatcher<TreeResult> m_watcher;
    std::shared_ptr<std::atomic_bool> m_cancelToken;
    uint64_t m_revision = 0;
    uint64_t m_submittedRevision = 0;
    bool m_hasResult = false;
    StatsState m_statsState = StatsState::Empty;
    TreeResult m_lastResult;
    QString m_lastErrorMessage;
};

} // namespace tree_generator
