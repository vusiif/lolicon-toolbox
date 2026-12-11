#pragma once

#include "tool/ToolPage.h"
#include "PrismTypes.h"
#include <QImage>

class ElaPushButton;
class ElaComboBox;
class ElaSlider;
class ElaSpinBox;
class QBoxLayout;
class QLabel;
class QTimer;

namespace prism {

class PrismPreviewCanvas;

class PrismTankPage : public ToolPage {
    Q_OBJECT

public:
    explicit PrismTankPage(QWidget* parent = nullptr);
    ~PrismTankPage() override = default;

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void chooseImageA();
    void chooseImageB();
    void swapImages();
    void generatePrism();
    void savePrismImage();
    void copyToClipboard();
    void updateGratingFromUi();
    void updateContrastFromUi();

private:
    void retranslate();
    void updateControlsState();
    void loadImageA(const QString& path);
    void loadImageB(const QString& path);

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QBoxLayout* m_workspaceLayout{nullptr};

    // Sources
    QLabel* m_titleA{nullptr};
    QLabel* m_titleB{nullptr};
    QLabel* m_previewA{nullptr};
    QLabel* m_previewB{nullptr};
    QLabel* m_infoA{nullptr};
    QLabel* m_infoB{nullptr};
    ElaPushButton* m_browseBtnA{nullptr};
    ElaPushButton* m_browseBtnB{nullptr};
    ElaPushButton* m_swapBtn{nullptr};

    // Synthesis Options
    QLabel* m_modeLabel{nullptr};
    QLabel* m_pitchLabel{nullptr};
    QLabel* m_alignLabel{nullptr};
    QLabel* m_blurLabel{nullptr};
    QLabel* m_weightLabel{nullptr};
    ElaComboBox* m_modeCombo{nullptr};
    ElaComboBox* m_alignCombo{nullptr};
    ElaComboBox* m_pitchCombo{nullptr};
    ElaSlider* m_blurSlider{nullptr};
    QLabel* m_blurValLabel{nullptr};
    ElaSlider* m_weightSlider{nullptr};
    QLabel* m_weightValLabel{nullptr};
    QWidget* m_freqContainer{nullptr};

    ElaPushButton* m_generateBtn{nullptr};

    // Preview and Revealer
    PrismPreviewCanvas* m_previewCanvas{nullptr};
    QLabel* m_phaseLabel{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QLabel* m_contrastLabel{nullptr};
    QLabel* m_gammaLabel{nullptr};
    ElaPushButton* m_toggleGratingBtn{nullptr};
    ElaPushButton* m_revealABtn{nullptr};
    ElaPushButton* m_revealBBtn{nullptr};
    ElaSlider* m_phaseSlider{nullptr};
    QLabel* m_phaseValLabel{nullptr};
    ElaSlider* m_zoomSlider{nullptr};
    QLabel* m_zoomValLabel{nullptr};

    // Community Dark/Light Steganography Revealer
    ElaPushButton* m_toggleContrastBtn{nullptr};
    ElaSlider* m_contrastSlider{nullptr};
    QLabel* m_contrastValLabel{nullptr};
    ElaSlider* m_gammaSlider{nullptr};
    QLabel* m_gammaValLabel{nullptr};
    ElaPushButton* m_invertBtn{nullptr};
    ElaPushButton* m_thresholdBtn{nullptr};
    QWidget* m_contrastContainer{nullptr};

    ElaPushButton* m_saveBtn{nullptr};
    ElaPushButton* m_copyBtn{nullptr};
    QLabel* m_statusLabel{nullptr};

    QImage m_imageA;
    QImage m_imageB;
    QImage m_prismImg;
};

} // namespace prism
