#pragma once

#include "tool/ToolPage.h"
#include "ObfuscationTypes.h"
#include <QFutureWatcher>
#include <QImage>
#include <atomic>
#include <memory>

class ElaPushButton;
class ElaDoubleSpinBox;
class ElaLineEdit;
class ElaComboBox;
class ElaScrollArea;
class QBoxLayout;
class QLabel;

namespace obfuscation {

class ObfuscationPreviewCanvas;

class ObfuscationPage : public ToolPage {
    Q_OBJECT

public:
    explicit ObfuscationPage(QWidget* parent = nullptr);
    ~ObfuscationPage() override;

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void chooseImage();
    void pasteFromClipboard();
    void onAlgorithmChanged(int index);
    void runObfuscate();
    void runRestore();
    void saveResultImage();
    void copyToClipboard();
    void resetKey();
    void generateRandomKey();

private:
    void retranslate();
    void updateControlsState();
    void loadImage(const QString& path);
    void setImage(const QImage& img, const QString& sourceInfo = QString());
    void showResult(const QImage& image);
    void startProcessing(bool restore);
    void applyObfuscationResult(const ObfuscationResult& res, bool restore);
    ScrambleOptions currentOptions() const;

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    ElaScrollArea* m_scroll{nullptr};
    QBoxLayout* m_workspaceLayout{nullptr};

    // Source Card
    QLabel* m_sourceTitle{nullptr};
    QLabel* m_sourcePreview{nullptr};
    QLabel* m_sourceInfoLabel{nullptr};
    ElaPushButton* m_browseBtn{nullptr};
    ElaPushButton* m_pasteBtn{nullptr};

    // Algorithm & Key
    QLabel* m_algoLabel{nullptr};
    ElaComboBox* m_algoCombo{nullptr};
    QLabel* m_algoDescLabel{nullptr};

    QLabel* m_keyLabel{nullptr};
    QWidget* m_doubleKeyWidget{nullptr};
    ElaDoubleSpinBox* m_doubleKeySpinBox{nullptr};
    ElaPushButton* m_resetDoubleKeyBtn{nullptr};

    QWidget* m_stringKeyWidget{nullptr};
    QLabel* m_stringKeyLabel{nullptr};
    ElaLineEdit* m_stringKeyEdit{nullptr};
    ElaPushButton* m_randomKeyBtn{nullptr};
    ElaPushButton* m_resetStringKeyBtn{nullptr};

    ElaPushButton* m_obfuscateBtn{nullptr};
    ElaPushButton* m_restoreBtn{nullptr};

    // Result Card
    QLabel* m_resultTitle{nullptr};
    ObfuscationPreviewCanvas* m_previewCanvas{nullptr};
    ElaPushButton* m_saveBtn{nullptr};
    ElaPushButton* m_copyBtn{nullptr};
    QLabel* m_statusLabel{nullptr};

    QImage m_sourceImg;
    QImage m_resultImg;

    QFutureWatcher<ObfuscationResult>* m_processWatcher{nullptr};
    std::shared_ptr<std::atomic_bool> m_cancelToken;
    quint64 m_processRevision{0};
    quint64 m_pendingRevision{0};
    bool m_pendingIsRestore{false};
};

} // namespace obfuscation
