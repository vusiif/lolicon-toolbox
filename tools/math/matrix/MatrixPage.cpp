#include "MatrixPage.h"
#include "UiTheme.h"

#include <ElaComboBox.h>
#include <ElaPushButton.h>
#include <ElaPlainTextEdit.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace matrix {

MatrixPage::MatrixPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("matrixPage");

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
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
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Tabs
    m_tabWidget = new QTabWidget(content);
    m_tabWidget->setObjectName("matrixTabs");
    ui::styleTabWidget(m_tabWidget);

    auto* singleTab = new QWidget(m_tabWidget);
    singleTab->setAutoFillBackground(false);
    setupSingleMatrixTab(singleTab);
    m_tabWidget->addTab(singleTab, {});

    auto* arithTab = new QWidget(m_tabWidget);
    arithTab->setAutoFillBackground(false);
    setupArithmeticTab(arithTab);
    m_tabWidget->addTab(arithTab, {});

    auto* solverTab = new QWidget(m_tabWidget);
    solverTab->setAutoFillBackground(false);
    setupSolverTab(solverTab);
    m_tabWidget->addTab(solverTab, {});

    contentLayout->addWidget(m_tabWidget);

    m_analyzeDebounceTimer = new QTimer(this);
    m_analyzeDebounceTimer->setSingleShot(true);
    m_analyzeDebounceTimer->setInterval(120);
    connect(m_analyzeDebounceTimer, &QTimer::timeout, this, &MatrixPage::analyzeMatrixA);

    m_analyzeWatcher = new QFutureWatcher<AnalysisRunResult>(this);
    connect(m_analyzeWatcher, &QFutureWatcher<AnalysisRunResult>::finished, this, [this] {
        const auto runRes = m_analyzeWatcher->result();
        if (runRes.revision != m_analyzeRevision) {
            return;
        }
        applyAnalysisResult(runRes.analysis);
    });

    retranslate();

    analyzeMatrixA();
    computeArithmetic(m_lastArithmeticOp);
    solveSystem();
}

MatrixPage::~MatrixPage() {
    if (m_analyzeDebounceTimer) {
        m_analyzeDebounceTimer->stop();
    }
    ++m_analyzeRevision;
    if (m_analyzeGeneration) {
        m_analyzeGeneration->store(m_analyzeRevision, std::memory_order_relaxed);
    }
    if (m_analyzeWatcher) {
        m_analyzeWatcher->disconnect(this);
        if (m_analyzeWatcher->isRunning()) {
            m_analyzeWatcher->waitForFinished();
        }
    }
}

void MatrixPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        analyzeMatrixA();
        computeArithmetic(m_lastArithmeticOp);
        solveSystem();
    }
}

void MatrixPage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    const int width = event->size().width();
    m_matrixOutputs->setDirection(width < 720 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    for (auto* layout : {m_arithmeticInputs, m_solverInputs}) {
        layout->setDirection(width < 520 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }
}

void MatrixPage::retranslate() {
    m_title->setText(tr("Matrix Calculator"));
    m_hint->setText(tr("Analyze matrices, perform arithmetic, or solve a linear system. Paste directly from Excel or TSV."));

    m_tabWidget->setTabText(0, tr("Single Matrix Analysis"));
    m_tabWidget->setTabText(1, tr("Matrix Arithmetic"));
    m_tabWidget->setTabText(2, tr("Linear System Solver"));

    // Single Tab
    if (m_matrixAHeaderLabel) m_matrixAHeaderLabel->setText(tr("Matrix A (Rows separated by newlines, values by spaces/tabs/commas):"));
    if (m_pasteMatrixABtn) m_pasteMatrixABtn->setText(tr("📋 Paste"));
    if (m_singlePresetsLabel) m_singlePresetsLabel->setText(tr("Presets:"));

    if (m_detHeaderLabel) m_detHeaderLabel->setText(tr("Determinant det(A):"));
    if (m_traceHeaderLabel) m_traceHeaderLabel->setText(tr("Trace tr(A):"));
    if (m_rankHeaderLabel) m_rankHeaderLabel->setText(tr("Rank rank(A):"));
    if (m_symHeaderLabel) m_symHeaderLabel->setText(tr("Symmetric:"));
    if (m_eigenHeaderLabel) m_eigenHeaderLabel->setText(tr("Eigenvalues λ:"));

    if (m_invHeaderLabel) m_invHeaderLabel->setText(tr("Inverse Matrix A⁻¹:"));
    if (m_invCopyBtn) m_invCopyBtn->setText(tr("📋 Copy"));
    if (m_rrefHeaderLabel) m_rrefHeaderLabel->setText(tr("Reduced Row Echelon (RREF):"));
    if (m_rrefCopyBtn) m_rrefCopyBtn->setText(tr("📋 Copy"));
    if (m_transHeaderLabel) m_transHeaderLabel->setText(tr("Transpose Aᵀ:"));
    if (m_transCopyBtn) m_transCopyBtn->setText(tr("📋 Copy"));

    // Arithmetic Tab
    if (m_arithALabel) m_arithALabel->setText(tr("Matrix A:"));
    if (m_arithBLabel) m_arithBLabel->setText(tr("Matrix B:"));
    if (m_arithResHeader) m_arithResHeader->setText(tr("Arithmetic Result Matrix:"));
    if (m_arithCopyBtn) m_arithCopyBtn->setText(tr("📋 Copy Result"));

    // Solver Tab
    if (m_solverALabel) m_solverALabel->setText(tr("Coefficient Matrix A (m x n):"));
    if (m_solverBLabel) m_solverBLabel->setText(tr("Vector b (m x 1):"));
    if (m_solveBtn) m_solveBtn->setText(tr("⚡ Solve Ax = b"));
    if (m_pUniqueBtn) m_pUniqueBtn->setText(tr("Preset: Unique (2x2)"));
    if (m_pInfBtn) m_pInfBtn->setText(tr("Preset: Infinite (Underdetermined)"));
    if (m_pNoneBtn) m_pNoneBtn->setText(tr("Preset: Inconsistent (No Solution)"));
    if (m_solverResHeader) m_solverResHeader->setText(tr("Solution Result:"));
    if (m_solverCopyBtn) m_solverCopyBtn->setText(tr("📋 Copy Solution"));
}

void MatrixPage::setupSingleMatrixTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    // Input Card
    auto* inputCard = new QFrame(tab);
    ui::styleCard(inputCard);
    auto* inputLayout = new QVBoxLayout(inputCard);
    inputLayout->setContentsMargins(16, 14, 16, 14);
    inputLayout->setSpacing(10);

    auto* headerRow = new QHBoxLayout;
    m_matrixAHeaderLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    m_matrixAHeaderLabel->setWordWrap(true);
    headerRow->addWidget(m_matrixAHeaderLabel, 1);

    m_pasteMatrixABtn = new ElaPushButton({}, inputCard);
    connect(m_pasteMatrixABtn, &ElaPushButton::clicked, this, [this] {
        m_matrixAEdit->setPlainText(qApp->clipboard()->text());
        analyzeMatrixA();
    });
    headerRow->addWidget(m_pasteMatrixABtn);
    inputLayout->addLayout(headerRow);

    m_matrixAEdit = new ElaPlainTextEdit(inputCard);
    m_matrixAEdit->setFont(ui::monoFont(10));
    m_matrixAEdit->setPlainText("1  2  3\n0  1  4\n5  6  0");
    m_matrixAEdit->setMinimumHeight(80);
    m_matrixAEdit->setMaximumHeight(120);
    inputLayout->addWidget(m_matrixAEdit);

    // Presets Row
    m_singlePresetsLabel = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    inputLayout->addWidget(m_singlePresetsLabel);
    auto* pRow = new ElaFlowLayout(0, 8, 6);
    pRow->setIsAnimation(false);

    auto setMatrix = [this](const QString& text) {
        m_matrixAEdit->setPlainText(text);
        analyzeMatrixA();
    };

    auto* pId = new ElaPushButton("Identity 3x3", inputCard);
    connect(pId, &ElaPushButton::clicked, this, [setMatrix] { setMatrix("1 0 0\n0 1 0\n0 0 1"); });
    pRow->addWidget(pId);

    auto* pSym = new ElaPushButton("Symmetric 3x3", inputCard);
    connect(pSym, &ElaPushButton::clicked, this, [setMatrix] { setMatrix("2 -1 0\n-1 2 -1\n0 -1 2"); });
    pRow->addWidget(pSym);

    auto* pHilb = new ElaPushButton("Hilbert 3x3", inputCard);
    connect(pHilb, &ElaPushButton::clicked, this, [setMatrix] { setMatrix("1  0.5  0.3333\n0.5  0.3333  0.25\n0.3333  0.25  0.2"); });
    pRow->addWidget(pHilb);

    auto* pSing = new ElaPushButton("Singular 3x3", inputCard);
    connect(pSing, &ElaPushButton::clicked, this, [setMatrix] { setMatrix("1 2 3\n2 4 6\n3 6 9"); });
    pRow->addWidget(pSing);

    inputLayout->addLayout(pRow);

    connect(m_matrixAEdit, &QPlainTextEdit::textChanged, this, [this] {
        if (m_analyzeDebounceTimer) {
            m_analyzeDebounceTimer->start();
        }
    });
    tabLayout->addWidget(inputCard);

    // Results Card
    auto* resCard = new QFrame(tab);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(10);

    auto* metrics = new QFormLayout;
    metrics->setRowWrapPolicy(QFormLayout::WrapLongRows);
    metrics->setHorizontalSpacing(16);
    metrics->setVerticalSpacing(8);

    m_detHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    m_detLabel = ui::label("-", 12, ui::Tone::Primary, resCard);
    {
        QFont f = m_detLabel->font();
        f.setBold(true);
        m_detLabel->setFont(f);
    }
    metrics->addRow(m_detHeaderLabel, m_detLabel);

    m_traceHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    m_traceLabel = ui::label("-", 10, ui::Tone::Primary, resCard);
    metrics->addRow(m_traceHeaderLabel, m_traceLabel);

    m_rankHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    m_rankLabel = ui::label("-", 10, ui::Tone::Primary, resCard);
    metrics->addRow(m_rankHeaderLabel, m_rankLabel);

    m_symHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    m_symLabel = ui::label("-", 10, ui::Tone::Primary, resCard);
    metrics->addRow(m_symHeaderLabel, m_symLabel);

    m_eigenHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resCard);
    m_eigenLabel = ui::label("-", 10, ui::Tone::Success, resCard);
    m_eigenLabel->setWordWrap(true);
    metrics->addRow(m_eigenHeaderLabel, m_eigenLabel);

    resLayout->addLayout(metrics);

    // Sub-cards for Inverse, RREF, Transpose
    auto* matsLayout = new QHBoxLayout;
    m_matrixOutputs = matsLayout;
    matsLayout->setSpacing(12);

    auto makeDisplayBox = [this, resCard](QLabel*& titleLabel, ElaPushButton*& copyBtn, ElaPlainTextEdit*& edit) {
        auto* box = new QVBoxLayout;
        auto* header = new QHBoxLayout;
        titleLabel = ui::label({}, 9, ui::Tone::Primary, resCard);
        titleLabel->setWordWrap(true);
        header->addWidget(titleLabel, 1);
        copyBtn = new ElaPushButton({}, resCard);
        header->addWidget(copyBtn);
        box->addLayout(header);

        edit = new ElaPlainTextEdit(resCard);
        edit->setFont(ui::monoFont(9));
        edit->setReadOnly(true);
        edit->setMinimumHeight(100);
        edit->setMaximumHeight(130);
        box->addWidget(edit);
        connect(copyBtn, &ElaPushButton::clicked, this, [edit] {
            qApp->clipboard()->setText(edit->toPlainText());
        });
        return box;
    };

    matsLayout->addLayout(makeDisplayBox(m_invHeaderLabel, m_invCopyBtn, m_inverseDisplay));
    matsLayout->addLayout(makeDisplayBox(m_rrefHeaderLabel, m_rrefCopyBtn, m_rrefDisplay));
    matsLayout->addLayout(makeDisplayBox(m_transHeaderLabel, m_transCopyBtn, m_transposeDisplay));
    m_inverseDisplay->setObjectName("matrixInverseOutput");
    m_rrefDisplay->setObjectName("matrixRrefOutput");
    m_transposeDisplay->setObjectName("matrixTransposeOutput");
    resLayout->addLayout(matsLayout);

    tabLayout->addWidget(resCard);
    tabLayout->addStretch();
}

void MatrixPage::setupArithmeticTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    auto* inputCard = new QFrame(tab);
    ui::styleCard(inputCard);
    auto* inLayout = new QVBoxLayout(inputCard);
    inLayout->setContentsMargins(16, 14, 16, 14);
    inLayout->setSpacing(10);

    auto* editorsRow = new QHBoxLayout;
    m_arithmeticInputs = editorsRow;

    auto* boxA = new QVBoxLayout;
    m_arithALabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    boxA->addWidget(m_arithALabel);
    m_arithAEdit = new ElaPlainTextEdit(inputCard);
    m_arithAEdit->setObjectName("matrixArithmeticA");
    m_arithAEdit->setFont(ui::monoFont(10));
    m_arithAEdit->setPlainText("1  2\n3  4");
    m_arithAEdit->setMinimumHeight(80);
    boxA->addWidget(m_arithAEdit);
    editorsRow->addLayout(boxA);

    auto* boxB = new QVBoxLayout;
    m_arithBLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    boxB->addWidget(m_arithBLabel);
    m_arithBEdit = new ElaPlainTextEdit(inputCard);
    m_arithBEdit->setObjectName("matrixArithmeticB");
    m_arithBEdit->setFont(ui::monoFont(10));
    m_arithBEdit->setPlainText("5  6\n7  8");
    m_arithBEdit->setMinimumHeight(80);
    boxB->addWidget(m_arithBEdit);
    editorsRow->addLayout(boxB);

    inLayout->addLayout(editorsRow);

    // Operations buttons
    auto* opsRow = new ElaFlowLayout(0, 8, 8);
    opsRow->setIsAnimation(false);
    m_arithAddBtn = new ElaPushButton("A + B", inputCard);
    connect(m_arithAddBtn, &ElaPushButton::clicked, this, [this] { computeArithmetic("add"); });
    opsRow->addWidget(m_arithAddBtn);

    m_arithSubBtn = new ElaPushButton("A - B", inputCard);
    connect(m_arithSubBtn, &ElaPushButton::clicked, this, [this] { computeArithmetic("sub"); });
    opsRow->addWidget(m_arithSubBtn);

    m_arithMulBtn = new ElaPushButton("A × B", inputCard);
    ui::primaryButton(m_arithMulBtn);
    connect(m_arithMulBtn, &ElaPushButton::clicked, this, [this] { computeArithmetic("mul"); });
    opsRow->addWidget(m_arithMulBtn);

    m_arithA2Btn = new ElaPushButton("A²", inputCard);
    connect(m_arithA2Btn, &ElaPushButton::clicked, this, [this] { computeArithmetic("a2"); });
    opsRow->addWidget(m_arithA2Btn);

    m_arithB2Btn = new ElaPushButton("B²", inputCard);
    connect(m_arithB2Btn, &ElaPushButton::clicked, this, [this] { computeArithmetic("b2"); });
    opsRow->addWidget(m_arithB2Btn);

    m_arithStatusLabel = ui::label("", 9, ui::Tone::Secondary, inputCard);
    m_arithStatusLabel->setWordWrap(true);
    inLayout->addLayout(opsRow);
    inLayout->addWidget(m_arithStatusLabel);

    tabLayout->addWidget(inputCard);

    // Result Card
    auto* resCard = new QFrame(tab);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(10);

    auto* resHeader = new QHBoxLayout;
    m_arithResHeader = ui::label({}, 11, ui::Tone::Primary, resCard);
    m_arithResHeader->setWordWrap(true);
    resHeader->addWidget(m_arithResHeader, 1);
    m_arithCopyBtn = new ElaPushButton({}, resCard);
    connect(m_arithCopyBtn, &ElaPushButton::clicked, this, [this] {
        if (m_arithResultEdit) qApp->clipboard()->setText(m_arithResultEdit->toPlainText());
    });
    resHeader->addWidget(m_arithCopyBtn);
    resLayout->addLayout(resHeader);

    m_arithResultEdit = new ElaPlainTextEdit(resCard);
    m_arithResultEdit->setFont(ui::monoFont(10));
    m_arithResultEdit->setReadOnly(true);
    m_arithResultEdit->setMinimumHeight(100);
    resLayout->addWidget(m_arithResultEdit);

    tabLayout->addWidget(resCard);
    tabLayout->addStretch();
}

void MatrixPage::setupSolverTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    auto* inputCard = new QFrame(tab);
    ui::styleCard(inputCard);
    auto* inLayout = new QVBoxLayout(inputCard);
    inLayout->setContentsMargins(16, 14, 16, 14);
    inLayout->setSpacing(10);

    auto* editorsRow = new QHBoxLayout;
    m_solverInputs = editorsRow;

    auto* boxA = new QVBoxLayout;
    m_solverALabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    m_solverALabel->setWordWrap(true);
    boxA->addWidget(m_solverALabel);
    m_solverAEdit = new ElaPlainTextEdit(inputCard);
    m_solverAEdit->setFont(ui::monoFont(10));
    m_solverAEdit->setPlainText("2  1  -1\n-3 -1  2\n-2  1  2");
    m_solverAEdit->setMinimumHeight(80);
    boxA->addWidget(m_solverAEdit);
    editorsRow->addLayout(boxA, 3);

    auto* boxB = new QVBoxLayout;
    m_solverBLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    m_solverBLabel->setWordWrap(true);
    boxB->addWidget(m_solverBLabel);
    m_solverBEdit = new ElaPlainTextEdit(inputCard);
    m_solverBEdit->setFont(ui::monoFont(10));
    m_solverBEdit->setPlainText("8\n-11\n-3");
    m_solverBEdit->setMinimumHeight(80);
    boxB->addWidget(m_solverBEdit);
    editorsRow->addLayout(boxB, 1);

    inLayout->addLayout(editorsRow);

    auto* btnRow = new ElaFlowLayout(0, 8, 6);
    btnRow->setIsAnimation(false);
    m_solveBtn = new ElaPushButton({}, inputCard);
    ui::primaryButton(m_solveBtn);
    connect(m_solveBtn, &ElaPushButton::clicked, this, &MatrixPage::solveSystem);
    btnRow->addWidget(m_solveBtn);

    m_pUniqueBtn = new ElaPushButton({}, inputCard);
    connect(m_pUniqueBtn, &ElaPushButton::clicked, this, [this] {
        m_solverAEdit->setPlainText("3  2\n1  2");
        m_solverBEdit->setPlainText("7\n5");
        solveSystem();
    });
    btnRow->addWidget(m_pUniqueBtn);

    m_pInfBtn = new ElaPushButton({}, inputCard);
    connect(m_pInfBtn, &ElaPushButton::clicked, this, [this] {
        m_solverAEdit->setPlainText("1  2  3\n2  4  6");
        m_solverBEdit->setPlainText("4\n8");
        solveSystem();
    });
    btnRow->addWidget(m_pInfBtn);

    m_pNoneBtn = new ElaPushButton({}, inputCard);
    connect(m_pNoneBtn, &ElaPushButton::clicked, this, [this] {
        m_solverAEdit->setPlainText("1  1\n1  1");
        m_solverBEdit->setPlainText("2\n3");
        solveSystem();
    });
    btnRow->addWidget(m_pNoneBtn);

    inLayout->addLayout(btnRow);

    tabLayout->addWidget(inputCard);

    // Result Card
    auto* resCard = new QFrame(tab);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(10);

    auto* resHeader = new QHBoxLayout;
    m_solverResHeader = ui::label({}, 11, ui::Tone::Primary, resCard);
    m_solverResHeader->setWordWrap(true);
    resHeader->addWidget(m_solverResHeader, 1);
    m_solverStatusLabel = ui::label("-", 10, ui::Tone::Success, resCard);
    {
        QFont f = m_solverStatusLabel->font();
        f.setBold(true);
        m_solverStatusLabel->setFont(f);
    }
    m_solverStatusLabel->setWordWrap(true);

    m_solverCopyBtn = new ElaPushButton({}, resCard);
    connect(m_solverCopyBtn, &ElaPushButton::clicked, this, [this] {
        if (m_solverResultLabel) qApp->clipboard()->setText(m_solverResultLabel->text());
    });
    resHeader->addWidget(m_solverCopyBtn);
    resLayout->addLayout(resHeader);
    resLayout->addWidget(m_solverStatusLabel);

    m_solverResultLabel = ui::label("-", 14, ui::Tone::Primary, resCard);
    {
        QFont f = m_solverResultLabel->font();
        f.setBold(true);
        m_solverResultLabel->setFont(f);
    }
    m_solverResultLabel->setWordWrap(true);
    resLayout->addWidget(m_solverResultLabel);

    tabLayout->addWidget(resCard);
    tabLayout->addStretch();
}

void MatrixPage::analyzeMatrixA() {
    if (m_analyzeDebounceTimer) {
        m_analyzeDebounceTimer->stop();
    }
    if (!m_matrixAEdit || !m_detLabel) return;

    const quint64 rev = ++m_analyzeRevision;
    if (m_analyzeGeneration) {
        m_analyzeGeneration->store(rev, std::memory_order_relaxed);
    }
    Matrix A = MatrixMath::parseMatrix(m_matrixAEdit->toPlainText());
    if (A.rows == 0 || A.cols == 0) {
        m_detLabel->setText("-");
        m_traceLabel->setText("-");
        m_rankLabel->setText("-");
        m_symLabel->setText("-");
        m_eigenLabel->setText("-");
        m_inverseDisplay->setPlainText("[]");
        m_rrefDisplay->setPlainText("[]");
        m_transposeDisplay->setPlainText("[]");
        return;
    }

    if (std::max(A.rows, A.cols) <= 3 || !m_analyzeWatcher) {
        applyAnalysisResult(MatrixMath::analyze(A));
        return;
    }

    m_eigenLabel->setText(tr("Computing..."));
    const auto generation = m_analyzeGeneration;
    m_analyzeWatcher->setFuture(QtConcurrent::run([A, rev, generation]() {
        AnalysisRunResult runRes;
        runRes.revision = rev;
        if (generation && generation->load(std::memory_order_relaxed) != rev) {
            return runRes;
        }
        runRes.analysis = MatrixMath::analyze(A);
        return runRes;
    }));
}

void MatrixPage::applyAnalysisResult(const MatrixAnalysis& an) {
    m_detLabel->setText(an.hasDeterminant ? QString::number(an.determinant, 'g', 6) : "N/A (Non-square)");
    m_traceLabel->setText(an.hasTrace ? QString::number(an.trace, 'g', 6) : "N/A (Non-square)");
    m_rankLabel->setText(QString::number(an.rank));
    m_symLabel->setText(an.isSquare ? (an.isSymmetric ? tr("Yes") : tr("No")) : "N/A");

    if (!an.eigenvalues.isEmpty()) {
        QStringList eStrs;
        for (const auto& ev : an.eigenvalues) {
            if (std::abs(ev.imag()) < 1e-9) {
                eStrs.append(QString::number(ev.real(), 'g', 5));
            } else {
                QString s = (ev.imag() >= 0) ? "+" : "-";
                eStrs.append(QString("%1 %2 %3 i").arg(QString::number(ev.real(), 'g', 4), s, QString::number(std::abs(ev.imag()), 'g', 4)));
            }
        }
        m_eigenLabel->setText(eStrs.join(",  "));
    } else {
        m_eigenLabel->setText("N/A");
    }

    if (an.inverse) {
        m_inverseDisplay->setPlainText(MatrixMath::formatMatrix(*an.inverse));
    } else {
        m_inverseDisplay->setPlainText(an.isSquare ? tr("Singular matrix: No inverse exists (det = 0)") : tr("Non-square matrix: No inverse"));
    }

    m_rrefDisplay->setPlainText(MatrixMath::formatMatrix(an.rref));
    m_transposeDisplay->setPlainText(MatrixMath::formatMatrix(an.transpose));
}

void MatrixPage::computeArithmetic(const QString& op) {
    m_lastArithmeticOp = op;
    if (!m_arithAEdit || !m_arithBEdit || !m_arithResultEdit) return;

    Matrix A = MatrixMath::parseMatrix(m_arithAEdit->toPlainText());
    Matrix B = MatrixMath::parseMatrix(m_arithBEdit->toPlainText());

    Matrix R;
    if (op == "add") {
        if (A.rows != B.rows || A.cols != B.cols) {
            m_arithStatusLabel->setText(tr("Error: Dimensions must match for addition"));
            m_arithResultEdit->setPlainText("[]");
            return;
        }
        R = MatrixMath::add(A, B);
        m_arithStatusLabel->setText(tr("Computed A + B"));
    } else if (op == "sub") {
        if (A.rows != B.rows || A.cols != B.cols) {
            m_arithStatusLabel->setText(tr("Error: Dimensions must match for subtraction"));
            m_arithResultEdit->setPlainText("[]");
            return;
        }
        R = MatrixMath::subtract(A, B);
        m_arithStatusLabel->setText(tr("Computed A - B"));
    } else if (op == "mul") {
        if (A.cols != B.rows) {
            m_arithStatusLabel->setText(tr("Error: A.cols must equal B.rows for multiplication"));
            m_arithResultEdit->setPlainText("[]");
            return;
        }
        R = MatrixMath::multiply(A, B);
        m_arithStatusLabel->setText(tr("Computed A × B"));
    } else if (op == "a2") {
        if (!A.isSquare()) {
            m_arithStatusLabel->setText(tr("Error: A must be square to square"));
            m_arithResultEdit->setPlainText("[]");
            return;
        }
        R = MatrixMath::multiply(A, A);
        m_arithStatusLabel->setText(tr("Computed A²"));
    } else if (op == "b2") {
        if (!B.isSquare()) {
            m_arithStatusLabel->setText(tr("Error: B must be square to square"));
            m_arithResultEdit->setPlainText("[]");
            return;
        }
        R = MatrixMath::multiply(B, B);
        m_arithStatusLabel->setText(tr("Computed B²"));
    }

    m_arithResultEdit->setPlainText(MatrixMath::formatMatrix(R));
}

void MatrixPage::solveSystem() {
    if (!m_solverAEdit || !m_solverBEdit || !m_solverResultLabel) return;

    Matrix A = MatrixMath::parseMatrix(m_solverAEdit->toPlainText());
    Matrix BMat = MatrixMath::parseMatrix(m_solverBEdit->toPlainText());

    std::vector<double> b;
    for (double val : BMat.data) {
        b.push_back(val);
    }

    auto sol = MatrixMath::solveLinearSystem(A, b);

    if (sol.status == LinearSystemStatus::UniqueSolution) {
        m_solverStatusLabel->setText(tr("✔ Unique Solution"));
        ui::setTone(m_solverStatusLabel, ui::Tone::Success);
    } else if (sol.status == LinearSystemStatus::InfiniteSolutions) {
        m_solverStatusLabel->setText(tr("♾ Infinitely Many Solutions"));
        ui::setTone(m_solverStatusLabel, ui::Tone::Primary);
    } else {
        m_solverStatusLabel->setText(tr("✖ Inconsistent: No Solution"));
        ui::setTone(m_solverStatusLabel, ui::Tone::Danger);
    }

    m_solverResultLabel->setText(sol.summary);
}

} // namespace matrix
