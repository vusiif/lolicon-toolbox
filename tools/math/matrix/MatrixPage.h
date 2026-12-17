#pragma once

#include "tool/ToolPage.h"
#include "MatrixMath.h"
#include <QFutureWatcher>
#include <atomic>
#include <memory>

class ElaComboBox;
class ElaPushButton;
class ElaSpinBox;
class ElaPlainTextEdit;
class QBoxLayout;
class QLabel;
class QResizeEvent;
class QTabWidget;
class QTimer;

namespace matrix {

class MatrixPage : public ToolPage {
    Q_OBJECT
public:
    explicit MatrixPage(QWidget* parent = nullptr);
    ~MatrixPage() override;

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void analyzeMatrixA();
    void computeArithmetic(const QString& op);
    void solveSystem();

private:
    void setupSingleMatrixTab(QWidget* tab);
    void setupArithmeticTab(QWidget* tab);
    void setupSolverTab(QWidget* tab);
    void applyAnalysisResult(const MatrixAnalysis& an);
    void retranslate();

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QTabWidget* m_tabWidget{nullptr};
    QBoxLayout* m_matrixOutputs{nullptr};
    QBoxLayout* m_arithmeticInputs{nullptr};
    QBoxLayout* m_solverInputs{nullptr};

    // Single Matrix Tab
    QLabel* m_matrixAHeaderLabel{nullptr};
    ElaPushButton* m_pasteMatrixABtn{nullptr};
    QLabel* m_singlePresetsLabel{nullptr};
    ElaPlainTextEdit* m_matrixAEdit{nullptr};
    QLabel* m_detHeaderLabel{nullptr};
    QLabel* m_detLabel{nullptr};
    QLabel* m_traceHeaderLabel{nullptr};
    QLabel* m_traceLabel{nullptr};
    QLabel* m_rankHeaderLabel{nullptr};
    QLabel* m_rankLabel{nullptr};
    QLabel* m_symHeaderLabel{nullptr};
    QLabel* m_symLabel{nullptr};
    QLabel* m_eigenHeaderLabel{nullptr};
    QLabel* m_eigenLabel{nullptr};
    QLabel* m_invHeaderLabel{nullptr};
    ElaPushButton* m_invCopyBtn{nullptr};
    ElaPlainTextEdit* m_inverseDisplay{nullptr};
    QLabel* m_rrefHeaderLabel{nullptr};
    ElaPushButton* m_rrefCopyBtn{nullptr};
    ElaPlainTextEdit* m_rrefDisplay{nullptr};
    QLabel* m_transHeaderLabel{nullptr};
    ElaPushButton* m_transCopyBtn{nullptr};
    ElaPlainTextEdit* m_transposeDisplay{nullptr};

    // Arithmetic Tab
    QLabel* m_arithALabel{nullptr};
    QLabel* m_arithBLabel{nullptr};
    ElaPlainTextEdit* m_arithAEdit{nullptr};
    ElaPlainTextEdit* m_arithBEdit{nullptr};
    ElaPushButton* m_arithAddBtn{nullptr};
    ElaPushButton* m_arithSubBtn{nullptr};
    ElaPushButton* m_arithMulBtn{nullptr};
    ElaPushButton* m_arithA2Btn{nullptr};
    ElaPushButton* m_arithB2Btn{nullptr};
    QLabel* m_arithResHeader{nullptr};
    ElaPushButton* m_arithCopyBtn{nullptr};
    ElaPlainTextEdit* m_arithResultEdit{nullptr};
    QLabel* m_arithStatusLabel{nullptr};

    // Linear System Tab
    QLabel* m_solverALabel{nullptr};
    QLabel* m_solverBLabel{nullptr};
    ElaPlainTextEdit* m_solverAEdit{nullptr};
    ElaPlainTextEdit* m_solverBEdit{nullptr};
    ElaPushButton* m_solveBtn{nullptr};
    ElaPushButton* m_pUniqueBtn{nullptr};
    ElaPushButton* m_pInfBtn{nullptr};
    ElaPushButton* m_pNoneBtn{nullptr};
    QLabel* m_solverResHeader{nullptr};
    ElaPushButton* m_solverCopyBtn{nullptr};
    QLabel* m_solverStatusLabel{nullptr};
    QLabel* m_solverResultLabel{nullptr};

    struct AnalysisRunResult {
        quint64 revision{0};
        MatrixAnalysis analysis;
    };

    QTimer* m_analyzeDebounceTimer{nullptr};
    QFutureWatcher<AnalysisRunResult>* m_analyzeWatcher{nullptr};
    std::shared_ptr<std::atomic<quint64>> m_analyzeGeneration{std::make_shared<std::atomic<quint64>>(0)};
    quint64 m_analyzeRevision{0};
    QString m_lastArithmeticOp{QStringLiteral("add")};
};

} // namespace matrix
