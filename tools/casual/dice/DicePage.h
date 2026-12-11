#pragma once

#include "tool/ToolPage.h"
#include "DiceTypes.h"
#include <vector>

class ElaPushButton;
class ElaSpinBox;
class ElaLineEdit;
class ElaPlainTextEdit;
class QLabel;
class QTableWidget;

namespace dice {

class DiceDisplayWidget;

class DicePage : public ToolPage {
    Q_OBJECT

public:
    explicit DicePage(QWidget* parent = nullptr);
    ~DicePage() override = default;

protected:
    void changeEvent(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void onRollClicked();
    void onResetClicked();
    void onPresetClicked(int sides);
    void onQuickCountClicked(int count);
    void onFormulaReturnPressed();
    void onCopyResultClicked();
    void onClearHistoryClicked();

private:
    void retranslate();
    void executeRoll(int count, int sides, int modifier);
    void updateResultsView(const RollBatch& batch);
    void addHistoryEntry(const RollBatch& batch);

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QLabel* m_presetTitle{nullptr};
    QLabel* m_countLabel{nullptr};
    QLabel* m_sidesLabel{nullptr};
    QLabel* m_modLabel{nullptr};
    QLabel* m_formulaLabel{nullptr};
    QLabel* m_resTitle{nullptr};
    QLabel* m_histTitle{nullptr};

    // Quick presets
    ElaPushButton* m_d2Btn{nullptr};
    ElaPushButton* m_d4Btn{nullptr};
    ElaPushButton* m_d6Btn{nullptr};
    ElaPushButton* m_d8Btn{nullptr};
    ElaPushButton* m_d10Btn{nullptr};
    ElaPushButton* m_d12Btn{nullptr};
    ElaPushButton* m_d20Btn{nullptr};
    ElaPushButton* m_d100Btn{nullptr};

    // Inputs
    ElaSpinBox* m_countSpinBox{nullptr};
    ElaSpinBox* m_sidesSpinBox{nullptr};
    ElaSpinBox* m_modSpinBox{nullptr};
    ElaLineEdit* m_formulaEdit{nullptr};

    // Action buttons
    ElaPushButton* m_rollBtn{nullptr};
    ElaPushButton* m_resetBtn{nullptr};

    // Results Display
    QLabel* m_totalDisplayLabel{nullptr};
    ElaPlainTextEdit* m_formulaDisplay{nullptr};
    QLabel* m_statsDisplayLabel{nullptr};
    ElaPushButton* m_copyResultBtn{nullptr};

    DiceDisplayWidget* m_diceCanvas{nullptr};

    // History
    QTableWidget* m_historyTable{nullptr};
    ElaPushButton* m_clearHistoryBtn{nullptr};

    RollBatch m_lastBatch;
};

} // namespace dice
