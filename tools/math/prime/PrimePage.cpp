#include "PrimePage.h"
#include "PrimeMath.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaFlowLayout.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaScrollArea.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QResizeEvent>
#include <QTextOption>
#include <QVBoxLayout>

namespace prime {

PrimePage::PrimePage(QWidget* parent) : ToolPage(parent) {
    setObjectName("primePage");

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setObjectName("primeScroll");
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
    m_title = ui::label(tr("Prime Numbers"), 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_hint = ui::label(tr("Test primality, factor an integer, and find nearby primes."),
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

    m_inputHeader = ui::label(tr("Enter positive integer (up to 2^64 - 1):"), 10, ui::Tone::Primary, inputCard);
    m_inputHeader->setWordWrap(true);
    inputCardLayout->addWidget(m_inputHeader);

    auto* inputRow = new QHBoxLayout;
    m_inputLayout = inputRow;
    inputRow->setSpacing(10);

    m_inputEdit = new ElaLineEdit(inputCard);
    m_inputEdit->setObjectName("primeInput");
    m_inputHeader->setBuddy(m_inputEdit);
    m_inputEdit->setPlaceholderText(tr("e.g. 75600, 2147483647, 1000000007, or 1234567890123456789"));
    m_inputEdit->setText("75600");

    m_analyzeBtn = new ElaPushButton(inputCard);
    ui::setButtonText(m_analyzeBtn, tr("🔍 Factorize & Test"));
    m_analyzeBtn->setObjectName("primeAnalyze");
    ui::primaryButton(m_analyzeBtn);
    m_analyzeBtn->setMinimumHeight(36);

    inputRow->addWidget(m_inputEdit, 1);
    inputRow->addWidget(m_analyzeBtn, 0, Qt::AlignLeft);
    inputCardLayout->addLayout(inputRow);

    m_presetsLabel = ui::label(tr("Presets:"), 9, ui::Tone::Secondary, inputCard);
    inputCardLayout->addWidget(m_presetsLabel);
    auto* presetRow = new ElaFlowLayout(0, 8, 6);
    presetRow->setIsAnimation(false);

    m_preset1Btn = new ElaPushButton("75600", inputCard);
    m_preset2Btn = new ElaPushButton("2147483647 (2^31 - 1)", inputCard);
    m_preset3Btn = new ElaPushButton("1000000007", inputCard);
    m_preset4Btn = new ElaPushButton("1234567890123456789", inputCard);

    for (auto* btn : {m_preset1Btn, m_preset2Btn, m_preset3Btn, m_preset4Btn}) {
        presetRow->addWidget(btn);
    }
    inputCardLayout->addLayout(presetRow);
    contentLayout->addWidget(inputCard);

    // Primality Status Card
    auto* statusCard = new QFrame(content);
    ui::styleCard(statusCard);
    auto* statusCardLayout = new QVBoxLayout(statusCard);
    statusCardLayout->setContentsMargins(16, 14, 16, 14);
    statusCardLayout->setSpacing(8);

    m_formattedNumberLabel = ui::label("-", 13, ui::Tone::Primary, statusCard);
    QFont numFont("Consolas");
    numFont.setPointSize(13);
    numFont.setBold(true);
    m_formattedNumberLabel->setFont(numFont);
    m_formattedNumberLabel->setWordWrap(true);
    m_formattedNumberLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    statusCardLayout->addWidget(m_formattedNumberLabel);

    m_statusBadge = ui::label("-", 11, ui::Tone::Secondary, statusCard);
    {
        QFont f = m_statusBadge->font();
        f.setBold(true);
        m_statusBadge->setFont(f);
    }
    m_statusBadge->setWordWrap(true);
    statusCardLayout->addWidget(m_statusBadge);

    auto* nearbyPrimes = new ElaFlowLayout(0, 8, 6);
    nearbyPrimes->setIsAnimation(false);
    m_prevPrimeBtn = new ElaPushButton(tr("← Prev Prime"), statusCard);
    m_nextPrimeBtn = new ElaPushButton(tr("Next Prime →"), statusCard);
    nearbyPrimes->addWidget(m_prevPrimeBtn);
    nearbyPrimes->addWidget(m_nextPrimeBtn);
    statusCardLayout->addLayout(nearbyPrimes);

    contentLayout->addWidget(statusCard);

    // Factorization Card
    auto* factorCard = new QFrame(content);
    ui::styleCard(factorCard);
    auto* factorCardLayout = new QVBoxLayout(factorCard);
    factorCardLayout->setContentsMargins(16, 14, 16, 14);
    factorCardLayout->setSpacing(10);

    auto* factorHeaderRow = new QHBoxLayout;
    m_factorTitle = ui::label(tr("Prime Factorization Expression (标准分解式):"), 11, ui::Tone::Primary, factorCard);
    m_factorTitle->setWordWrap(true);
    m_copyFactorsBtn = new ElaPushButton(tr("Copy Expression"), factorCard);

    factorHeaderRow->addWidget(m_factorTitle, 1);
    factorHeaderRow->addWidget(m_copyFactorsBtn);
    factorCardLayout->addLayout(factorHeaderRow);

    m_factorsView = new ElaPlainTextEdit(factorCard);
    m_factorsView->setObjectName("primeFactors");
    m_factorsView->setReadOnly(true);
    m_factorsView->setFont(ui::monoFont(11));
    m_factorsView->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_factorsView->setMinimumHeight(58);
    m_factorsView->setMaximumHeight(104);
    factorCardLayout->addWidget(m_factorsView);

    contentLayout->addWidget(factorCard);

    // Divisors & Number Theory Card
    auto* divisorCard = new QFrame(content);
    ui::styleCard(divisorCard);
    auto* divisorCardLayout = new QVBoxLayout(divisorCard);
    divisorCardLayout->setContentsMargins(16, 14, 16, 14);
    divisorCardLayout->setSpacing(10);

    auto* divHeaderRow = new QHBoxLayout;
    m_divisorTitle = ui::label(tr("Divisor Properties & Enumeration (因数列表):"), 11, ui::Tone::Primary, divisorCard);
    m_divisorTitle->setWordWrap(true);
    m_copyDivisorsBtn = new ElaPushButton(tr("Copy All Divisors"), divisorCard);

    divHeaderRow->addWidget(m_divisorTitle, 1);
    divHeaderRow->addWidget(m_copyDivisorsBtn);
    divisorCardLayout->addLayout(divHeaderRow);

    m_statsLabel = ui::label(tr("Number of Divisors: - | Sum of Divisors: -"), 10, ui::Tone::Secondary, divisorCard);
    m_statsLabel->setWordWrap(true);
    divisorCardLayout->addWidget(m_statsLabel);

    m_divisorsView = new ElaPlainTextEdit(divisorCard);
    m_divisorsView->setObjectName("primeDivisors");
    m_divisorsView->setReadOnly(true);
    m_divisorsView->setFont(ui::monoFont(10));
    m_divisorsView->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_divisorsView->setMinimumHeight(110);
    m_divisorsView->setMaximumHeight(160);
    divisorCardLayout->addWidget(m_divisorsView);

    m_timeLabel = ui::label(tr("Ready."), 9, ui::Tone::Secondary, divisorCard);
    m_timeLabel->setWordWrap(true);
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

void PrimePage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    m_inputLayout->setDirection(event->size().width() < 480 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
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
        ui::setTone(m_statusBadge, ui::Tone::Danger);
        m_factorsView->setPlainText(tr("Please enter a valid 64-bit unsigned integer (0 ~ 18,446,744,073,709,551,615)."));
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
        ui::setTone(m_statusBadge, ui::Tone::Secondary);
    } else if (m_lastResult.isPrime) {
        m_statusBadge->setText(tr("PRIME (素数 / 质数)"));
        ui::setTone(m_statusBadge, ui::Tone::Success);
    } else {
        m_statusBadge->setText(tr("COMPOSITE (合数)"));
        ui::setTone(m_statusBadge, ui::Tone::Primary);
    }

    // Factors formula
    if (m_lastResult.primeFactors.empty()) {
        m_factorsView->setPlainText(m_lastResult.factorizationExpression);
    } else {
        m_factorsView->setPlainText(QString("%1 = %2").arg(n).arg(m_lastResult.factorizationExpression));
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
    const auto expression = m_factorsView->toPlainText();
    if (!expression.isEmpty()) {
        QApplication::clipboard()->setText(expression);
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
    m_title->setText(tr("Prime Numbers"));
    m_hint->setText(tr("Test primality, factor an integer, and find nearby primes."));
    m_inputHeader->setText(tr("Enter positive integer (up to 2^64 - 1):"));
    m_inputEdit->setPlaceholderText(tr("e.g. 75600, 2147483647, 1000000007, or 1234567890123456789"));
    m_presetsLabel->setText(tr("Presets:"));
    ui::setButtonText(m_analyzeBtn, tr("🔍 Factorize & Test"));
    m_prevPrimeBtn->setText(tr("← Prev Prime"));
    m_nextPrimeBtn->setText(tr("Next Prime →"));
    m_factorTitle->setText(tr("Prime Factorization Expression (标准分解式):"));
    m_divisorTitle->setText(tr("Divisor Properties & Enumeration (因数列表):"));
    m_copyFactorsBtn->setText(tr("Copy Expression"));
    m_copyDivisorsBtn->setText(tr("Copy All Divisors"));
}

} // namespace prime
