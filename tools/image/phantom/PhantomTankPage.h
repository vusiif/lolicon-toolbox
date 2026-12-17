#pragma once

#include "tool/ToolPage.h"
#include "PhantomTypes.h"
#include <QImage>

class ElaPushButton;
class ElaComboBox;
class ElaSlider;
class QBoxLayout;
class QLabel;
class QTimer;

namespace phantom {

class PhantomPreviewCanvas;

class PhantomTankPage : public ToolPage {
    Q_OBJECT

public:
    explicit PhantomTankPage(QWidget* parent = nullptr);
    ~PhantomTankPage() override = default;

    void onDeactivated() override;

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void chooseSurfaceImage();
    void chooseHiddenImage();
    void swapImages();
    void generatePhantom();
    void savePhantomImage();
    void copyToClipboard();
    void onAutoOptimizeClicked();
    void toggleFadeAnimation();
    void onFadeTimerTick();

private:
    void retranslate();
    void updateControlsState();
    void loadSurfaceImage(const QString& path);
    void loadHiddenImage(const QString& path);

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QBoxLayout* m_workspaceLayout{nullptr};

    QLabel* m_surfaceTitleLabel{nullptr};
    QLabel* m_hiddenTitleLabel{nullptr};
    QLabel* m_surfacePreview{nullptr};
    QLabel* m_hiddenPreview{nullptr};
    QLabel* m_surfaceInfoLabel{nullptr};
    QLabel* m_hiddenInfoLabel{nullptr};
    ElaPushButton* m_surfaceBrowseBtn{nullptr};
    ElaPushButton* m_hiddenBrowseBtn{nullptr};
    ElaPushButton* m_swapBtn{nullptr};

    QLabel* m_modeLabel{nullptr};
    QLabel* m_alignLabel{nullptr};
    QLabel* m_sizeLabel{nullptr};
    QLabel* m_whiteMinLabel{nullptr};
    QLabel* m_blackMaxLabel{nullptr};
    QLabel* m_surfaceBriLabel{nullptr};
    QLabel* m_surfaceConLabel{nullptr};
    QLabel* m_hiddenBriLabel{nullptr};
    QLabel* m_hiddenConLabel{nullptr};
    QLabel* m_bgBrightnessLabel{nullptr};

    ElaComboBox* m_modeCombo{nullptr};
    ElaComboBox* m_alignCombo{nullptr};
    ElaComboBox* m_sizeCombo{nullptr};

    ElaSlider* m_whiteMinSlider{nullptr};
    QLabel* m_whiteMinValLabel{nullptr};
    ElaSlider* m_blackMaxSlider{nullptr};
    QLabel* m_blackMaxValLabel{nullptr};

    ElaSlider* m_surfaceBriSlider{nullptr};
    QLabel* m_surfaceBriValLabel{nullptr};
    ElaSlider* m_surfaceConSlider{nullptr};
    QLabel* m_surfaceConValLabel{nullptr};

    ElaSlider* m_hiddenBriSlider{nullptr};
    QLabel* m_hiddenBriValLabel{nullptr};
    ElaSlider* m_hiddenConSlider{nullptr};
    QLabel* m_hiddenConValLabel{nullptr};

    ElaPushButton* m_autoTuneBtn{nullptr};
    ElaPushButton* m_generateBtn{nullptr};

    PhantomPreviewCanvas* m_previewCanvas{nullptr};
    ElaSlider* m_bgSlider{nullptr};
    QLabel* m_bgValLabel{nullptr};
    ElaPushButton* m_bgWhiteBtn{nullptr};
    ElaPushButton* m_bgBlackBtn{nullptr};
    ElaPushButton* m_bgGridBtn{nullptr};
    ElaPushButton* m_fadeAnimBtn{nullptr};

    ElaPushButton* m_saveBtn{nullptr};
    ElaPushButton* m_copyBtn{nullptr};
    QLabel* m_statusLabel{nullptr};

    QImage m_surfaceImg;
    QImage m_hiddenImg;
    QImage m_phantomImg;

    QTimer* m_fadeTimer{nullptr};
    int m_fadeDirection{3};
};

} // namespace phantom
