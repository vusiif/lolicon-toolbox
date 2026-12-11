#include "KMapPage.h"
#include "KMapSolver.h"
#include "KMapView.h"
#include "UiTheme.h"

#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTextOption>
#include <QVBoxLayout>

namespace kmap {

KMapPage::KMapPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("kmapPage");

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setObjectName("kmapScroll");
    ui::styleToolScrollArea(scroll);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(20, 20, 20, 20);
    contentLayout->setSpacing(16);

    // Title & Hint
    m_title = ui::label(tr("Karnaugh Map"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("Simplify Boolean functions of 2–6 variables and inspect logic groups."),
                       10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Controls Card: Variable count & Quick Presets
    auto* ctrlCard = new QFrame(content);
    ui::styleCard(ctrlCard);
    auto* ctrlCardLayout = new QVBoxLayout(ctrlCard);
    ctrlCardLayout->setContentsMargins(14, 12, 14, 12);
    ctrlCardLayout->setSpacing(10);

    m_varLabel = ui::label(tr("Variable Count:"), 10, ui::Tone::Primary, ctrlCard);

    m_varCountCombo = new ElaComboBox(ctrlCard);
    m_varCountCombo->setObjectName("kmapVariables");
    m_varCountCombo->setMinimumContentsLength(14);
    m_varCountCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_varCountCombo->addItem(tr("2 Variables (A, B)"));
    m_varCountCombo->addItem(tr("3 Variables (A, B, C)"));
    m_varCountCombo->addItem(tr("4 Variables (A, B, C, D)"));
    m_varCountCombo->addItem(tr("5 Variables (A, B, C, D, E)"));
    m_varCountCombo->addItem(tr("6 Variables (A, B, C, D, E, F)"));
    m_varCountCombo->setCurrentIndex(2); // Default to 4 variables
    auto* variables = new QFormLayout;
    variables->setRowWrapPolicy(QFormLayout::WrapLongRows);
    variables->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_varLabel->setBuddy(m_varCountCombo);
    variables->addRow(m_varLabel, m_varCountCombo);
    ctrlCardLayout->addLayout(variables);

    m_clearBtn = new ElaPushButton(tr("Clear (All 0)"), ctrlCard);
    m_fillOnesBtn = new ElaPushButton(tr("Fill All 1s"), ctrlCard);
    m_cornerExampleBtn = new ElaPushButton(tr("Corner Wrap Preset (B'D')"), ctrlCard);
    m_randomBtn = new ElaPushButton(tr("Random Map"), ctrlCard);

    auto* actions = new ElaFlowLayout(0, 8, 6);
    actions->setIsAnimation(false);
    for (auto* button : {m_clearBtn, m_fillOnesBtn, m_cornerExampleBtn, m_randomBtn}) actions->addWidget(button);
    ctrlCardLayout->addLayout(actions);

    contentLayout->addWidget(ctrlCard);

    // Input Tabs Card: Minterm list & Boolean Expression
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(14, 12, 14, 12);
    inputCardLayout->setSpacing(10);

    m_inputTabs = new QTabWidget(inputCard);
    m_inputTabs->setObjectName("kmapInputTabs");
    ui::styleTabWidget(m_inputTabs);

    // Tab 1: Minterm & Don't care lists
    auto* mintermTab = new QWidget(m_inputTabs);
    auto* mintermTabLayout = new QFormLayout(mintermTab);
    mintermTabLayout->setContentsMargins(8, 8, 8, 8);
    mintermTabLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);
    mintermTabLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    mintermTabLayout->setHorizontalSpacing(10);
    mintermTabLayout->setVerticalSpacing(8);

    m_mintermsLabel = ui::label(tr("Minterms (1s):"), 9, ui::Tone::Primary, mintermTab);
    m_mintermsEdit = new ElaLineEdit(mintermTab);
    m_mintermsLabel->setBuddy(m_mintermsEdit);
    m_mintermsEdit->setPlaceholderText(tr("e.g. 0, 2, 8, 10 or 0 2 8 10"));

    m_dontCaresLabel = ui::label(tr("Don't Cares (X):"), 9, ui::Tone::Secondary, mintermTab);
    m_dontCaresEdit = new ElaLineEdit(mintermTab);
    m_dontCaresLabel->setBuddy(m_dontCaresEdit);
    m_dontCaresEdit->setPlaceholderText(tr("e.g. 5, 7, 13, 15"));

    m_applyMintermsBtn = new ElaPushButton(tr("Apply List to Grid"), mintermTab);
    ui::primaryButton(m_applyMintermsBtn);

    mintermTabLayout->addRow(m_mintermsLabel, m_mintermsEdit);
    mintermTabLayout->addRow(m_dontCaresLabel, m_dontCaresEdit);
    mintermTabLayout->addRow(m_applyMintermsBtn);

    m_inputTabs->addTab(mintermTab, tr("Minterms"));

    // Tab 2: Boolean Expression Parser
    auto* exprTab = new QWidget(m_inputTabs);
    auto* exprTabLayout = new QVBoxLayout(exprTab);
    exprTabLayout->setContentsMargins(8, 8, 8, 8);
    exprTabLayout->setSpacing(10);

    m_exprLabel = ui::label(tr("Boolean Expression:"), 9, ui::Tone::Primary, exprTab);
    m_exprEdit = new ElaLineEdit(exprTab);
    m_exprLabel->setBuddy(m_exprEdit);
    m_exprEdit->setPlaceholderText(tr("e.g. A'B + B C' D + ~A * C"));

    m_applyExprBtn = new ElaPushButton(tr("Parse Expression"), exprTab);
    ui::primaryButton(m_applyExprBtn);

    exprTabLayout->addWidget(m_exprLabel);
    exprTabLayout->addWidget(m_exprEdit);
    exprTabLayout->addWidget(m_applyExprBtn, 0, Qt::AlignLeft);

    m_inputTabs->addTab(exprTab, tr("Expression"));

    inputCardLayout->addWidget(m_inputTabs);

    // K-Map Interactive Grid Card
    auto* gridCard = new QFrame(content);
    ui::styleCard(gridCard);
    auto* gridCardLayout = new QVBoxLayout(gridCard);
    gridCardLayout->setContentsMargins(14, 14, 14, 14);
    gridCardLayout->setSpacing(10);

    m_gridHeader = ui::label(tr("Interactive Karnaugh Map Grid (Click cells to toggle: 0 → 1 → X → 0):"), 10, ui::Tone::Primary, gridCard);
    gridCardLayout->addWidget(m_gridHeader);

    m_kmapView = new KMapView(gridCard);
    m_kmapView->setObjectName("kmapBoard");
    gridCardLayout->addWidget(m_kmapView, 1);

    contentLayout->addWidget(gridCard);
    contentLayout->addWidget(inputCard);

    // Results & Export Card
    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultCardLayout = new QVBoxLayout(resultCard);
    resultCardLayout->setContentsMargins(14, 14, 14, 14);
    resultCardLayout->setSpacing(12);

    m_resHeader = ui::label(tr("Simplified Boolean Equations & Code Export:"), 11, ui::Tone::Primary, resultCard);
    resultCardLayout->addWidget(m_resHeader);

    const auto addResult = [resultCard, resultCardLayout](const QString& title, const QString& copyText,
                                                        const QString& name, QLabel*& headingLabel,
                                                        ElaPushButton*& copyButton) {
        auto* heading = new QHBoxLayout;
        headingLabel = ui::label(title, 9, ui::Tone::Secondary, resultCard);
        heading->addWidget(headingLabel, 1);
        copyButton = new ElaPushButton(copyText, resultCard);
        heading->addWidget(copyButton);
        resultCardLayout->addLayout(heading);

        auto* value = new ElaPlainTextEdit(resultCard);
        value->setObjectName(name);
        value->setFont(QFont("Consolas", 10));
        value->setReadOnly(true);
        value->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        value->setMinimumHeight(54);
        value->setMaximumHeight(98);
        resultCardLayout->addWidget(value);
        return value;
    };
    m_sopResult = addResult(tr("Minimal SOP (Sum of Products / 与或式):"), tr("Copy SOP"), "kmapSop", m_sopHeading, m_copySopBtn);
    m_posResult = addResult(tr("Minimal POS (Product of Sums / 或与式):"), tr("Copy POS"), "kmapPos", m_posHeading, m_copyPosBtn);
    m_verilogResult = addResult(tr("Verilog HDL (assign statement):"), tr("Copy Verilog"), "kmapVerilog", m_verilogHeading, m_copyVerilogBtn);
    m_cResult = addResult(tr("C / C++ Expression:"), tr("Copy C++"), "kmapCpp", m_cHeading, m_copyCBtn);

    // Stats bar
    m_statsLabel = ui::label(tr("Ready."), 9, ui::Tone::Secondary, resultCard);
    resultCardLayout->addWidget(m_statsLabel);

    contentLayout->addWidget(resultCard);

    // Signal connections
    connect(m_varCountCombo, QOverload<int>::of(&ElaComboBox::currentIndexChanged), this, &KMapPage::onVarCountChanged);
    connect(m_kmapView, &KMapView::cellStateChanged, this, &KMapPage::onCellChanged);
    connect(m_clearBtn, &ElaPushButton::clicked, this, &KMapPage::clearAllCells);
    connect(m_fillOnesBtn, &ElaPushButton::clicked, this, &KMapPage::fillAllOnes);
    connect(m_cornerExampleBtn, &ElaPushButton::clicked, this, &KMapPage::loadCornerWrapExample);
    connect(m_randomBtn, &ElaPushButton::clicked, this, &KMapPage::loadRandomExample);
    connect(m_applyMintermsBtn, &ElaPushButton::clicked, this, &KMapPage::applyMintermList);
    connect(m_applyExprBtn, &ElaPushButton::clicked, this, &KMapPage::applyExpression);
    connect(m_mintermsEdit, &ElaLineEdit::returnPressed, this, &KMapPage::applyMintermList);
    connect(m_exprEdit, &ElaLineEdit::returnPressed, this, &KMapPage::applyExpression);

    connect(m_copySopBtn, &ElaPushButton::clicked, this, &KMapPage::copySop);
    connect(m_copyPosBtn, &ElaPushButton::clicked, this, &KMapPage::copyPos);
    connect(m_copyVerilogBtn, &ElaPushButton::clicked, this, &KMapPage::copyVerilog);
    connect(m_copyCBtn, &ElaPushButton::clicked, this, &KMapPage::copyC);

    // Load initial 4-variable corner example
    loadCornerWrapExample();
}

void KMapPage::onVarCountChanged(int index) {
    const int varCount = index + 2;
    m_kmapView->setVariableCount(varCount);
    solveKMap();
    updateMintermInputsFromGrid();
}

void KMapPage::onCellChanged(int, CellState) {
    solveKMap();
    updateMintermInputsFromGrid();
}

void KMapPage::solveKMap() {
    const int varCount = m_kmapView->variableCount();
    const auto& states = m_kmapView->cellStates();

    m_solution = KMapSolver::solve(varCount, states);
    m_kmapView->setSolution(m_solution);

    m_sopResult->setPlainText(m_solution.sopExpression.isEmpty() ? "0" : m_solution.sopExpression);
    m_posResult->setPlainText(m_solution.posExpression.isEmpty() ? "1" : m_solution.posExpression);
    m_verilogResult->setPlainText(m_solution.verilogCode);
    m_cResult->setPlainText(m_solution.cCode);

    updateStatsLabel();
}

void KMapPage::updateStatsLabel() {
    if (!m_solution.valid) {
        m_statsLabel->setText(tr("Ready."));
        return;
    }
    m_statsLabel->setText(tr("Minterms (1s): %1 | Don't Cares (X): %2 | Prime Implicants: %3 | Essential: %4 | Cost (Literals): %5 | Solve Time: %6 ms")
                              .arg(m_solution.mintermCount)
                              .arg(m_solution.dontCareCount)
                              .arg(m_solution.primeImplicants.size())
                              .arg(m_solution.essentialPrimeImplicants.size())
                              .arg(m_solution.totalLiterals)
                              .arg(QString::number(m_solution.solveTimeMs, 'f', 2)));
}

void KMapPage::applyMintermList() {
    const int varCount = m_kmapView->variableCount();
    const int total = 1 << varCount;
    std::vector<CellState> states(total, CellState::Zero);

    auto parseIndices = [](const QString& text) {
        std::vector<int> res;
        const QStringList parts = text.split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts);
        for (const auto& p : parts) {
            bool ok = false;
            int v = p.toInt(&ok);
            if (ok) res.push_back(v);
        }
        return res;
    };

    const auto minterms = parseIndices(m_mintermsEdit->text());
    const auto dontCares = parseIndices(m_dontCaresEdit->text());

    for (int m : minterms) {
        if (m >= 0 && m < total) {
            states[m] = CellState::One;
        }
    }

    for (int d : dontCares) {
        if (d >= 0 && d < total) {
            states[d] = CellState::DontCare;
        }
    }

    m_kmapView->setCellStates(states);
    solveKMap();
}

void KMapPage::applyExpression() {
    const int varCount = m_kmapView->variableCount();
    const int total = 1 << varCount;
    std::vector<CellState> states(total, CellState::Zero);
    QString error;

    const std::vector<QString> varNames = {"A", "B", "C", "D", "E", "F"};
    if (KMapSolver::parseExpression(varCount, m_exprEdit->text(), varNames, states, error)) {
        m_kmapView->setCellStates(states);
        solveKMap();
        updateMintermInputsFromGrid();
    } else {
        m_statsLabel->setText(tr("Expression parse error: %1").arg(error));
    }
}

void KMapPage::clearAllCells() {
    const int varCount = m_kmapView->variableCount();
    const int total = 1 << varCount;
    m_kmapView->setCellStates(std::vector<CellState>(total, CellState::Zero));
    solveKMap();
    updateMintermInputsFromGrid();
}

void KMapPage::fillAllOnes() {
    const int varCount = m_kmapView->variableCount();
    const int total = 1 << varCount;
    m_kmapView->setCellStates(std::vector<CellState>(total, CellState::One));
    solveKMap();
    updateMintermInputsFromGrid();
}

void KMapPage::loadCornerWrapExample() {
    m_varCountCombo->blockSignals(true);
    m_varCountCombo->setCurrentIndex(2); // 4 variables
    m_varCountCombo->blockSignals(false);

    m_kmapView->setVariableCount(4);
    std::vector<CellState> states(16, CellState::Zero);
    // Four corners: m0, m2, m8, m10 -> B'D'
    states[0] = CellState::One;
    states[2] = CellState::One;
    states[8] = CellState::One;
    states[10] = CellState::One;

    m_kmapView->setCellStates(states);
    solveKMap();
    updateMintermInputsFromGrid();
}

void KMapPage::loadRandomExample() {
    const int varCount = m_kmapView->variableCount();
    const int total = 1 << varCount;
    std::vector<CellState> states(total, CellState::Zero);

    auto* rng = QRandomGenerator::global();
    for (int i = 0; i < total; ++i) {
        const quint32 r = rng->bounded(100);
        if (r < 40) {
            states[i] = CellState::One;
        } else if (r < 55) {
            states[i] = CellState::DontCare;
        } else {
            states[i] = CellState::Zero;
        }
    }

    m_kmapView->setCellStates(states);
    solveKMap();
    updateMintermInputsFromGrid();
}

void KMapPage::updateMintermInputsFromGrid() {
    const auto& states = m_kmapView->cellStates();
    QStringList ones;
    QStringList dcs;

    for (size_t i = 0; i < states.size(); ++i) {
        if (states[i] == CellState::One) {
            ones << QString::number(i);
        } else if (states[i] == CellState::DontCare) {
            dcs << QString::number(i);
        }
    }

    m_mintermsEdit->setText(ones.join(", "));
    m_dontCaresEdit->setText(dcs.join(", "));
}

void KMapPage::copySop() {
    if (!m_solution.sopExpression.isEmpty()) {
        QApplication::clipboard()->setText(m_solution.sopExpression);
        m_statsLabel->setText(tr("Minimal SOP expression copied to clipboard!"));
    }
}

void KMapPage::copyPos() {
    if (!m_solution.posExpression.isEmpty()) {
        QApplication::clipboard()->setText(m_solution.posExpression);
        m_statsLabel->setText(tr("Minimal POS expression copied to clipboard!"));
    }
}

void KMapPage::copyVerilog() {
    if (!m_solution.verilogCode.isEmpty()) {
        QApplication::clipboard()->setText(m_solution.verilogCode);
        m_statsLabel->setText(tr("Verilog assign statement copied to clipboard!"));
    }
}

void KMapPage::copyC() {
    if (!m_solution.cCode.isEmpty()) {
        QApplication::clipboard()->setText(m_solution.cCode);
        m_statsLabel->setText(tr("C++ boolean expression copied to clipboard!"));
    }
}

void KMapPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    ToolPage::changeEvent(event);
}

void KMapPage::retranslate() {
    m_title->setText(tr("Karnaugh Map"));
    m_hint->setText(tr("Simplify Boolean functions of 2–6 variables and inspect logic groups."));
    if (m_varLabel) m_varLabel->setText(tr("Variable Count:"));
    {
        const QSignalBlocker blocker(m_varCountCombo);
        m_varCountCombo->setItemText(0, tr("2 Variables (A, B)"));
        m_varCountCombo->setItemText(1, tr("3 Variables (A, B, C)"));
        m_varCountCombo->setItemText(2, tr("4 Variables (A, B, C, D)"));
        m_varCountCombo->setItemText(3, tr("5 Variables (A, B, C, D, E)"));
        m_varCountCombo->setItemText(4, tr("6 Variables (A, B, C, D, E, F)"));
    }
    m_inputTabs->setTabText(0, tr("Minterms"));
    m_inputTabs->setTabText(1, tr("Expression"));
    if (m_mintermsLabel) m_mintermsLabel->setText(tr("Minterms (1s):"));
    m_mintermsEdit->setPlaceholderText(tr("e.g. 0, 2, 8, 10 or 0 2 8 10"));
    if (m_dontCaresLabel) m_dontCaresLabel->setText(tr("Don't Cares (X):"));
    m_dontCaresEdit->setPlaceholderText(tr("e.g. 5, 7, 13, 15"));
    if (m_exprLabel) m_exprLabel->setText(tr("Boolean Expression:"));
    m_exprEdit->setPlaceholderText(tr("e.g. A'B + B C' D + ~A * C"));
    if (m_gridHeader) m_gridHeader->setText(tr("Interactive Karnaugh Map Grid (Click cells to toggle: 0 → 1 → X → 0):"));
    if (m_resHeader) m_resHeader->setText(tr("Simplified Boolean Equations & Code Export:"));
    if (m_sopHeading) m_sopHeading->setText(tr("Minimal SOP (Sum of Products / 与或式):"));
    if (m_posHeading) m_posHeading->setText(tr("Minimal POS (Product of Sums / 或与式):"));
    if (m_verilogHeading) m_verilogHeading->setText(tr("Verilog HDL (assign statement):"));
    if (m_cHeading) m_cHeading->setText(tr("C / C++ Expression:"));
    m_clearBtn->setText(tr("Clear (All 0)"));
    m_fillOnesBtn->setText(tr("Fill All 1s"));
    m_cornerExampleBtn->setText(tr("Corner Wrap Preset (B'D')"));
    m_randomBtn->setText(tr("Random Map"));
    m_applyMintermsBtn->setText(tr("Apply List to Grid"));
    m_applyExprBtn->setText(tr("Parse Expression"));
    m_copySopBtn->setText(tr("Copy SOP"));
    m_copyPosBtn->setText(tr("Copy POS"));
    m_copyVerilogBtn->setText(tr("Copy Verilog"));
    m_copyCBtn->setText(tr("Copy C++"));
    updateStatsLabel();
}

} // namespace kmap
