#include "KMapPage.h"
#include "KMapSolver.h"
#include "KMapView.h"
#include "UiTheme.h"

#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTabWidget>
#include <QVBoxLayout>

namespace kmap {

KMapPage::KMapPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("kmapPage");

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(20, 20, 20, 20);
    contentLayout->setSpacing(16);

    // Title & Hint
    m_title = ui::label(tr("Interactive Karnaugh Map (K-Map) Solver"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("Exact 2~6 variable Boolean minimization using Quine-McCluskey & Branch-and-Bound algorithms. Interactive map with loop overlay, SOP/POS, Verilog, and C++ code export."),
                       10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Controls Card: Variable count & Quick Presets
    auto* ctrlCard = new QFrame(content);
    ui::styleCard(ctrlCard);
    auto* ctrlCardLayout = new QHBoxLayout(ctrlCard);
    ctrlCardLayout->setContentsMargins(14, 12, 14, 12);
    ctrlCardLayout->setSpacing(10);

    auto* varLabel = ui::label(tr("Variable Count:"), 10, ui::Tone::Primary, ctrlCard);
    ctrlCardLayout->addWidget(varLabel);

    m_varCountCombo = new ElaComboBox(ctrlCard);
    m_varCountCombo->addItem(tr("2 Variables (A, B)"));
    m_varCountCombo->addItem(tr("3 Variables (A, B, C)"));
    m_varCountCombo->addItem(tr("4 Variables (A, B, C, D)"));
    m_varCountCombo->addItem(tr("5 Variables (A, B, C, D, E)"));
    m_varCountCombo->addItem(tr("6 Variables (A, B, C, D, E, F)"));
    m_varCountCombo->setCurrentIndex(2); // Default to 4 variables
    ctrlCardLayout->addWidget(m_varCountCombo);

    ctrlCardLayout->addSpacing(16);

    m_clearBtn = new ElaPushButton(tr("Clear (All 0)"), ctrlCard);
    m_fillOnesBtn = new ElaPushButton(tr("Fill All 1s"), ctrlCard);
    m_cornerExampleBtn = new ElaPushButton(tr("Corner Wrap Preset (B'D')"), ctrlCard);
    m_randomBtn = new ElaPushButton(tr("Random Map"), ctrlCard);

    ui::primaryButton(m_cornerExampleBtn);

    ctrlCardLayout->addWidget(m_clearBtn);
    ctrlCardLayout->addWidget(m_fillOnesBtn);
    ctrlCardLayout->addWidget(m_cornerExampleBtn);
    ctrlCardLayout->addWidget(m_randomBtn);
    ctrlCardLayout->addStretch();

    contentLayout->addWidget(ctrlCard);

    // Input Tabs Card: Minterm list & Boolean Expression
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(14, 12, 14, 12);
    inputCardLayout->setSpacing(10);

    m_inputTabs = new QTabWidget(inputCard);
    ui::styleTabWidget(m_inputTabs);

    // Tab 1: Minterm & Don't care lists
    auto* mintermTab = new QWidget(m_inputTabs);
    auto* mintermTabLayout = new QGridLayout(mintermTab);
    mintermTabLayout->setContentsMargins(8, 8, 8, 8);
    mintermTabLayout->setHorizontalSpacing(10);
    mintermTabLayout->setVerticalSpacing(8);

    auto* mLabel = ui::label(tr("Minterms (1s):"), 9, ui::Tone::Primary, mintermTab);
    m_mintermsEdit = new ElaLineEdit(mintermTab);
    m_mintermsEdit->setPlaceholderText(tr("e.g. 0, 2, 8, 10 or 0 2 8 10"));

    auto* dLabel = ui::label(tr("Don't Cares (X):"), 9, ui::Tone::Secondary, mintermTab);
    m_dontCaresEdit = new ElaLineEdit(mintermTab);
    m_dontCaresEdit->setPlaceholderText(tr("e.g. 5, 7, 13, 15"));

    m_applyMintermsBtn = new ElaPushButton(tr("Apply List to Grid"), mintermTab);

    mintermTabLayout->addWidget(mLabel, 0, 0);
    mintermTabLayout->addWidget(m_mintermsEdit, 0, 1);
    mintermTabLayout->addWidget(m_applyMintermsBtn, 0, 2, 2, 1);
    mintermTabLayout->addWidget(dLabel, 1, 0);
    mintermTabLayout->addWidget(m_dontCaresEdit, 1, 1);

    m_inputTabs->addTab(mintermTab, tr("Minterm & Don't-Care List (Σm + d)"));

    // Tab 2: Boolean Expression Parser
    auto* exprTab = new QWidget(m_inputTabs);
    auto* exprTabLayout = new QHBoxLayout(exprTab);
    exprTabLayout->setContentsMargins(8, 8, 8, 8);
    exprTabLayout->setSpacing(10);

    auto* exprLabel = ui::label(tr("Boolean Expression:"), 9, ui::Tone::Primary, exprTab);
    m_exprEdit = new ElaLineEdit(exprTab);
    m_exprEdit->setPlaceholderText(tr("e.g. A'B + B C' D + ~A * C"));

    m_applyExprBtn = new ElaPushButton(tr("Parse Expression"), exprTab);

    exprTabLayout->addWidget(exprLabel);
    exprTabLayout->addWidget(m_exprEdit, 1);
    exprTabLayout->addWidget(m_applyExprBtn);

    m_inputTabs->addTab(exprTab, tr("Boolean Expression Parser"));

    inputCardLayout->addWidget(m_inputTabs);
    contentLayout->addWidget(inputCard);

    // K-Map Interactive Grid Card
    auto* gridCard = new QFrame(content);
    ui::styleCard(gridCard);
    auto* gridCardLayout = new QVBoxLayout(gridCard);
    gridCardLayout->setContentsMargins(14, 14, 14, 14);
    gridCardLayout->setSpacing(10);

    auto* gridHeader = ui::label(tr("Interactive Karnaugh Map Grid (Click cells to toggle: 0 → 1 → X → 0):"), 10, ui::Tone::Primary, gridCard);
    gridCardLayout->addWidget(gridHeader);

    m_kmapView = new KMapView(gridCard);
    gridCardLayout->addWidget(m_kmapView, 1);

    contentLayout->addWidget(gridCard);

    // Results & Export Card
    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultCardLayout = new QVBoxLayout(resultCard);
    resultCardLayout->setContentsMargins(14, 14, 14, 14);
    resultCardLayout->setSpacing(12);

    auto* resHeader = ui::label(tr("Simplified Boolean Equations & Code Export:"), 11, ui::Tone::Primary, resultCard);
    resultCardLayout->addWidget(resHeader);

    auto* resGrid = new QGridLayout;
    resGrid->setHorizontalSpacing(12);
    resGrid->setVerticalSpacing(8);

    QFont codeFont("Consolas");
    codeFont.setPointSize(10);
    codeFont.setBold(true);

    // SOP
    auto* sopTitle = ui::label(tr("Minimal SOP (Sum of Products / 与或式):"), 9, ui::Tone::Secondary, resultCard);
    m_sopResultLabel = new QLabel("-", resultCard);
    m_sopResultLabel->setFont(codeFont);
    m_sopResultLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_copySopBtn = new ElaPushButton(tr("Copy SOP"), resultCard);

    resGrid->addWidget(sopTitle, 0, 0);
    resGrid->addWidget(m_sopResultLabel, 0, 1);
    resGrid->addWidget(m_copySopBtn, 0, 2);

    // POS
    auto* posTitle = ui::label(tr("Minimal POS (Product of Sums / 或与式):"), 9, ui::Tone::Secondary, resultCard);
    m_posResultLabel = new QLabel("-", resultCard);
    m_posResultLabel->setFont(codeFont);
    m_posResultLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_copyPosBtn = new ElaPushButton(tr("Copy POS"), resultCard);

    resGrid->addWidget(posTitle, 1, 0);
    resGrid->addWidget(m_posResultLabel, 1, 1);
    resGrid->addWidget(m_copyPosBtn, 1, 2);

    // Verilog
    auto* verilogTitle = ui::label(tr("Verilog HDL (assign statement):"), 9, ui::Tone::Secondary, resultCard);
    m_verilogResultLabel = new QLabel("-", resultCard);
    m_verilogResultLabel->setFont(codeFont);
    m_verilogResultLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_copyVerilogBtn = new ElaPushButton(tr("Copy Verilog"), resultCard);

    resGrid->addWidget(verilogTitle, 2, 0);
    resGrid->addWidget(m_verilogResultLabel, 2, 1);
    resGrid->addWidget(m_copyVerilogBtn, 2, 2);

    // C++
    auto* cTitle = ui::label(tr("C / C++ Expression:"), 9, ui::Tone::Secondary, resultCard);
    m_cResultLabel = new QLabel("-", resultCard);
    m_cResultLabel->setFont(codeFont);
    m_cResultLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_copyCBtn = new ElaPushButton(tr("Copy C++"), resultCard);

    resGrid->addWidget(cTitle, 3, 0);
    resGrid->addWidget(m_cResultLabel, 3, 1);
    resGrid->addWidget(m_copyCBtn, 3, 2);

    resultCardLayout->addLayout(resGrid);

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

    m_sopResultLabel->setText(m_solution.sopExpression.isEmpty() ? "0" : m_solution.sopExpression);
    m_posResultLabel->setText(m_solution.posExpression.isEmpty() ? "1" : m_solution.posExpression);
    m_verilogResultLabel->setText(m_solution.verilogCode);
    m_cResultLabel->setText(m_solution.cCode);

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
    m_title->setText(tr("Interactive Karnaugh Map (K-Map) Solver"));
    m_hint->setText(tr("Exact 2~6 variable Boolean minimization using Quine-McCluskey & Branch-and-Bound algorithms. Interactive map with loop overlay, SOP/POS, Verilog, and C++ code export."));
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
}

} // namespace kmap