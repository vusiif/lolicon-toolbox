#include "CircuitPage.h"
#include "UiTheme.h"

#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace circuit {

CircuitPage::CircuitPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("circuitPage");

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
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Tabs
    m_tabWidget = new QTabWidget(content);
    ui::styleTabWidget(m_tabWidget);

    auto* parallelTab = new QWidget(m_tabWidget);
    parallelTab->setAutoFillBackground(false);
    setupParallelTab(parallelTab);
    m_tabWidget->addTab(parallelTab, {});

    auto* reactanceTab = new QWidget(m_tabWidget);
    reactanceTab->setAutoFillBackground(false);
    setupReactanceTab(reactanceTab);
    m_tabWidget->addTab(reactanceTab, {});

    auto* resonanceTab = new QWidget(m_tabWidget);
    resonanceTab->setAutoFillBackground(false);
    setupResonanceTab(resonanceTab);
    m_tabWidget->addTab(resonanceTab, {});

    contentLayout->addWidget(m_tabWidget);

    retranslate();

    // Initial calculations
    calculateParallel();
    calculateTwoResistors();
    calculateReactance();
    calculateResonance();
}

void CircuitPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        calculateParallel();
        calculateTwoResistors();
        calculateReactance();
        calculateResonance();
    }
}

void CircuitPage::retranslate() {
    m_title->setText(tr("Parallel & Impedance Circuit Calculator"));
    m_hint->setText(tr("Parallel resistor networks, AC capacitive & inductive reactance, and LC resonant frequency solver with engineering units."));

    m_tabWidget->setTabText(0, tr("Parallel Resistors & Current"));
    m_tabWidget->setTabText(1, tr("AC Reactance & Impedance"));
    m_tabWidget->setTabText(2, tr("LC Resonance Solver"));

    // Parallel Tab
    if (m_twoFastHeader) m_twoFastHeader->setText(tr("⚡ Two Resistors Quick Parallel (R1 ∥ R2):"));
    if (m_twoR1Label) m_twoR1Label->setText(tr("R1:"));
    if (m_twoR2Label) m_twoR2Label->setText(tr("∥  R2:"));
    if (m_twoEqLabel) m_twoEqLabel->setText(tr("="));
    if (m_twoR1Edit) m_twoR1Edit->setPlaceholderText(tr("e.g. 10k, 4k7, 100"));
    if (m_twoR2Edit) m_twoR2Edit->setPlaceholderText(tr("e.g. 10k, 4k7, 100"));

    if (m_multiHeader) m_multiHeader->setText(tr("Arbitrary Resistor Network (Separated by commas, spaces, or lines):"));
    if (m_parallelResistorsEdit) m_parallelResistorsEdit->setPlaceholderText(tr("e.g. 10k, 10k, 5k, 4k7, 100, 2R2, 1M"));
    if (m_voltageLabel) m_voltageLabel->setText(tr("Applied DC Voltage (Optional for current/power):"));
    if (m_voltageEdit) m_voltageEdit->setPlaceholderText(tr("e.g. 5, 12, 24, 220"));
    if (m_voltageUnitLabel) m_voltageUnitLabel->setText(tr("V"));
    if (m_presetsLabel) m_presetsLabel->setText(tr("Presets:"));
    if (m_resHeaderLabel) m_resHeaderLabel->setText(tr("Equivalent Results:"));
    if (m_copyReqBtn) m_copyReqBtn->setText(tr("📋 Copy R_eq"));

    if (m_reqHeaderLabel) m_reqHeaderLabel->setText(tr("Equivalent Resistance (R_eq):"));
    if (m_condHeaderLabel) m_condHeaderLabel->setText(tr("Total Conductance (G):"));
    if (m_currHeaderLabel) m_currHeaderLabel->setText(tr("Total Current (I_total):"));
    if (m_powerHeaderLabel) m_powerHeaderLabel->setText(tr("Total Power (P_total):"));

    if (m_branchTable) {
        m_branchTable->setHorizontalHeaderLabels({
            tr("Branch #"), tr("Resistor"), tr("Current (I)"), tr("Power (P)"), tr("Current Ratio (%)")
        });
    }

    // Reactance Tab
    if (m_reactInHeader) m_reactInHeader->setText(tr("AC Reactance Parameters (Supports engineering prefixes: k, M, G, m, u/μ, n, p):"));
    if (m_reactFreqLabel) m_reactFreqLabel->setText(tr("Frequency (f):"));
    if (m_reactCapLabel) m_reactCapLabel->setText(tr("Capacitance (C):"));
    if (m_reactIndLabel) m_reactIndLabel->setText(tr("Inductance (L):"));
    if (m_reactFreqEdit) m_reactFreqEdit->setPlaceholderText(tr("e.g. 50, 1k, 13.56M"));
    if (m_reactCapEdit) m_reactCapEdit->setPlaceholderText(tr("e.g. 100p, 100n, 10u, 100u"));
    if (m_reactIndEdit) m_reactIndEdit->setPlaceholderText(tr("e.g. 1u, 10m, 100m, 1"));
    if (m_reactPresetsLabel) m_reactPresetsLabel->setText(tr("Quick Presets:"));
    if (m_m50Btn) m_m50Btn->setText(tr("Mains (50 Hz, 100uF, 100mH)"));
    if (m_a1kBtn) m_a1kBtn->setText(tr("Audio (1 kHz, 100nF, 10mH)"));
    if (m_rfBtn) m_rfBtn->setText(tr("HF RF (13.56 MHz, 100pF, 1.38μH)"));
    if (m_reactResHeader) m_reactResHeader->setText(tr("Reactance & Impedance Analysis:"));
    if (m_xcHeaderLabel) m_xcHeaderLabel->setText(tr("Capacitive Reactance X_C = 1 / (2πfC):"));
    if (m_xlHeaderLabel) m_xlHeaderLabel->setText(tr("Inductive Reactance X_L = 2πfL:"));
    if (m_netXHeaderLabel) m_netXHeaderLabel->setText(tr("Net Reactance |X_L - X_C|:"));

    // Resonance Tab
    if (m_resTargetHeader) m_resTargetHeader->setText(tr("Select Target to Solve:"));
    if (m_resSolveTargetCombo) {
        const int curIdx = m_resSolveTargetCombo->currentIndex();
        m_resSolveTargetCombo->blockSignals(true);
        m_resSolveTargetCombo->clear();
        m_resSolveTargetCombo->addItem(tr("Resonance Frequency (f_0)"), 0);
        m_resSolveTargetCombo->addItem(tr("Inductance (L)"), 1);
        m_resSolveTargetCombo->addItem(tr("Capacitance (C)"), 2);
        m_resSolveTargetCombo->setCurrentIndex(curIdx >= 0 ? curIdx : 0);
        m_resSolveTargetCombo->blockSignals(false);
    }
    if (m_resFreqLabel) m_resFreqLabel->setText(tr("Frequency (f_0):"));
    if (m_resIndLabel) m_resIndLabel->setText(tr("Inductance (L):"));
    if (m_resCapLabel) m_resCapLabel->setText(tr("Capacitance (C):"));
    if (m_resFreqEdit) m_resFreqEdit->setPlaceholderText(tr("e.g. 100k, 13.56M, 100M"));
    if (m_resIndEdit) m_resIndEdit->setPlaceholderText(tr("e.g. 1u, 10u, 1m"));
    if (m_resCapEdit) m_resCapEdit->setPlaceholderText(tr("e.g. 10p, 100p, 10n"));
    if (m_resResHeader) m_resResHeader->setText(tr("LC Resonance Results:"));
    if (m_copyResBtn) m_copyResBtn->setText(tr("📋 Copy Result"));
    if (m_resZ0HeaderLabel) m_resZ0HeaderLabel->setText(tr("Characteristic Impedance Z_0 = √(L/C):"));
    if (m_resFormulaHeaderLabel) m_resFormulaHeaderLabel->setText(tr("Resonance Formula:"));
}

void CircuitPage::setupParallelTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    // Two Resistors Fast Box
    auto* fastCard = new QFrame(tab);
    ui::styleCard(fastCard);
    auto* fastLayout = new QVBoxLayout(fastCard);
    fastLayout->setContentsMargins(16, 12, 16, 12);
    fastLayout->setSpacing(8);

    m_twoFastHeader = ui::label({}, 10, ui::Tone::Primary, fastCard);
    fastLayout->addWidget(m_twoFastHeader);

    auto* fastRow = new QHBoxLayout;
    m_twoR1Label = ui::label({}, 9, ui::Tone::Secondary, fastCard);
    fastRow->addWidget(m_twoR1Label);
    m_twoR1Edit = new ElaLineEdit(fastCard);
    m_twoR1Edit->setText("10k");
    m_twoR1Edit->setMaximumWidth(120);
    fastRow->addWidget(m_twoR1Edit);

    m_twoR2Label = ui::label({}, 9, ui::Tone::Secondary, fastCard);
    fastRow->addWidget(m_twoR2Label);
    m_twoR2Edit = new ElaLineEdit(fastCard);
    m_twoR2Edit->setText("10k");
    m_twoR2Edit->setMaximumWidth(120);
    fastRow->addWidget(m_twoR2Edit);

    m_twoEqLabel = ui::label({}, 10, ui::Tone::Primary, fastCard);
    fastRow->addWidget(m_twoEqLabel);
    m_twoReqLabel = ui::label("5 kΩ", 12, ui::Tone::Primary, fastCard);
    m_twoReqLabel->setStyleSheet("font-weight: bold; color: #4FC3F7;");
    fastRow->addWidget(m_twoReqLabel);
    fastRow->addStretch();

    fastLayout->addLayout(fastRow);
    tabLayout->addWidget(fastCard);

    connect(m_twoR1Edit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateTwoResistors);
    connect(m_twoR2Edit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateTwoResistors);

    // Multi-Resistor Network Card
    auto* multiCard = new QFrame(tab);
    ui::styleCard(multiCard);
    auto* multiLayout = new QVBoxLayout(multiCard);
    multiLayout->setContentsMargins(16, 14, 16, 14);
    multiLayout->setSpacing(10);

    m_multiHeader = ui::label({}, 10, ui::Tone::Primary, multiCard);
    multiLayout->addWidget(m_multiHeader);

    m_parallelResistorsEdit = new ElaLineEdit(multiCard);
    m_parallelResistorsEdit->setText("10k, 10k, 5k");
    multiLayout->addWidget(m_parallelResistorsEdit);

    // Applied Voltage Row
    auto* vRow = new QHBoxLayout;
    m_voltageLabel = ui::label({}, 9, ui::Tone::Secondary, multiCard);
    vRow->addWidget(m_voltageLabel);
    m_voltageEdit = new ElaLineEdit(multiCard);
    m_voltageEdit->setText("12");
    m_voltageEdit->setMaximumWidth(100);
    vRow->addWidget(m_voltageEdit);
    m_voltageUnitLabel = ui::label({}, 9, ui::Tone::Secondary, multiCard);
    vRow->addWidget(m_voltageUnitLabel);

    // Preset buttons
    vRow->addSpacing(20);
    m_presetsLabel = ui::label({}, 9, ui::Tone::Secondary, multiCard);
    vRow->addWidget(m_presetsLabel);

    auto setPreset = [this](const QString& text) {
        m_parallelResistorsEdit->setText(text);
        calculateParallel();
    };

    auto* p1Btn = new ElaPushButton("2x 10k", multiCard);
    connect(p1Btn, &ElaPushButton::clicked, this, [setPreset] { setPreset("10k, 10k"); });
    vRow->addWidget(p1Btn);

    auto* p2Btn = new ElaPushButton("3x 10k", multiCard);
    connect(p2Btn, &ElaPushButton::clicked, this, [setPreset] { setPreset("10k, 10k, 10k"); });
    vRow->addWidget(p2Btn);

    auto* p3Btn = new ElaPushButton("4k7 ∥ 10k", multiCard);
    connect(p3Btn, &ElaPushButton::clicked, this, [setPreset] { setPreset("4k7, 10k"); });
    vRow->addWidget(p3Btn);

    auto* p4Btn = new ElaPushButton("E24 1k ∥ 2k2 ∥ 4k7", multiCard);
    connect(p4Btn, &ElaPushButton::clicked, this, [setPreset] { setPreset("1k, 2k2, 4k7"); });
    vRow->addWidget(p4Btn);

    vRow->addStretch();
    multiLayout->addLayout(vRow);

    connect(m_parallelResistorsEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateParallel);
    connect(m_voltageEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateParallel);

    tabLayout->addWidget(multiCard);

    // Multi-Resistor Results Card
    auto* resCard = new QFrame(tab);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(10);

    auto* resHeader = new QHBoxLayout;
    m_resHeaderLabel = ui::label({}, 11, ui::Tone::Primary, resCard);
    resHeader->addWidget(m_resHeaderLabel);
    m_copyReqBtn = new ElaPushButton({}, resCard);
    connect(m_copyReqBtn, &ElaPushButton::clicked, this, [this] {
        if (m_reqLabel) {
            qApp->clipboard()->setText(m_reqLabel->text());
        }
    });
    resHeader->addStretch();
    resHeader->addWidget(m_copyReqBtn);
    resLayout->addLayout(resHeader);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(8);

    m_reqHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_reqHeaderLabel, 0, 0);
    m_reqLabel = ui::label("-", 14, ui::Tone::Primary, resCard);
    m_reqLabel->setStyleSheet("font-weight: bold; color: #4FC3F7;");
    grid->addWidget(m_reqLabel, 0, 1);

    m_condHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_condHeaderLabel, 0, 2);
    m_conductanceLabel = ui::label("-", 10, ui::Tone::Primary, resCard);
    grid->addWidget(m_conductanceLabel, 0, 3);

    m_currHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_currHeaderLabel, 1, 0);
    m_totalCurrentLabel = ui::label("-", 10, ui::Tone::Success, resCard);
    grid->addWidget(m_totalCurrentLabel, 1, 1);

    m_powerHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_powerHeaderLabel, 1, 2);
    m_totalPowerLabel = ui::label("-", 10, ui::Tone::Primary, resCard);
    grid->addWidget(m_totalPowerLabel, 1, 3);

    resLayout->addLayout(grid);

    // Branch Breakdown Table
    m_branchTable = new QTableWidget(resCard);
    ui::styleTableWidget(m_branchTable);
    m_branchTable->setColumnCount(5);
    m_branchTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_branchTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_branchTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_branchTable->setMinimumHeight(140);
    resLayout->addWidget(m_branchTable);

    tabLayout->addWidget(resCard);
    tabLayout->addStretch();
}

void CircuitPage::setupReactanceTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    auto* inputCard = new QFrame(tab);
    ui::styleCard(inputCard);
    auto* inLayout = new QVBoxLayout(inputCard);
    inLayout->setContentsMargins(16, 14, 16, 14);
    inLayout->setSpacing(12);

    m_reactInHeader = ui::label({}, 10, ui::Tone::Primary, inputCard);
    inLayout->addWidget(m_reactInHeader);

    auto* row1 = new ElaFlowLayout(0, 8, 8);
    row1->setIsAnimation(false);
    m_reactFreqLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    row1->addWidget(m_reactFreqLabel);
    m_reactFreqEdit = new ElaLineEdit(inputCard);
    m_reactFreqEdit->setMinimumWidth(90);
    m_reactFreqEdit->setText("1 kHz");
    row1->addWidget(m_reactFreqEdit);

    m_reactCapLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    row1->addWidget(m_reactCapLabel);
    m_reactCapEdit = new ElaLineEdit(inputCard);
    m_reactCapEdit->setMinimumWidth(90);
    m_reactCapEdit->setText("100 nF");
    row1->addWidget(m_reactCapEdit);

    m_reactIndLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    row1->addWidget(m_reactIndLabel);
    m_reactIndEdit = new ElaLineEdit(inputCard);
    m_reactIndEdit->setMinimumWidth(90);
    m_reactIndEdit->setText("10 mH");
    row1->addWidget(m_reactIndEdit);
    inLayout->addLayout(row1);

    // Presets Flow
    auto* pRow = new ElaFlowLayout(0, 8, 8);
    pRow->setIsAnimation(false);
    m_reactPresetsLabel = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    pRow->addWidget(m_reactPresetsLabel);

    auto setReactPreset = [this](const QString& f, const QString& c, const QString& l) {
        m_reactFreqEdit->setText(f);
        m_reactCapEdit->setText(c);
        m_reactIndEdit->setText(l);
        calculateReactance();
    };

    m_m50Btn = new ElaPushButton({}, inputCard);
    connect(m_m50Btn, &ElaPushButton::clicked, this, [setReactPreset] { setReactPreset("50 Hz", "100 uF", "100 mH"); });
    pRow->addWidget(m_m50Btn);

    m_a1kBtn = new ElaPushButton({}, inputCard);
    connect(m_a1kBtn, &ElaPushButton::clicked, this, [setReactPreset] { setReactPreset("1 kHz", "100 nF", "10 mH"); });
    pRow->addWidget(m_a1kBtn);

    m_rfBtn = new ElaPushButton({}, inputCard);
    connect(m_rfBtn, &ElaPushButton::clicked, this, [setReactPreset] { setReactPreset("13.56 MHz", "100 pF", "1.38 uH"); });
    pRow->addWidget(m_rfBtn);

    inLayout->addLayout(pRow);

    connect(m_reactFreqEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateReactance);
    connect(m_reactCapEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateReactance);
    connect(m_reactIndEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateReactance);

    tabLayout->addWidget(inputCard);

    // Results Card
    auto* resCard = new QFrame(tab);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(12);

    auto* resHeader = new QHBoxLayout;
    m_reactResHeader = ui::label({}, 11, ui::Tone::Primary, resCard);
    resHeader->addWidget(m_reactResHeader);
    m_natureLabel = ui::label("-", 11, ui::Tone::Success, resCard);
    m_natureLabel->setStyleSheet("font-weight: bold;");
    resHeader->addWidget(m_natureLabel);
    resHeader->addStretch();
    resLayout->addLayout(resHeader);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(8);

    m_xcHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_xcHeaderLabel, 0, 0);
    m_xcLabel = ui::label("-", 12, ui::Tone::Primary, resCard);
    m_xcLabel->setStyleSheet("font-weight: bold; color: #4FC3F7;");
    grid->addWidget(m_xcLabel, 0, 1);

    m_xlHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_xlHeaderLabel, 1, 0);
    m_xlLabel = ui::label("-", 12, ui::Tone::Primary, resCard);
    m_xlLabel->setStyleSheet("font-weight: bold; color: #FFB74D;");
    grid->addWidget(m_xlLabel, 1, 1);

    m_netXHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_netXHeaderLabel, 2, 0);
    m_netXLabel = ui::label("-", 12, ui::Tone::Primary, resCard);
    grid->addWidget(m_netXLabel, 2, 1);

    resLayout->addLayout(grid);
    tabLayout->addWidget(resCard);
    tabLayout->addStretch();
}

void CircuitPage::setupResonanceTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    auto* inputCard = new QFrame(tab);
    ui::styleCard(inputCard);
    auto* inLayout = new QVBoxLayout(inputCard);
    inLayout->setContentsMargins(16, 14, 16, 14);
    inLayout->setSpacing(12);

    auto* targetRow = new ElaFlowLayout(0, 8, 8);
    targetRow->setIsAnimation(false);
    m_resTargetHeader = ui::label({}, 10, ui::Tone::Primary, inputCard);
    targetRow->addWidget(m_resTargetHeader);
    m_resSolveTargetCombo = new ElaComboBox(inputCard);
    m_resSolveTargetCombo->setMinimumWidth(140);
    targetRow->addWidget(m_resSolveTargetCombo);
    inLayout->addLayout(targetRow);

    auto* row1 = new ElaFlowLayout(0, 8, 8);
    row1->setIsAnimation(false);
    m_resFreqLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    row1->addWidget(m_resFreqLabel);
    m_resFreqEdit = new ElaLineEdit(inputCard);
    m_resFreqEdit->setMinimumWidth(90);
    m_resFreqEdit->setText("13.56 MHz");
    row1->addWidget(m_resFreqEdit);

    m_resIndLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    row1->addWidget(m_resIndLabel);
    m_resIndEdit = new ElaLineEdit(inputCard);
    m_resIndEdit->setMinimumWidth(90);
    m_resIndEdit->setText("1.38 uH");
    row1->addWidget(m_resIndEdit);

    m_resCapLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    row1->addWidget(m_resCapLabel);
    m_resCapEdit = new ElaLineEdit(inputCard);
    m_resCapEdit->setMinimumWidth(90);
    m_resCapEdit->setText("100 pF");
    row1->addWidget(m_resCapEdit);
    inLayout->addLayout(row1);

    connect(m_resSolveTargetCombo, &ElaComboBox::currentIndexChanged, this, [this](int idx) {
        m_resFreqEdit->setEnabled(idx != 0);
        m_resIndEdit->setEnabled(idx != 1);
        m_resCapEdit->setEnabled(idx != 2);
        calculateResonance();
    });
    // Default: solve for f_0, disable m_resFreqEdit
    m_resFreqEdit->setEnabled(false);

    connect(m_resFreqEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateResonance);
    connect(m_resIndEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateResonance);
    connect(m_resCapEdit, &ElaLineEdit::textChanged, this, &CircuitPage::calculateResonance);

    tabLayout->addWidget(inputCard);

    // Results Card
    auto* resCard = new QFrame(tab);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(12);

    auto* resHeader = new QHBoxLayout;
    m_resResHeader = ui::label({}, 11, ui::Tone::Primary, resCard);
    resHeader->addWidget(m_resResHeader);
    m_copyResBtn = new ElaPushButton({}, resCard);
    connect(m_copyResBtn, &ElaPushButton::clicked, this, [this] {
        if (m_resTargetResultLabel) {
            qApp->clipboard()->setText(m_resTargetResultLabel->text());
        }
    });
    resHeader->addStretch();
    resHeader->addWidget(m_copyResBtn);
    resLayout->addLayout(resHeader);

    auto* targetResRow = new QHBoxLayout;
    m_resTargetResultLabel = ui::label("-", 18, ui::Tone::Primary, resCard);
    m_resTargetResultLabel->setStyleSheet("font-weight: bold; color: #4FC3F7;");
    targetResRow->addWidget(m_resTargetResultLabel);
    targetResRow->addStretch();
    resLayout->addLayout(targetResRow);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(8);

    m_resZ0HeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_resZ0HeaderLabel, 0, 0);
    m_resZ0Label = ui::label("-", 11, ui::Tone::Primary, resCard);
    grid->addWidget(m_resZ0Label, 0, 1);

    m_resFormulaHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_resFormulaHeaderLabel, 1, 0);
    m_resSummaryLabel = ui::label("f_0 = 1 / (2π√LC)", 10, ui::Tone::Secondary, resCard);
    grid->addWidget(m_resSummaryLabel, 1, 1);

    resLayout->addLayout(grid);
    tabLayout->addWidget(resCard);
    tabLayout->addStretch();
}

void CircuitPage::calculateTwoResistors() {
    if (!m_twoR1Edit || !m_twoR2Edit || !m_twoReqLabel) return;

    auto r1Opt = CircuitCalculator::parseEngineeringValue(m_twoR1Edit->text());
    auto r2Opt = CircuitCalculator::parseEngineeringValue(m_twoR2Edit->text());

    if (r1Opt && r2Opt && *r1Opt > 0.0 && *r2Opt > 0.0) {
        auto res = CircuitCalculator::calculateTwoParallel(*r1Opt, *r2Opt);
        m_twoReqLabel->setText(res.formattedEquivalent);
    } else {
        m_twoReqLabel->setText(tr("Invalid input"));
    }
}

void CircuitPage::calculateParallel() {
    if (!m_parallelResistorsEdit || !m_reqLabel || !m_branchTable) return;

    auto rList = CircuitCalculator::parseResistorList(m_parallelResistorsEdit->text());
    if (rList.isEmpty()) {
        m_reqLabel->setText(tr("Invalid input"));
        m_conductanceLabel->setText("-");
        m_totalCurrentLabel->setText("-");
        m_totalPowerLabel->setText("-");
        m_branchTable->setRowCount(0);
        return;
    }

    double v = m_voltageEdit ? m_voltageEdit->text().toDouble() : 0.0;
    auto res = CircuitCalculator::calculateParallel(rList, v);

    m_reqLabel->setText(res.formattedEquivalentResistance);
    m_conductanceLabel->setText(CircuitCalculator::formatEngineeringValue(res.conductance, "S"));

    if (v > 0.0) {
        m_totalCurrentLabel->setText(CircuitCalculator::formatEngineeringValue(res.totalCurrent, "A"));
        m_totalPowerLabel->setText(CircuitCalculator::formatEngineeringValue(res.totalPower, "W"));
    } else {
        m_totalCurrentLabel->setText(tr("N/A (Set Voltage)"));
        m_totalPowerLabel->setText(tr("N/A (Set Voltage)"));
    }

    m_branchTable->setRowCount(res.branches.size());
    for (int i = 0; i < res.branches.size(); ++i) {
        const auto& b = res.branches[i];
        m_branchTable->setItem(i, 0, new QTableWidgetItem(QString("#%1").arg(i + 1)));
        m_branchTable->setItem(i, 1, new QTableWidgetItem(b.formattedResistance));
        m_branchTable->setItem(i, 2, new QTableWidgetItem(v > 0.0 ? b.formattedCurrent : "-"));
        m_branchTable->setItem(i, 3, new QTableWidgetItem(v > 0.0 ? b.formattedPower : "-"));
        m_branchTable->setItem(i, 4, new QTableWidgetItem(v > 0.0 ? QString::number(b.currentRatio, 'f', 1) + "%" : "-"));
    }
}

void CircuitPage::calculateReactance() {
    if (!m_reactFreqEdit || !m_reactCapEdit || !m_reactIndEdit || !m_xcLabel || !m_xlLabel || !m_netXLabel || !m_natureLabel) return;

    auto fOpt = CircuitCalculator::parseEngineeringValue(m_reactFreqEdit->text());
    auto cOpt = CircuitCalculator::parseEngineeringValue(m_reactCapEdit->text());
    auto lOpt = CircuitCalculator::parseEngineeringValue(m_reactIndEdit->text());

    double f = fOpt.value_or(0.0);
    double c = cOpt.value_or(0.0);
    double l = lOpt.value_or(0.0);

    auto res = CircuitCalculator::calculateReactance(f, c, l);
    m_xcLabel->setText(res.formattedXc);
    m_xlLabel->setText(res.formattedXl);
    m_netXLabel->setText(res.formattedNetReactance);

    switch (res.nature) {
        case CircuitNature::Capacitive:
            m_natureLabel->setText(tr("Capacitive dominant (Current leads voltage)"));
            m_natureLabel->setStyleSheet("font-weight: bold; color: #4FC3F7;");
            break;
        case CircuitNature::Inductive:
            m_natureLabel->setText(tr("Inductive dominant (Voltage leads current)"));
            m_natureLabel->setStyleSheet("font-weight: bold; color: #FFB74D;");
            break;
        case CircuitNature::Resonant:
            m_natureLabel->setText(tr("Purely Resistive / Resonant (In Phase)"));
            m_natureLabel->setStyleSheet("font-weight: bold; color: #81C784;");
            break;
    }
}

void CircuitPage::calculateResonance() {
    if (!m_resSolveTargetCombo || !m_resFreqEdit || !m_resIndEdit || !m_resCapEdit || !m_resTargetResultLabel || !m_resZ0Label || !m_resSummaryLabel) return;

    int target = m_resSolveTargetCombo->currentIndex();
    std::optional<double> f = target == 0 ? std::nullopt : CircuitCalculator::parseEngineeringValue(m_resFreqEdit->text());
    std::optional<double> l = target == 1 ? std::nullopt : CircuitCalculator::parseEngineeringValue(m_resIndEdit->text());
    std::optional<double> c = target == 2 ? std::nullopt : CircuitCalculator::parseEngineeringValue(m_resCapEdit->text());

    auto res = CircuitCalculator::calculateResonance(f, l, c);

    if (target == 0) {
        m_resTargetResultLabel->setText(QString("f_0 = %1").arg(res.formattedFrequency));
        m_resSummaryLabel->setText(tr("Resonance frequency calculated from L and C."));
    } else if (target == 1) {
        m_resTargetResultLabel->setText(QString("L = %1").arg(res.formattedInductance));
        m_resSummaryLabel->setText(tr("Required inductance calculated from f_0 and C."));
    } else if (target == 2) {
        m_resTargetResultLabel->setText(QString("C = %1").arg(res.formattedCapacitance));
        m_resSummaryLabel->setText(tr("Required capacitance calculated from f_0 and L."));
    }

    m_resZ0Label->setText(res.formattedZ0);
}

} // namespace circuit
