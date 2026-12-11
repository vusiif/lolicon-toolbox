#pragma once

#include "tool/ToolPage.h"
#include "KMapTypes.h"
#include <vector>

class ElaPushButton;
class ElaComboBox;
class ElaLineEdit;
class ElaPlainTextEdit;
class QLabel;
class QTabWidget;

namespace kmap {

class KMapView;

class KMapPage : public ToolPage {
    Q_OBJECT

public:
    explicit KMapPage(QWidget* parent = nullptr);
    ~KMapPage() override = default;

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onVarCountChanged(int index);
    void onCellChanged(int minterm, CellState state);
    void solveKMap();
    void applyMintermList();
    void applyExpression();
    void clearAllCells();
    void fillAllOnes();
    void loadCornerWrapExample();
    void loadRandomExample();
    void copySop();
    void copyPos();
    void copyVerilog();
    void copyC();

private:
    void retranslate();
    void updateStatsLabel();
    void updateMintermInputsFromGrid();

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QLabel* m_varLabel{nullptr};
    QLabel* m_mintermsLabel{nullptr};
    QLabel* m_dontCaresLabel{nullptr};
    QLabel* m_exprLabel{nullptr};
    QLabel* m_gridHeader{nullptr};
    QLabel* m_resHeader{nullptr};
    QLabel* m_sopHeading{nullptr};
    QLabel* m_posHeading{nullptr};
    QLabel* m_verilogHeading{nullptr};
    QLabel* m_cHeading{nullptr};

    // Controls
    ElaComboBox* m_varCountCombo{nullptr};
    ElaPushButton* m_clearBtn{nullptr};
    ElaPushButton* m_fillOnesBtn{nullptr};
    ElaPushButton* m_cornerExampleBtn{nullptr};
    ElaPushButton* m_randomBtn{nullptr};

    // Tabs for alternative inputs
    QTabWidget* m_inputTabs{nullptr};
    ElaLineEdit* m_mintermsEdit{nullptr};
    ElaLineEdit* m_dontCaresEdit{nullptr};
    ElaPushButton* m_applyMintermsBtn{nullptr};

    ElaLineEdit* m_exprEdit{nullptr};
    ElaPushButton* m_applyExprBtn{nullptr};

    // Interactive Map
    KMapView* m_kmapView{nullptr};

    // Results
    ElaPlainTextEdit* m_sopResult{nullptr};
    ElaPlainTextEdit* m_posResult{nullptr};
    ElaPlainTextEdit* m_verilogResult{nullptr};
    ElaPlainTextEdit* m_cResult{nullptr};
    QLabel* m_statsLabel{nullptr};

    ElaPushButton* m_copySopBtn{nullptr};
    ElaPushButton* m_copyPosBtn{nullptr};
    ElaPushButton* m_copyVerilogBtn{nullptr};
    ElaPushButton* m_copyCBtn{nullptr};

    KMapSolution m_solution;
};

} // namespace kmap
