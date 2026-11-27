#pragma once

#include "tool/ToolPage.h"
#include "CircuitCalculator.h"

class ElaComboBox;
class ElaLineEdit;
class ElaPushButton;
class QLabel;
class QTabWidget;
class QTableWidget;

namespace circuit {

class CircuitPage : public ToolPage {
    Q_OBJECT
public:
    explicit CircuitPage(QWidget* parent = nullptr);
    ~CircuitPage() override = default;

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void calculateParallel();
    void calculateTwoResistors();
    void calculateReactance();
    void calculateResonance();

private:
    void setupParallelTab(QWidget* tab);
    void setupReactanceTab(QWidget* tab);
    void setupResonanceTab(QWidget* tab);
    void retranslate();

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QTabWidget* m_tabWidget{nullptr};

    // Parallel Tab
    QLabel* m_twoFastHeader{nullptr};
    QLabel* m_twoR1Label{nullptr};
    QLabel* m_twoR2Label{nullptr};
    QLabel* m_twoEqLabel{nullptr};
    ElaLineEdit* m_twoR1Edit{nullptr};
    ElaLineEdit* m_twoR2Edit{nullptr};
    QLabel* m_twoReqLabel{nullptr};

    QLabel* m_multiHeader{nullptr};
    ElaLineEdit* m_parallelResistorsEdit{nullptr};
    QLabel* m_voltageLabel{nullptr};
    ElaLineEdit* m_voltageEdit{nullptr};
    QLabel* m_voltageUnitLabel{nullptr};
    QLabel* m_presetsLabel{nullptr};
    QLabel* m_resHeaderLabel{nullptr};
    ElaPushButton* m_copyReqBtn{nullptr};

    QLabel* m_reqHeaderLabel{nullptr};
    QLabel* m_reqLabel{nullptr};
    QLabel* m_condHeaderLabel{nullptr};
    QLabel* m_conductanceLabel{nullptr};
    QLabel* m_currHeaderLabel{nullptr};
    QLabel* m_totalCurrentLabel{nullptr};
    QLabel* m_powerHeaderLabel{nullptr};
    QLabel* m_totalPowerLabel{nullptr};
    QTableWidget* m_branchTable{nullptr};

    // Reactance Tab
    QLabel* m_reactInHeader{nullptr};
    QLabel* m_reactFreqLabel{nullptr};
    QLabel* m_reactCapLabel{nullptr};
    QLabel* m_reactIndLabel{nullptr};
    ElaLineEdit* m_reactFreqEdit{nullptr};
    ElaLineEdit* m_reactCapEdit{nullptr};
    ElaLineEdit* m_reactIndEdit{nullptr};
    QLabel* m_reactPresetsLabel{nullptr};
    ElaPushButton* m_m50Btn{nullptr};
    ElaPushButton* m_a1kBtn{nullptr};
    ElaPushButton* m_rfBtn{nullptr};
    QLabel* m_reactResHeader{nullptr};
    QLabel* m_xcHeaderLabel{nullptr};
    QLabel* m_xlHeaderLabel{nullptr};
    QLabel* m_netXHeaderLabel{nullptr};
    QLabel* m_xcLabel{nullptr};
    QLabel* m_xlLabel{nullptr};
    QLabel* m_netXLabel{nullptr};
    QLabel* m_natureLabel{nullptr};

    // Resonance Tab
    QLabel* m_resTargetHeader{nullptr};
    ElaComboBox* m_resSolveTargetCombo{nullptr};
    QLabel* m_resFreqLabel{nullptr};
    QLabel* m_resIndLabel{nullptr};
    QLabel* m_resCapLabel{nullptr};
    ElaLineEdit* m_resFreqEdit{nullptr};
    ElaLineEdit* m_resIndEdit{nullptr};
    ElaLineEdit* m_resCapEdit{nullptr};
    QLabel* m_resResHeader{nullptr};
    ElaPushButton* m_copyResBtn{nullptr};
    QLabel* m_resTargetResultLabel{nullptr};
    QLabel* m_resZ0HeaderLabel{nullptr};
    QLabel* m_resZ0Label{nullptr};
    QLabel* m_resFormulaHeaderLabel{nullptr};
    QLabel* m_resSummaryLabel{nullptr};
};

} // namespace circuit
