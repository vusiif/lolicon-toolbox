#pragma once

#include "tool/ToolPage.h"
#include "UrlTypes.h"

class ElaPushButton;
class ElaLineEdit;
class ElaPlainTextEdit;
class QLabel;
class QTableWidget;

namespace urlcodec {

class UrlPage : public ToolPage {
    Q_OBJECT

public:
    explicit UrlPage(QWidget* parent = nullptr);
    ~UrlPage() override = default;

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onDecodeClicked();
    void onEncodeClicked();
    void onRecursiveDecodeClicked();
    void onClearClicked();
    void onPresetClicked(const QString& sample);
    void onCopyDecodedClicked();
    void onCopyParamClicked();

private:
    void retranslate();
    void runAnalysis(const QString& text);

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};

    // Inputs
    ElaPlainTextEdit* m_inputEdit{nullptr};
    ElaPushButton* m_decodeBtn{nullptr};
    ElaPushButton* m_encodeBtn{nullptr};
    ElaPushButton* m_recursiveBtn{nullptr};
    ElaPushButton* m_clearBtn{nullptr};

    // Presets
    ElaPushButton* m_preset1Btn{nullptr};
    ElaPushButton* m_preset2Btn{nullptr};
    ElaPushButton* m_preset3Btn{nullptr};

    // Decoded Result
    ElaPlainTextEdit* m_outputEdit{nullptr};
    QLabel* m_depthLabel{nullptr};
    ElaPushButton* m_copyDecodedBtn{nullptr};

    // Charset Recovery Row
    QLabel* m_utf8Label{nullptr};
    QLabel* m_gbkLabel{nullptr};
    QLabel* m_big5Label{nullptr};
    QLabel* m_shiftJisLabel{nullptr};

    // URL Query parameters table
    QTableWidget* m_paramTable{nullptr};

    UrlAnalysisResult m_lastResult;
};

} // namespace urlcodec
