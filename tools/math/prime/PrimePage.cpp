#include "PrimePage.h"
#include "PrimeMath.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QVBoxLayout>

namespace prime {

PrimePage::PrimePage(QWidget* parent) : ToolPage(parent) {
    setObjectName("primePage");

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
    m_title = ui::label(tr("Prime Factorization & Primality Tester"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("64-bit deterministic Miller-Rabin primality test, Pollard's rho prime factorization, divisor enumeration, and adjacent prime lookup."),
                       10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Input Card
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(16, 14, 16, 14);
    inputCardLayout->setSpacing(10);

    auto* inputHeader = ui::label(tr("Enter positive integer (up to 2^64 - 1):"), 10, ui::Tone::Primary, inputCard);
    inputCardLayout->addWidget(inputHeader);

    auto* inputRow = new QHBoxLayout;
    inputRow->setSpacing(10);

    m_inputEdit = new ElaLineEdit(inputCard);
    m_inputEdit->setPlaceholderText(tr("e.g. 75600, 2147483647, 1000000007, or 1234567890123456789"));
    m_inputEdit->setText("75600");

    m_analyzeBtn = new ElaPushButton(tr("🔍 Factorize & Test"), inputCard);
    ui::primaryButton(m_analyzeBtn);
    m_analyzeBtn->setMinimumHeight(36);
    m_analyzeBtn->setMinimumWidth(150);

    inputRow->addWidget(m_inputEdit, 1);
    inputRow->addWidget(m_analyzeBtn);
    inputCardLayout->addLayout(inputRow);

    // Presets and navigation row
    auto* presetRow = new QHBoxLayout;
    presetRow->setSpacing(8);

    auto* quickLabel = ui::label(tr("Presets:"), 9, ui::Tone::Secondary, inputCard);
    presetRow->addWidget(quickLabel);

    m_preset1Btn = new ElaPushButton("75600", inputCard);
    m_preset2Btn = new ElaPushButton("2147483647 (2^31 - 1)", inputCard);
    m_preset3Btn = new ElaPushButton("1000000007", inputCard);
    m_preset4Btn = new ElaPushButton("1234567890123456789", inputCard);

    for (auto* btn : {m_preset1Btn, m_preset2Btn, m_preset3Btn, m_preset4Btn}) {
        presetRow->addWidget(btn);
    }
    presetRow->addStretch();

    m_prevPrimeBtn = new ElaPushButton(tr("← Prev Prime"), inputCard);
    m_nextPrimeBtn = new ElaPushButton(tr("Next Prime →"), inputCard);
    presetRow->addWidget(m_prevPrimeBtn);
    presetRow->addWidget(m_nextPrimeBtn);

    inputCardLayout->addLayout(presetRow);
    contentLayout->addWidget(inputCard);

    // Primality Status Card
    auto* statusCard = new QFrame(content);
    ui::styleCard(statusCard);
    auto* statusCardLayout = new QHBoxLayout(statusCard);
    statusCardLayout->setContentsMargins(16, 14, 16, 14);
    statusCardLayout->setSpacing(16);

    m_statusBadge = new QLabel("-", statusCard);
    m_statusBadge->setMinimumWidth(180);
    m_statusBadge->setAlignment(Qt::AlignCenter);
    QFont badgeFont = m_statusBadge->font();
    badgeFont.setPointSize(12);
    badgeFont.setBold(true);
    m_statusBadge->setFont(badgeFont);
    m_statusBadge->setStyleSheet("padding: 8px 16px; border-radius: 8px; background: #262632; color: #FFFFFF;");
    statusCardLayout->addWidget(m_statusBadge);

    m_formattedNumberLabel = new QLabel("-", statusCard);
    QFont numFont("Consolas");
    numFont.setPointSize(15);
    numFont.setBold(true);
    m_formattedNumberLabel->setFont(numFont);
    m_formattedNumberLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    statusCardLayout->addWidget(m_formattedNumberLabel, 1);

    contentLayout->addWidget(statusCard);

    // Factorization Card
    auto* factorCard = new QFrame(content);
    ui::styleCard(factorCard);
    auto* factorCardLayout = new QVBoxLayout(factorCard);
    factorCardLayout->setContentsMargins(16, 14, 16, 14);
    factorCardLayout->setSpacing(10);

    auto* factorHeaderRow = new QHBoxLayout;
    auto* factorTitle = ui::label(tr("Prime Factorization Expression (标准分解式):"), 11, ui::Tone::Primary, factorCard);
    m_copyFactorsBtn = new ElaPushButton(tr("Copy Expression"), factorCard);

    factorHeaderRow->addWidget(factorTitle);
    factorHeaderRow->addStretch();
    factorHeaderRow->addWidget(m_copyFactorsBtn);
    factorCardLayout->addLayout(factorHeaderRow);

    m_factorsLabel = new QLabel("-", factorCard);
    QFont exprFont("Consolas");
    exprFont.setPointSize(16);
    exprFont.setBold(true);
    m_factorsLabel->setFont(exprFont);
    m_factorsLabel->setStyleSheet("color: #409EFF; padding: 6px 0;");
    m_factorsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    factorCardLayout->addWidget(m_factorsLabel);

    contentLayout->addWidget(factorCard);

    // Divisors & Number Theory Card
    auto* divisorCard = new QFrame(content);
    ui::styleCard(divisorCard);
    auto* divisorCardLayout = new QVBoxLayout(divisorCard);
    divisorCardLayout->setContentsMargins(16, 14, 16, 14);
    divisorCardLayout->setSpacing(10);

    auto* divHeaderRow = new QHBoxLayout;
    auto* divTitle = ui::label(tr("Divisor Properties & Enumeration (因数列表):"), 11, ui::Tone::Primary, divisorCard);
    m_copyDivisorsBtn = new ElaPushButton(tr("Copy All Divisors"), divisorCard);

    divHeaderRow->addWidget(divTitle);
    divHeaderRow->addStretch();
    divHeaderRow->addWidget(m_copyDivisorsBtn);
    divisorCardLayout->addLayout(divHeaderRow);

    m_statsLabel = ui::label(tr("Number of Divisors: - | Sum of Divisors: -"), 10, ui::Tone::Secondary, divisorCard);
    divisorCardLayout->addWidget(m_statsLabel);

    m_divisorsView = new ElaPlainTextEdit(divisorCard);
    m_divisorsView->setReadOnly(true);
    m_divisorsView->setFont(QFont("Consolas", 10));
    m_divisorsView->setMinimumHeight(110);
    m_divisorsView->setMaximumHeight(160);
    divisorCardLayout->addWidget(m_divisorsView);

    m_timeLabel = ui::label(tr("Ready."), 9, ui::Tone::Secondary, divisorCard);
    divisorCardLayout->addWidget(m_timeLabel);

    contentLayout->addWidget(divisorCard);

    // Connections
    connect(m_analyzeBtn, &ElaPushButton::clicked, this, &PrimePage::onAnalyzeClicked);
    connect(m_inputEdit, &ElaLineEdit::returnPressed, this, &PrimePage::onAnalyzeClicked);

    connect(m_preset1Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked("75600"); });
    connect(m_preset2Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked("2147483647"); });
    connect(m_preset3Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked("1000000007"); });
    connect(m_preset4Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked("1234567890123456789"); });

    connect(m_prevPrimeBtn, &ElaPushButton::clicked, this, &PrimePage::onPrevPrimeClicked);
    connect(m_nextPrimeBtn, &ElaPushButton::clicked, this, &PrimePage::onNextPrimeClicked);

    connect(m_copyFactorsBtn, &ElaPushButton::clicked, this, &PrimePage::onCopyFactorsClicked);
    connect(m_copyDivisorsBtn, &ElaPushButton::clicked, this, &PrimePage::onCopyDivisorsClicked);

    // Initial analysis
    runAnalysis(75600);
}

void PrimePage::onAnalyzeClicked() {
    QString clean = m_inputEdit->text().trimmed();
    clean.remove(',');
    clean.remove(' ');
    clean.remove('_');

    bool ok = false;
    uint64_t val = clean.toULongLong(&ok);
    if (!ok) {
        m_statusBadge->setText(tr("INVALID NUMBER"));
        m_statusBadge->setStyleSheet("padding: 8px 16px; border-radius: 8px; background: #402020; border: 1px solid #F56C6C; color: #F56C6C;");
        m_factorsLabel->setText(tr("Please enter a valid 64-bit unsigned integer (0 ~ 18,446,744,073,709,551,615)."));
        return;
    }

    runAnalysis(val);
}

void PrimePage::onPrevPrimeClicked() {
    if (m_lastResult.prevPrime > 0) {
        m_inputEdit->setText(QString::number(m_lastResult.prevPrime));
        runAnalysis(m_lastResult.prevPrime);
    }
}

void PrimePage::onNextPrimeClicked() {
    if (m_lastResult.nextPrime > 0) {
        m_inputEdit->setText(QString::number(m_lastResult.nextPrime));
        runAnalysis(m_lastResult.nextPrime);
    }
}

void PrimePage::onPresetClicked(const QString& val) {
    m_inputEdit->setText(val);
    onAnalyzeClicked();
}

void PrimePage::runAnalysis(uint64_t n) {
    m_lastResult = PrimeMath::analyze(n);

    // Formatted Number
    QLocale locale;
    m_formattedNumberLabel->setText(QString("n = %1").arg(locale.toString(n)));

    // Primality badge styling
    if (m_lastResult.isSpecial) {
        m_statusBadge->setText(tr("SPECIAL"));
        m_statusBadge->setStyleSheet("padding: 8px 16px; border-radius: 8px; background: #352c1a; border: 1px solid #E6A23C; color: #E6A23C;");
    } else if (m_lastResult.isPrime) {
        m_statusBadge->setText(tr("PRIME (素数 / 质数)"));
        m_statusBadge->setStyleSheet("padding: 8px 16px; border-radius: 8px; background: #1b3b24; border: 1px solid #67C23A; color: #67C23A;");
    } else {
        m_statusBadge->setText(tr("COMPOSITE (合数)"));
        m_statusBadge->setStyleSheet("padding: 8px 16px; border-radius: 8px; background: #1a2d42; border: 1px solid #409EFF; color: #409EFF;");
    }

    // Factors formula
    if (m_lastResult.primeFactors.empty()) {
        m_factorsLabel->setText(m_lastResult.factorizationExpression);
    } else {
        m_factorsLabel->setText(QString("%1 = %2").arg(n).arg(m_lastResult.factorizationExpression));
    }

    // Divisors stats
    m_statsLabel->setText(tr("Number of Divisors τ(n): %1 | Sum of Divisors σ(n): %2 | Prev Prime: %3 | Next Prime: %4")
                              .arg(m_lastResult.divisorCount)
                              .arg(m_lastResult.divisorSum)
                              .arg(m_lastResult.prevPrime > 0 ? QString::number(m_lastResult.prevPrime) : tr("None"))
                              .arg(m_lastResult.nextPrime > 0 ? QString::number(m_lastResult.nextPrime) : tr("Overflow")));

    // Divisors list
    QStringList divStrList;
    divStrList.reserve(m_lastResult.allDivisors.size());
    for (uint64_t d : m_lastResult.allDivisors) {
        divStrList << QString::number(d);
    }

    QString divText = divStrList.join(", ");
    if (m_lastResult.divisorsTruncated) {
        divText += tr("\n... (Truncated, showing first 2,000 divisors)");
    }
    m_divisorsView->setPlainText(divText);

    m_timeLabel->setText(tr("Solved in %1 ms | Status: %2")
                             .arg(QString::number(m_lastResult.calculationTimeMs, 'f', 2),
                                  m_lastResult.statusDescription));

    m_prevPrimeBtn->setEnabled(m_lastResult.prevPrime > 0);
    m_nextPrimeBtn->setEnabled(m_lastResult.nextPrime > 0);
}

void PrimePage::onCopyFactorsClicked() {
    if (!m_factorsLabel->text().isEmpty()) {
        QApplication::clipboard()->setText(m_factorsLabel->text());
        m_timeLabel->setText(tr("Factorization expression copied to clipboard!"));
    }
}

void PrimePage::onCopyDivisorsClicked() {
    if (!m_divisorsView->toPlainText().isEmpty()) {
        QApplication::clipboard()->setText(m_divisorsView->toPlainText());
        m_timeLabel->setText(tr("Divisors list copied to clipboard!"));
    }
}

void PrimePage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    ToolPage::changeEvent(event);
}

void PrimePage::retranslate() {
    m_title->setText(tr("Prime Factorization & Primality Tester"));
    m_hint->setText(tr("64-bit deterministic Miller-Rabin primality test, Pollard's rho prime factorization, divisor enumeration, and adjacent prime lookup."));
    m_analyzeBtn->setText(tr("🔍 Factorize & Test"));
    m_prevPrimeBtn->setText(tr("← Prev Prime"));
    m_nextPrimeBtn->setText(tr("Next Prime →"));
    m_copyFactorsBtn->setText(tr("Copy Expression"));
    m_copyDivisorsBtn->setText(tr("Copy All Divisors"));
}

} // namespace prime
