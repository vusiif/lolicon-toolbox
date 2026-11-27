#pragma once
#include "tool/ToolPage.h"
#include "PdfExtractorTypes.h"
#include <QFutureWatcher>
#include <memory>
#include <atomic>

class ElaPushButton;
class ElaLineEdit;
class ElaSpinBox;
class ElaProgressBar;
class QLabel;
class QGridLayout;
class QScrollArea;

namespace pdfextract {

class PdfImageExtractorPage : public ToolPage {
    Q_OBJECT
public:
    explicit PdfImageExtractorPage(QWidget* parent = nullptr);
    ~PdfImageExtractorPage() override;

    void onDeactivated() override;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void chooseFile();
    void startScan();
    void cancelOperation();
    void clearAll();
    void selectAll(bool select);
    void invertSelection();
    void exportSelected();
    void onScanFinished();
    void onExportFinished();

private:
    void retranslate();
    void refreshControls();
    void rebuildGrid();
    void clearGrid();
    void layoutGallery(int viewportWidth);
    void updateSelectedCount();

    // Header & input controls
    QLabel* m_title = nullptr;
    QLabel* m_hint = nullptr;
    ElaLineEdit* m_pathEdit = nullptr;
    ElaPushButton* m_browseBtn = nullptr;
    ElaPushButton* m_scanBtn = nullptr;
    ElaPushButton* m_cancelBtn = nullptr;
    ElaPushButton* m_clearBtn = nullptr;

    // Filtering & selection options
    QLabel* m_minDimLabel = nullptr;
    ElaSpinBox* m_minDimSpin = nullptr;
    ElaPushButton* m_selectAllBtn = nullptr;
    ElaPushButton* m_selectNoneBtn = nullptr;
    ElaPushButton* m_invertSelectBtn = nullptr;

    // Status & progress
    QLabel* m_statusLabel = nullptr;
    ElaProgressBar* m_progressBar = nullptr;

    // Card grid view
    QWidget* m_gridContainer = nullptr;
    QWidget* m_galleryViewport = nullptr;
    QGridLayout* m_gridLayout = nullptr;
    QList<QWidget*> m_imageCards;
    int m_gridColumns = 0;

    // Export action
    ElaPushButton* m_exportBtn = nullptr;

    // State & Async
    QString m_currentPdfPath;
    ScanResult m_scanResult;
    ExtractionResult m_exportResult;
    Cancellation m_cancelToken;
    bool m_isScanning = false;
    bool m_isExporting = false;

    QFutureWatcher<ScanResult> m_scanWatcher;
    QFutureWatcher<ExtractionResult> m_exportWatcher;
};

} // namespace pdfextract
