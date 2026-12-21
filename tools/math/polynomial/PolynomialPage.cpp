#include "PolynomialPage.h"
#include "UiTheme.h"

#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

namespace poly {

PolynomialPage::PolynomialPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("polynomialPage");

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setObjectName("polynomialScroll");
    ui::styleToolScrollArea(scroll);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    setupUI(content);
    retranslate();
    onDegreeChanged(1); // Default to Degree 2 (Quadratic)
}

void PolynomialPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        solvePolynomial();
    }
}

void PolynomialPage::retranslate() {
    m_title->setText(tr("Polynomial Solver"));
    m_hint->setText(tr("Find real and complex roots of equations of degree 1–4."));

    if (m_degreeLabel) m_degreeLabel->setText(tr("Equation Degree:"));
    if (m_degreeCombo) {
        const int cur = m_degreeCombo->currentIndex();
        m_degreeCombo->blockSignals(true);
        m_degreeCombo->clear();
        m_degreeCombo->addItem(tr("Degree 1: Linear (ax + b = 0)"), 1);
        m_degreeCombo->addItem(tr("Degree 2: Quadratic (ax² + bx + c = 0)"), 2);
        m_degreeCombo->addItem(tr("Degree 3: Cubic (ax³ + bx² + cx + d = 0)"), 3);
        m_degreeCombo->addItem(tr("Degree 4: Quartic (ax⁴ + bx³ + cx² + dx + e = 0)"), 4);
        for (int i = 0; i < m_degreeCombo->count(); ++i) {
            m_degreeCombo->setItemData(i, m_degreeCombo->itemText(i), Qt::ToolTipRole);
        }
        m_degreeCombo->setCurrentIndex(cur >= 0 ? cur : 1);
        m_degreeCombo->setToolTip(m_degreeCombo->currentText());
        m_degreeCombo->blockSignals(false);
    }

    if (m_presetsLabel) m_presetsLabel->setText(tr("Presets:"));
    if (m_resHeaderLabel) m_resHeaderLabel->setText(tr("Solutions & Analysis:"));
    if (m_copyBtn) m_copyBtn->setText(tr("📋 Copy All Roots"));

    if (m_rootsTable) {
        m_rootsTable->setHorizontalHeaderLabels({
            tr("Root #"), tr("Value (x)"), tr("Type"), tr("Multiplicity")
        });
    }
}

void PolynomialPage::setupUI(QWidget* content) {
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

    // Degree Selection & Input Card
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputLayout = new QVBoxLayout(inputCard);
    inputLayout->setContentsMargins(16, 14, 16, 14);
    inputLayout->setSpacing(12);

    m_degreeLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    m_degreeCombo = new ElaComboBox(inputCard);
    m_degreeCombo->setObjectName("polynomialDegree");
    m_degreeCombo->setMinimumContentsLength(14);
    m_degreeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_degreeLabel->setBuddy(m_degreeCombo);
    inputLayout->addWidget(m_degreeLabel);
    inputLayout->addWidget(m_degreeCombo);

    // Coefficients Flow
    auto* coeffRow = new ElaFlowLayout(0, 6, 8);
    coeffRow->setIsAnimation(false);

    m_coeffA = new ElaLineEdit(inputCard);
    m_coeffB = new ElaLineEdit(inputCard);
    m_coeffC = new ElaLineEdit(inputCard);
    m_coeffD = new ElaLineEdit(inputCard);
    m_coeffE = new ElaLineEdit(inputCard);

    m_coeffA->setText("1");
    m_coeffB->setText("-5");
    m_coeffC->setText("6");
    m_coeffD->setText("0");
    m_coeffE->setText("0");

    m_labelA = ui::label("x⁴ +", 10, ui::Tone::Secondary, inputCard);
    m_labelB = ui::label("x³ +", 10, ui::Tone::Secondary, inputCard);
    m_labelC = ui::label("x² +", 10, ui::Tone::Secondary, inputCard);
    m_labelD = ui::label("x +", 10, ui::Tone::Secondary, inputCard);
    m_labelE = ui::label("= 0", 10, ui::Tone::Secondary, inputCard);

    const std::array edits{m_coeffA, m_coeffB, m_coeffC, m_coeffD, m_coeffE};
    const std::array suffixes{m_labelA, m_labelB, m_labelC, m_labelD, m_labelE};
    for (int i = 0; i < static_cast<int>(m_coefficientTerms.size()); ++i) {
        auto* term = new QWidget(inputCard);
        term->setObjectName(QStringLiteral("polynomialTerm%1").arg(i));
        auto* termLayout = new QHBoxLayout(term);
        termLayout->setContentsMargins(0, 0, 0, 0);
        termLayout->setSpacing(6);
        edits[i]->setObjectName(QStringLiteral("polynomialCoefficient%1").arg(i));
        edits[i]->setMinimumWidth(56);
        edits[i]->setMaximumWidth(100);
        suffixes[i]->setBuddy(edits[i]);
        termLayout->addWidget(edits[i]);
        termLayout->addWidget(suffixes[i]);
        m_coefficientTerms[i] = term;
        coeffRow->addWidget(term);
    }
    inputLayout->addLayout(coeffRow);

    // Quick Presets Flow
    auto* pRow = new ElaFlowLayout(0, 8, 8);
    pRow->setIsAnimation(false);
    m_presetsLabel = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    inputLayout->addWidget(m_presetsLabel);

    auto* p1 = new ElaPushButton("x² - 5x + 6 = 0", inputCard);
    connect(p1, &ElaPushButton::clicked, this, [this] { applyPreset(2, {1, -5, 6}); });
    pRow->addWidget(p1);

    auto* p2 = new ElaPushButton("x² + 1 = 0", inputCard);
    connect(p2, &ElaPushButton::clicked, this, [this] { applyPreset(2, {1, 0, 1}); });
    pRow->addWidget(p2);

    auto* p3 = new ElaPushButton("x³ - 3x + 1 = 0", inputCard);
    connect(p3, &ElaPushButton::clicked, this, [this] { applyPreset(3, {1, 0, -3, 1}); });
    pRow->addWidget(p3);

    auto* p4 = new ElaPushButton("x³ - 1 = 0", inputCard);
    connect(p4, &ElaPushButton::clicked, this, [this] { applyPreset(3, {1, 0, 0, -1}); });
    pRow->addWidget(p4);

    auto* p5 = new ElaPushButton("x⁴ - 5x² + 4 = 0", inputCard);
    connect(p5, &ElaPushButton::clicked, this, [this] { applyPreset(4, {1, 0, -5, 0, 4}); });
    pRow->addWidget(p5);

    auto* p6 = new ElaPushButton("x⁴ + 1 = 0", inputCard);
    connect(p6, &ElaPushButton::clicked, this, [this] { applyPreset(4, {1, 0, 0, 0, 1}); });
    pRow->addWidget(p6);

    inputLayout->addLayout(pRow);

    connect(m_degreeCombo, &ElaComboBox::currentIndexChanged, this, &PolynomialPage::onDegreeChanged);
    connect(m_coeffA, &ElaLineEdit::textChanged, this, &PolynomialPage::solvePolynomial);
    connect(m_coeffB, &ElaLineEdit::textChanged, this, &PolynomialPage::solvePolynomial);
    connect(m_coeffC, &ElaLineEdit::textChanged, this, &PolynomialPage::solvePolynomial);
    connect(m_coeffD, &ElaLineEdit::textChanged, this, &PolynomialPage::solvePolynomial);
    connect(m_coeffE, &ElaLineEdit::textChanged, this, &PolynomialPage::solvePolynomial);

    contentLayout->addWidget(inputCard);

    // Results Card
    auto* resCard = new QFrame(content);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(12);

    auto* resHeader = new QHBoxLayout;
    m_resHeaderLabel = ui::label({}, 11, ui::Tone::Primary, resCard);
    m_resHeaderLabel->setWordWrap(true);
    resHeader->addWidget(m_resHeaderLabel, 1);
    m_copyBtn = new ElaPushButton({}, resCard);
    connect(m_copyBtn, &ElaPushButton::clicked, this, [this] {
        if (!m_rootsTable) return;
        QStringList lines;
        lines << m_equationLabel->text();
        lines << m_summaryLabel->text();
        for (int i = 0; i < m_rootsTable->rowCount(); ++i) {
            lines << QString("%1: %2 (%3, Multiplicity %4)")
                .arg(m_rootsTable->item(i, 0)->text())
                .arg(m_rootsTable->item(i, 1)->text())
                .arg(m_rootsTable->item(i, 2)->text())
                .arg(m_rootsTable->item(i, 3)->text());
        }
        qApp->clipboard()->setText(lines.join("\n"));
    });
    resHeader->addWidget(m_copyBtn);
    resLayout->addLayout(resHeader);

    m_equationLabel = ui::label("-", 14, ui::Tone::Primary, resCard);
    {
        QFont f = m_equationLabel->font();
        f.setBold(true);
        m_equationLabel->setFont(f);
    }
    m_equationLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_equationLabel->setWordWrap(true);
    resLayout->addWidget(m_equationLabel);

    m_summaryLabel = ui::label("-", 10, ui::Tone::Secondary, resCard);
    m_summaryLabel->setWordWrap(true);
    m_discriminantLabel = ui::label("", 10, ui::Tone::Secondary, resCard);
    m_discriminantLabel->setWordWrap(true);
    resLayout->addWidget(m_summaryLabel);
    resLayout->addWidget(m_discriminantLabel);

    m_rootsTable = new QTableWidget(resCard);
    m_rootsTable->setObjectName("polynomialRoots");
    ui::styleTableWidget(m_rootsTable);
    m_rootsTable->setColumnCount(4);
    m_rootsTable->horizontalHeader()->setMinimumSectionSize(64);
    m_rootsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_rootsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_rootsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_rootsTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_rootsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_rootsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_rootsTable->setMinimumHeight(150);
    resLayout->addWidget(m_rootsTable);

    contentLayout->addWidget(resCard);
    contentLayout->addStretch();
}

void PolynomialPage::updateInputVisibility(int degree) {
    const std::array labels{m_labelA, m_labelB, m_labelC, m_labelD, m_labelE};
    static const std::array suffixes{QStringLiteral("= 0"), QStringLiteral("x +"), QStringLiteral("x² +"),
                                     QStringLiteral("x³ +"), QStringLiteral("x⁴ +")};
    for (int i = 0; i < static_cast<int>(m_coefficientTerms.size()); ++i) {
        const int power = degree - i;
        const bool visible = power >= 0 && power < static_cast<int>(suffixes.size());
        if (visible) labels[i]->setText(suffixes[power]);
        m_coefficientTerms[i]->setVisible(visible);
    }
}

void PolynomialPage::onDegreeChanged(int) {
    m_degreeCombo->setToolTip(m_degreeCombo->currentText());
    int degree = m_degreeCombo->currentData().toInt();
    updateInputVisibility(degree);
    solvePolynomial();
}

void PolynomialPage::applyPreset(int degree, const QList<double>& coeffs) {
    {
        const QSignalBlocker bDeg(m_degreeCombo);
        const QSignalBlocker bA(m_coeffA);
        const QSignalBlocker bB(m_coeffB);
        const QSignalBlocker bC(m_coeffC);
        const QSignalBlocker bD(m_coeffD);
        const QSignalBlocker bE(m_coeffE);

        int idx = m_degreeCombo->findData(degree);
        if (idx >= 0) {
            m_degreeCombo->setCurrentIndex(idx);
            m_degreeCombo->setToolTip(m_degreeCombo->currentText());
        }
        updateInputVisibility(degree);

        if (degree == 1 && coeffs.size() >= 2) {
            m_coeffA->setText(QString::number(coeffs[0]));
            m_coeffB->setText(QString::number(coeffs[1]));
        } else if (degree == 2 && coeffs.size() >= 3) {
            m_coeffA->setText(QString::number(coeffs[0]));
            m_coeffB->setText(QString::number(coeffs[1]));
            m_coeffC->setText(QString::number(coeffs[2]));
        } else if (degree == 3 && coeffs.size() >= 4) {
            m_coeffA->setText(QString::number(coeffs[0]));
            m_coeffB->setText(QString::number(coeffs[1]));
            m_coeffC->setText(QString::number(coeffs[2]));
            m_coeffD->setText(QString::number(coeffs[3]));
        } else if (degree == 4 && coeffs.size() >= 5) {
            m_coeffA->setText(QString::number(coeffs[0]));
            m_coeffB->setText(QString::number(coeffs[1]));
            m_coeffC->setText(QString::number(coeffs[2]));
            m_coeffD->setText(QString::number(coeffs[3]));
            m_coeffE->setText(QString::number(coeffs[4]));
        }
    }

    solvePolynomial();
}

void PolynomialPage::solvePolynomial() {
    if (!m_degreeCombo || !m_equationLabel || !m_rootsTable) return;

    int degree = m_degreeCombo->currentData().toInt();
    QList<double> coeffs;

    bool ok = true;
    double a = m_coeffA->text().toDouble(&ok);
    coeffs.append(ok ? a : 0.0);

    double b = m_coeffB->text().toDouble(&ok);
    coeffs.append(ok ? b : 0.0);

    if (degree >= 2) {
        double c = m_coeffC->text().toDouble(&ok);
        coeffs.append(ok ? c : 0.0);
    }
    if (degree >= 3) {
        double d = m_coeffD->text().toDouble(&ok);
        coeffs.append(ok ? d : 0.0);
    }
    if (degree >= 4) {
        double e = m_coeffE->text().toDouble(&ok);
        coeffs.append(ok ? e : 0.0);
    }

    auto res = PolynomialSolver::solve(coeffs);

    m_equationLabel->setText(res.equationString);
    m_summaryLabel->setText(QString("%1 | %2 %3, %4 %5")
        .arg(res.summary)
        .arg(tr("Real roots:")).arg(res.realRootCount)
        .arg(tr("Complex pairs:")).arg(res.complexPairCount));

    if (res.hasDiscriminant) {
        m_discriminantLabel->setText(QString("%1 = %2").arg(tr("Discriminant Δ")).arg(QString::number(res.discriminant, 'g', 6)));
    }
    m_discriminantLabel->setVisible(res.hasDiscriminant);

    m_rootsTable->setRowCount(res.roots.size());
    for (int i = 0; i < res.roots.size(); ++i) {
        const auto& r = res.roots[i];
        m_rootsTable->setItem(i, 0, new QTableWidgetItem(QString("x_%1").arg(i + 1)));
        auto* value = new QTableWidgetItem(r.formatted);
        value->setToolTip(r.formatted);
        m_rootsTable->setItem(i, 1, value);

        QString typeStr = r.isReal
            ? (r.multiplicity > 1 ? tr("Real (Multiple)") : tr("Real (Simple)"))
            : tr("Complex Conjugate");
        m_rootsTable->setItem(i, 2, new QTableWidgetItem(typeStr));
        m_rootsTable->setItem(i, 3, new QTableWidgetItem(QString::number(r.multiplicity)));
    }
}

} // namespace poly
