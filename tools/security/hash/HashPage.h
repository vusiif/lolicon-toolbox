#pragma once

#include "tool/ToolPage.h"
#include "HashTypes.h"
#include <QFutureWatcher>
#include <atomic>
#include <memory>
#include <vector>

class ElaPushButton;
class ElaLineEdit;
namespace ui { class FunProgressBar; }
class ElaPlainTextEdit;
class ElaCheckBox;
class QLabel;
class QTabWidget;
class QTimer;

namespace security {

class HashPage : public ToolPage {
    Q_OBJECT

public:
    explicit HashPage(QWidget* parent = nullptr);
    ~HashPage() override;

protected:
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void onTextChanged();
    void onBrowseFileClicked();
    void onVerifyHashChanged();
    void onCaseToggled();
    void onCopyAllClicked();
    void onFileHashFinished();
    void onFileProgressTimeout();

private:
    void retranslate();
    void processFile(const QString& filePath);
    void cancelFileHashing();
    void updateResultsView(const HashResult& res);
    void checkVerification();

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};

    QTabWidget* m_modeTabs{nullptr};

    // Text Tab
    ElaPlainTextEdit* m_textEdit{nullptr};

    // File Tab
    QLabel* m_fileInfoLabel{nullptr};
    ElaPushButton* m_browseBtn{nullptr};
    ui::FunProgressBar* m_fileProgressBar{nullptr};

    // Format Options
    ElaCheckBox* m_uppercaseCheck{nullptr};

    // Verification
    ElaLineEdit* m_verifyEdit{nullptr};
    QLabel* m_verifyBadge{nullptr};

    // Results
    struct HashRowWidgets {
        QString algo;
        QLabel* label;
        ElaLineEdit* hashEdit;
        ElaPushButton* copyBtn;
    };
    std::vector<HashRowWidgets> m_hashRows;

    QLabel* m_statsLabel{nullptr};
    ElaPushButton* m_copyAllBtn{nullptr};

    HashResult m_lastResult;
    QFutureWatcher<HashResult> m_fileWatcher;
    QTimer* m_progressTimer{nullptr};
    std::shared_ptr<std::atomic_bool> m_cancelToken;
    std::shared_ptr<std::atomic<int>> m_progressPct;
    quint64 m_fileRevision{0};
    quint64 m_activeRevision{0};
};

} // namespace security
