#pragma once
#include "tool/ToolPage.h"
#include "CarrierTypes.h"

class ElaPushButton;
class ElaLineEdit;
class QLabel;
class QTabWidget;

namespace carrier {

class ImageCarrierPage : public ToolPage {
    Q_OBJECT
public:
    explicit ImageCarrierPage(QWidget* parent = nullptr);
    ~ImageCarrierPage() override = default;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    // Pack mode slots
    void chooseCoverImage();
    void choosePayloadFile();
    void packCarrier();

    // Unpack mode slots
    void chooseInspectFile();
    void inspectFile(const QString& path);
    void extractPayloadAction();
    void extractCleanImageAction();

    void clearAll();

private:
    void retranslate();
    void updatePackButtonState();

    QLabel* m_title = nullptr;
    QLabel* m_hint = nullptr;

    QTabWidget* m_tabWidget = nullptr;

    // Pack Mode widgets
    QWidget* m_packTab = nullptr;
    QLabel* m_coverStepLabel = nullptr;
    ElaLineEdit* m_coverEdit = nullptr;
    ElaPushButton* m_coverBrowseBtn = nullptr;
    QLabel* m_coverPreview = nullptr;

    QLabel* m_payloadStepLabel = nullptr;
    ElaLineEdit* m_payloadEdit = nullptr;
    ElaPushButton* m_payloadBrowseBtn = nullptr;
    QLabel* m_payloadInfoLabel = nullptr;

    ElaPushButton* m_packBtn = nullptr;
    QLabel* m_packStatusLabel = nullptr;

    // Unpack Mode widgets
    QWidget* m_unpackTab = nullptr;
    QLabel* m_inspectStepLabel = nullptr;
    ElaLineEdit* m_inspectEdit = nullptr;
    ElaPushButton* m_inspectBrowseBtn = nullptr;
    QLabel* m_inspectPreview = nullptr;
    QWidget* m_inspectResult = nullptr;
    QWidget* m_unpackActions = nullptr;

    QLabel* m_analysisSummaryLabel = nullptr;
    QLabel* m_imageInfoLabel = nullptr;
    QLabel* m_payloadInfoUnpackLabel = nullptr;

    ElaPushButton* m_extractPayloadBtn = nullptr;
    ElaPushButton* m_extractCleanImageBtn = nullptr;
    QLabel* m_unpackStatusLabel = nullptr;

    CarrierAnalysisResult m_currentAnalysis;
};

} // namespace carrier
