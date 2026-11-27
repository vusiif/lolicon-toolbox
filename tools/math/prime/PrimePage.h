#pragma once

#include "tool/ToolPage.h"
#include "PrimeTypes.h"

class ElaPushButton;
class ElaLineEdit;
class ElaPlainTextEdit;
class QBoxLayout;
class QLabel;
class QResizeEvent;

namespace prime {

class PrimePage : public ToolPage {
    Q_OBJECT

public:
    explicit PrimePage(QWidget* parent = nullptr);
    ~PrimePage() override = default;

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onAnalyzeClicked();
    void onPrevPrimeClicked();
    void onNextPrimeClicked();
    void onPresetClicked(const QString& val);
    void onCopyFactorsClicked();
    void onCopyDivisorsClicked();

private:
    void retranslate();
    void runAnalysis(uint64_t n);

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QBoxLayout* m_inputLayout{nullptr};

    // Inputs
    QLabel* m_inputHeader{nullptr};
    ElaLineEdit* m_inputEdit{nullptr};
    ElaPushButton* m_analyzeBtn{nullptr};

    // Presets
    QLabel* m_presetsLabel{nullptr};
    ElaPushButton* m_preset1Btn{nullptr};
    ElaPushButton* m_preset2Btn{nullptr};
    ElaPushButton* m_preset3Btn{nullptr};
    ElaPushButton* m_preset4Btn{nullptr};

    // Adjacent primes
    ElaPushButton* m_prevPrimeBtn{nullptr};
    ElaPushButton* m_nextPrimeBtn{nullptr};

    // Results
    QLabel* m_statusBadge{nullptr};
    QLabel* m_formattedNumberLabel{nullptr};
    QLabel* m_factorTitle{nullptr};
    ElaPlainTextEdit* m_factorsView{nullptr};
    QLabel* m_divisorTitle{nullptr};
    QLabel* m_statsLabel{nullptr};
    ElaPlainTextEdit* m_divisorsView{nullptr};
    QLabel* m_timeLabel{nullptr};

    ElaPushButton* m_copyFactorsBtn{nullptr};
    ElaPushButton* m_copyDivisorsBtn{nullptr};

    PrimeAnalysisResult m_lastResult;
};

} // namespace prime
