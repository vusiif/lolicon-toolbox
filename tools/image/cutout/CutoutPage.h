#pragma once

#include "tool/ToolPage.h"
#include "CutoutEngine.h"
#include <QFutureWatcher>
#include <atomic>
#include <memory>

class ElaComboBox;
class ElaPushButton;
class ElaSlider;
class QBoxLayout;
class QCheckBox;
class QFrame;
class QLabel;
class QTimer;

namespace cutout {

class CutoutCanvas;

class CutoutPage : public ToolPage {
    Q_OBJECT
public:
    explicit CutoutPage(QWidget* parent = nullptr);
    ~CutoutPage() override;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void openImage();
    void saveImage();
    void copyToClipboard();
    void processCutout();
    void onCanvasClicked(const QPoint& pt);
    void pickKeyColor();
    void pickBgColor();

private:
    void setupUI(QWidget* content);
    void applyPreset(const QString& presetName);
    void loadImageFromPath(const QString& path);
    void scheduleCutout();
    void updateSwatches();
    void updateStatLabel();
    void retranslate();

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QBoxLayout* m_workspaceLayout{nullptr};

    ElaPushButton* m_openBtn{nullptr};
    ElaPushButton* m_saveBtn{nullptr};
    ElaPushButton* m_copyBtn{nullptr};
    QLabel* m_presetsLabel{nullptr};
    ElaPushButton* m_pWhiteBtn{nullptr};
    ElaPushButton* m_pIdBlueBtn{nullptr};
    ElaPushButton* m_pIdRedBtn{nullptr};
    ElaPushButton* m_pGreenBtn{nullptr};

    QLabel* m_modeLabel{nullptr};
    QLabel* m_keyColorLabel{nullptr};
    ElaPushButton* m_pickKeyBtn{nullptr};
    QLabel* m_metricLabel{nullptr};

    QLabel* m_toleranceLabel{nullptr};
    QLabel* m_featherLabel{nullptr};
    QLabel* m_bgReplacementLabel{nullptr};

    QLabel* m_cvsHeaderLabel{nullptr};

    CutoutCanvas* m_canvas{nullptr};

    ElaComboBox* m_modeCombo{nullptr};
    ElaComboBox* m_metricCombo{nullptr};
    ElaSlider* m_toleranceSlider{nullptr};
    QLabel* m_toleranceValLabel{nullptr};
    ElaSlider* m_featherSlider{nullptr};
    QLabel* m_featherValLabel{nullptr};

    QFrame* m_keyColorBox{nullptr};
    QColor m_keyColor{Qt::white};

    ElaComboBox* m_bgReplacementCombo{nullptr};
    QFrame* m_bgColorBox{nullptr};
    QColor m_replacementColor{Qt::transparent};

    QCheckBox* m_invertCheck{nullptr};
    QLabel* m_statLabel{nullptr};

    QImage m_sourceImage;
    QImage m_resultImage;
    QPoint m_seedPoint{0, 0};
    CutoutResult m_lastResult;
    int m_lastWidth{0};
    int m_lastHeight{0};
    bool m_hasResult{false};
    int m_lastBgIndex{0};

    QTimer* m_debounceTimer{nullptr};
    QFutureWatcher<CutoutResult>* m_processWatcher{nullptr};
    std::shared_ptr<std::atomic_bool> m_cancelToken;
    quint64 m_processRevision{0};
    quint64 m_pendingRevision{0};
};

} // namespace cutout
