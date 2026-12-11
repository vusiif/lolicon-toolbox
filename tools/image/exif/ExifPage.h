#pragma once
#include "tool/ToolPage.h"
#include "ExifTypes.h"

#include <QList>

class QTabWidget;
class ElaLineEdit;
class ElaPushButton;
class QLabel;
class QTableWidget;
class QFrame;
class QBoxLayout;

namespace exif_tool {

class ExifPage : public ToolPage {
    Q_OBJECT
public:
    explicit ExifPage(QWidget* parent = nullptr);
    ~ExifPage() override = default;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onBrowseSingleImage();
    void onInspectPath(const QString& path);
    void onCopyGps();
    void onOpenMap();
    void onStripSingleImage();
    void onFilterRawTags(const QString& keyword);

    // Batch slots
    void onAddBatchFiles();
    void onClearBatch();
    void onBrowseBatchDir();
    void onRunBatchStrip();

private:
    void setupSingleTab();
    void setupBatchTab();
    void retranslateUi();
    void displayMetadata(const ExifMetadata& meta);
    void updateMetadataCards(const ExifMetadata& meta);
    void addBatchFiles(const QStringList& paths);

    QTabWidget* m_tabWidget = nullptr;

    // Header
    QLabel* m_title = nullptr;
    QLabel* m_hint = nullptr;

    // --- Tab 1: Single Inspection & Strip ---
    QWidget* m_singleTab = nullptr;
    ElaLineEdit* m_pathEdit = nullptr;
    ElaPushButton* m_browseBtn = nullptr;

    // Preview and Summary
    QLabel* m_previewImage = nullptr;
    QLabel* m_fileInfoLabel = nullptr;
    QBoxLayout* m_overviewLayout = nullptr;
    QBoxLayout* m_rawToolsLayout = nullptr;

    // Cards
    QFrame* m_gpsCard = nullptr;
    QLabel* m_gpsTitleLabel = nullptr;
    QLabel* m_gpsCoordsLabel = nullptr;
    QLabel* m_gpsAltitudeLabel = nullptr;
    QLabel* m_gpsTimeLabel = nullptr;
    ElaPushButton* m_copyGpsBtn = nullptr;
    ElaPushButton* m_openMapBtn = nullptr;

    QFrame* m_cameraCard = nullptr;
    QLabel* m_cameraTitleLabel = nullptr;
    QLabel* m_deviceLabel = nullptr;
    QLabel* m_lensLabel = nullptr;
    QLabel* m_paramsLabel = nullptr;
    QLabel* m_softwareLabel = nullptr;

    QFrame* m_timeCard = nullptr;
    QLabel* m_timeTitleLabel = nullptr;
    QLabel* m_timeOriginalLabel = nullptr;
    QLabel* m_timeDigitizedLabel = nullptr;
    QLabel* m_timeFileLabel = nullptr;

    // Action
    ElaPushButton* m_stripSingleBtn = nullptr;
    QLabel* m_singleStatusLabel = nullptr;

    // Raw Metadata Table
    QLabel* m_rawTableTitle = nullptr;
    ElaLineEdit* m_rawFilterEdit = nullptr;
    QTableWidget* m_rawTable = nullptr;

    ExifMetadata m_currentMeta;

    // --- Tab 2: Batch Strip ---
    QWidget* m_batchTab = nullptr;
    ElaPushButton* m_addBatchBtn = nullptr;
    ElaPushButton* m_clearBatchBtn = nullptr;
    ElaLineEdit* m_batchOutputDirEdit = nullptr;
    ElaPushButton* m_browseBatchDirBtn = nullptr;
    ElaPushButton* m_runBatchBtn = nullptr;
    QLabel* m_batchStatusLabel = nullptr;
    QTableWidget* m_batchTable = nullptr;

    struct BatchRowState {
        bool hasGps = false;
        enum class Status { Ready, Stripped, Failed } status = Status::Ready;
        qint64 savedBytes = 0;
    };

    QStringList m_batchFilePaths;
    QList<BatchRowState> m_batchRows;
    int m_batchLastSuccessCount = -1;
};

} // namespace exif_tool
