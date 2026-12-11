#include "DicePage.h"
#include "DiceRoller.h"
#include "DiceDisplayWidget.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaFlowLayout.h>
#include <ElaSpinBox.h>
#include <ElaLineEdit.h>
#include <ElaScrollArea.h>
#include <ElaPlainTextEdit.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTextOption>
#include <QVBoxLayout>

namespace dice {

DicePage::DicePage(QWidget* parent) : ToolPage(parent) {
    setObjectName("dicePage");
    setFocusPolicy(Qt::StrongFocus);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setObjectName("diceScroll");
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
    m_title = ui::label(tr("Dice Roller"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("Roll dice with a formula or preset and keep a history of results."),
                       10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Preset Buttons Card
    auto* presetCard = new QFrame(content);
    ui::styleCard(presetCard);
    auto* presetCardLayout = new QVBoxLayout(presetCard);
    presetCardLayout->setContentsMargins(14, 12, 14, 12);
    presetCardLayout->setSpacing(8);

    m_presetTitle = ui::label(tr("Quick Die Presets (Click to set faces):"), 10, ui::Tone::Primary, presetCard);
    presetCardLayout->addWidget(m_presetTitle);

    auto* presetBtnRow = new ElaFlowLayout(0, 8, 6);
    presetBtnRow->setIsAnimation(false);

    m_d2Btn = new ElaPushButton(tr("D2 (Coin)"), presetCard);
    m_d4Btn = new ElaPushButton(tr("D4"), presetCard);
    m_d6Btn = new ElaPushButton(tr("D6 (Standard)"), presetCard);
    m_d8Btn = new ElaPushButton(tr("D8"), presetCard);
    m_d10Btn = new ElaPushButton(tr("D10"), presetCard);
    m_d12Btn = new ElaPushButton(tr("D12"), presetCard);
    m_d20Btn = new ElaPushButton(tr("D20 (TRPG)"), presetCard);
    m_d100Btn = new ElaPushButton(tr("D100 (%)"), presetCard);

    for (auto* btn : {m_d2Btn, m_d4Btn, m_d6Btn, m_d8Btn, m_d10Btn, m_d12Btn, m_d20Btn, m_d100Btn}) {
        presetBtnRow->addWidget(btn);
    }
    presetCardLayout->addLayout(presetBtnRow);
    contentLayout->addWidget(presetCard);

    // Parameter Controls Card
    auto* ctrlCard = new QFrame(content);
    ui::styleCard(ctrlCard);
    auto* ctrlCardLayout = new QVBoxLayout(ctrlCard);
    ctrlCardLayout->setContentsMargins(14, 12, 14, 12);
    ctrlCardLayout->setSpacing(12);

    auto* inputFields = new QFormLayout;
    inputFields->setRowWrapPolicy(QFormLayout::WrapLongRows);
    inputFields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    inputFields->setHorizontalSpacing(14);
    inputFields->setVerticalSpacing(10);

    // Count SpinBox & Quick counts
    m_countLabel = ui::label(tr("Dice Count:"), 10, ui::Tone::Primary, ctrlCard);
    m_countSpinBox = new ElaSpinBox(ctrlCard);
    m_countLabel->setBuddy(m_countSpinBox);
    m_countSpinBox->setRange(1, 100);
    m_countSpinBox->setValue(1);

    auto* quickCountRow = new ElaFlowLayout(0, 6, 6);
    quickCountRow->setIsAnimation(false);

    const std::vector<int> quickCounts = {1, 2, 3, 4, 6, 10};
    for (int qc : quickCounts) {
        auto* qBtn = new ElaPushButton(QString::number(qc), ctrlCard);
        qBtn->setMaximumWidth(36);
        connect(qBtn, &ElaPushButton::clicked, this, [this, qc] { onQuickCountClicked(qc); });
        quickCountRow->addWidget(qBtn);
    }
    inputFields->addRow(m_countLabel, m_countSpinBox);
    inputFields->addRow(quickCountRow);

    // Sides SpinBox (D...)
    m_sidesLabel = ui::label(tr("Sides (D...):"), 10, ui::Tone::Primary, ctrlCard);
    m_sidesSpinBox = new ElaSpinBox(ctrlCard);
    m_sidesLabel->setBuddy(m_sidesSpinBox);
    m_sidesSpinBox->setRange(2, 1000);
    m_sidesSpinBox->setValue(6);

    inputFields->addRow(m_sidesLabel, m_sidesSpinBox);

    // Modifier (+/-)
    m_modLabel = ui::label(tr("Modifier (+/-):"), 10, ui::Tone::Primary, ctrlCard);
    m_modSpinBox = new ElaSpinBox(ctrlCard);
    m_modLabel->setBuddy(m_modSpinBox);
    m_modSpinBox->setRange(-999, 999);
    m_modSpinBox->setValue(0);

    inputFields->addRow(m_modLabel, m_modSpinBox);

    // Formula input
    m_formulaLabel = ui::label(tr("Or Notation Formula:"), 10, ui::Tone::Secondary, ctrlCard);
    m_formulaEdit = new ElaLineEdit(ctrlCard);
    m_formulaEdit->setObjectName("diceFormula");
    m_formulaLabel->setBuddy(m_formulaEdit);
    m_formulaEdit->setPlaceholderText(tr("e.g. 4d6+2, 1d20-1, 2d100, or d6 (Press Enter to roll)"));

    inputFields->addRow(m_formulaLabel, m_formulaEdit);
    ctrlCardLayout->addLayout(inputFields);

    // Action Row
    auto* actionRow = new ElaFlowLayout(0, 8, 6);
    actionRow->setIsAnimation(false);

    m_rollBtn = new ElaPushButton(tr("🎲 Roll Dice (Press Space)"), ctrlCard);
    m_rollBtn->setObjectName("diceRoll");
    ui::primaryButton(m_rollBtn);
    m_rollBtn->setMinimumHeight(38);

    m_resetBtn = new ElaPushButton(tr("Reset"), ctrlCard);

    actionRow->addWidget(m_rollBtn);
    actionRow->addWidget(m_resetBtn);

    ctrlCardLayout->addLayout(actionRow);
    contentLayout->addWidget(ctrlCard);

    // Results Display Card
    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultCardLayout = new QVBoxLayout(resultCard);
    resultCardLayout->setContentsMargins(16, 16, 16, 16);
    resultCardLayout->setSpacing(12);

    auto* resHeaderRow = new QHBoxLayout;
    m_resTitle = ui::label(tr("Roll Result:"), 11, ui::Tone::Primary, resultCard);
    m_copyResultBtn = new ElaPushButton(tr("Copy Result"), resultCard);
    m_copyResultBtn->setEnabled(false);

    resHeaderRow->addWidget(m_resTitle, 1);
    resHeaderRow->addWidget(m_copyResultBtn);
    resultCardLayout->addLayout(resHeaderRow);

    // Big Total Display
    m_totalDisplayLabel = ui::label("-", 28, ui::Tone::Primary, resultCard);
    m_totalDisplayLabel->setObjectName("diceTotal");
    QFont totalFont("Consolas");
    totalFont.setPointSize(28);
    totalFont.setBold(true);
    m_totalDisplayLabel->setFont(totalFont);
    resultCardLayout->addWidget(m_totalDisplayLabel);

    m_statsDisplayLabel = ui::label(tr("Min: - | Max: - | Avg: -"), 9, ui::Tone::Secondary, resultCard);
    resultCardLayout->addWidget(m_statsDisplayLabel);

    m_formulaDisplay = new ElaPlainTextEdit(resultCard);
    m_formulaDisplay->setObjectName("diceBreakdown");
    m_formulaDisplay->setReadOnly(true);
    m_formulaDisplay->setPlainText(tr("Formula: -"));
    m_formulaDisplay->setFont(QFont("Consolas", 10));
    m_formulaDisplay->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_formulaDisplay->setMinimumHeight(54);
    m_formulaDisplay->setMaximumHeight(104);
    resultCardLayout->addWidget(m_formulaDisplay);

    // Animated Dice Canvas
    m_diceCanvas = new DiceDisplayWidget(resultCard);
    m_diceCanvas->setObjectName("diceCanvas");
    resultCardLayout->addWidget(m_diceCanvas);

    contentLayout->addWidget(resultCard);

    // History Table Card
    auto* historyCard = new QFrame(content);
    ui::styleCard(historyCard);
    auto* historyCardLayout = new QVBoxLayout(historyCard);
    historyCardLayout->setContentsMargins(14, 12, 14, 12);
    historyCardLayout->setSpacing(10);

    auto* histHeaderRow = new QHBoxLayout;
    m_histTitle = ui::label(tr("Roll History:"), 10, ui::Tone::Primary, historyCard);
    m_clearHistoryBtn = new ElaPushButton(tr("Clear History"), historyCard);

    histHeaderRow->addWidget(m_histTitle, 1);
    histHeaderRow->addWidget(m_clearHistoryBtn);
    historyCardLayout->addLayout(histHeaderRow);

    m_historyTable = new QTableWidget(historyCard);
    m_historyTable->setObjectName("diceHistory");
    ui::styleTableWidget(m_historyTable);
    m_historyTable->setColumnCount(4);
    m_historyTable->horizontalHeader()->setMinimumSectionSize(64);
    m_historyTable->setHorizontalHeaderLabels({tr("Time"), tr("Formula"), tr("Breakdown"), tr("Total")});
    m_historyTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_historyTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_historyTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_historyTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_historyTable->verticalHeader()->setVisible(false);
    m_historyTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_historyTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_historyTable->setMinimumHeight(140);
    m_historyTable->setMaximumHeight(200);

    historyCardLayout->addWidget(m_historyTable);
    contentLayout->addWidget(historyCard);

    // Signal connections
    connect(m_d2Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(2); });
    connect(m_d4Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(4); });
    connect(m_d6Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(6); });
    connect(m_d8Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(8); });
    connect(m_d10Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(10); });
    connect(m_d12Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(12); });
    connect(m_d20Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(20); });
    connect(m_d100Btn, &ElaPushButton::clicked, this, [this] { onPresetClicked(100); });

    connect(m_countSpinBox, QOverload<int>::of(&ElaSpinBox::valueChanged), this, [this](int) {
        m_formulaEdit->clear();
    });
    connect(m_sidesSpinBox, QOverload<int>::of(&ElaSpinBox::valueChanged), this, [this](int) {
        m_formulaEdit->clear();
    });
    connect(m_modSpinBox, QOverload<int>::of(&ElaSpinBox::valueChanged), this, [this](int) {
        m_formulaEdit->clear();
    });

    connect(m_rollBtn, &ElaPushButton::clicked, this, &DicePage::onRollClicked);
    connect(m_resetBtn, &ElaPushButton::clicked, this, &DicePage::onResetClicked);
    connect(m_formulaEdit, &ElaLineEdit::returnPressed, this, &DicePage::onFormulaReturnPressed);
    connect(m_copyResultBtn, &ElaPushButton::clicked, this, &DicePage::onCopyResultClicked);
    connect(m_clearHistoryBtn, &ElaPushButton::clicked, this, &DicePage::onClearHistoryClicked);

    connect(m_diceCanvas, &DiceDisplayWidget::rollAnimationFinished, this, [this] {
        m_rollBtn->setEnabled(true);
    });

    // Initial roll
    executeRoll(1, 6, 0);
}

void DicePage::onPresetClicked(int sides) {
    m_formulaEdit->clear();
    {
        const QSignalBlocker blocker(m_sidesSpinBox);
        m_sidesSpinBox->setValue(sides);
    }
    onRollClicked();
}

void DicePage::onQuickCountClicked(int count) {
    m_formulaEdit->clear();
    const QSignalBlocker blocker(m_countSpinBox);
    m_countSpinBox->setValue(count);
}

void DicePage::onFormulaReturnPressed() {
    onRollClicked();
}

void DicePage::onRollClicked() {
    const QString f = m_formulaEdit->text().trimmed();
    if (!f.isEmpty()) {
        int count = 1;
        int sides = 6;
        int mod = 0;
        QString err;
        if (DiceRoller::parseFormula(f, count, sides, mod, &err)) {
            const QSignalBlocker b1(m_countSpinBox);
            const QSignalBlocker b2(m_sidesSpinBox);
            const QSignalBlocker b3(m_modSpinBox);
            m_countSpinBox->setValue(count);
            m_sidesSpinBox->setValue(sides);
            m_modSpinBox->setValue(mod);
            executeRoll(count, sides, mod);
        } else {
            m_formulaDisplay->setPlainText(tr("Error: %1").arg(err));
        }
        return;
    }

    executeRoll(m_countSpinBox->value(), m_sidesSpinBox->value(), m_modSpinBox->value());
}

void DicePage::onResetClicked() {
    {
        const QSignalBlocker b1(m_countSpinBox);
        const QSignalBlocker b2(m_sidesSpinBox);
        const QSignalBlocker b3(m_modSpinBox);
        m_countSpinBox->setValue(1);
        m_sidesSpinBox->setValue(6);
        m_modSpinBox->setValue(0);
    }
    m_formulaEdit->clear();
    executeRoll(1, 6, 0);
}

void DicePage::executeRoll(int count, int sides, int modifier) {
    m_rollBtn->setEnabled(false);
    m_lastBatch = DiceRoller::roll(count, sides, modifier);

    m_diceCanvas->setRollBatch(m_lastBatch, true);
    updateResultsView(m_lastBatch);
    addHistoryEntry(m_lastBatch);
    m_copyResultBtn->setEnabled(true);
}

void DicePage::updateResultsView(const RollBatch& batch) {
    m_totalDisplayLabel->setText(QString::number(batch.totalSum));

    // Color code critical hits
    auto tone = ui::Tone::Primary;
    if (batch.diceCount == 1 && batch.dieSides >= 4) {
        if (batch.dice.front().isCritSuccess) {
            tone = ui::Tone::Success;
        } else if (batch.dice.front().isCritFumble) {
            tone = ui::Tone::Danger;
        }
    }
    ui::setTone(m_totalDisplayLabel, tone);

    m_formulaDisplay->setPlainText(tr("Formula: %1 → %2").arg(batch.formula, batch.breakdownText));
    m_statsDisplayLabel->setText(tr("Min: %1 | Max: %2 | Avg: %3")
                                     .arg(batch.minVal)
                                     .arg(batch.maxVal)
                                     .arg(QString::number(batch.avgVal, 'f', 1)));
}

void DicePage::addHistoryEntry(const RollBatch& batch) {
    const int row = m_historyTable->rowCount();
    m_historyTable->insertRow(row);

    m_historyTable->setItem(row, 0, new QTableWidgetItem(batch.timestamp.toString("HH:mm:ss")));
    m_historyTable->setItem(row, 1, new QTableWidgetItem(batch.formula));
    auto* breakdown = new QTableWidgetItem(batch.breakdownText);
    breakdown->setToolTip(batch.breakdownText);
    m_historyTable->setItem(row, 2, breakdown);

    auto* totalItem = new QTableWidgetItem(QString::number(batch.totalSum));
    totalItem->setTextAlignment(Qt::AlignCenter);
    m_historyTable->setItem(row, 3, totalItem);

    m_historyTable->scrollToBottom();
}

void DicePage::onCopyResultClicked() {
    if (m_lastBatch.dice.empty()) return;

    const QString text = QString("%1 = %2 (%3)")
                             .arg(m_lastBatch.formula)
                             .arg(m_lastBatch.totalSum)
                             .arg(m_lastBatch.breakdownText);
    QApplication::clipboard()->setText(text);
}

void DicePage::onClearHistoryClicked() {
    m_historyTable->setRowCount(0);
}

void DicePage::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) {
        if (!m_formulaEdit->hasFocus()) {
            onRollClicked();
            event->accept();
            return;
        }
    }
    ToolPage::keyPressEvent(event);
}

void DicePage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    ToolPage::changeEvent(event);
}

void DicePage::retranslate() {
    m_title->setText(tr("Dice Roller"));
    m_hint->setText(tr("Roll dice with a formula or preset and keep a history of results."));
    if (m_presetTitle) m_presetTitle->setText(tr("Quick Die Presets (Click to set faces):"));
    m_d2Btn->setText(tr("D2 (Coin)"));
    m_d4Btn->setText(tr("D4"));
    m_d6Btn->setText(tr("D6 (Standard)"));
    m_d8Btn->setText(tr("D8"));
    m_d10Btn->setText(tr("D10"));
    m_d12Btn->setText(tr("D12"));
    m_d20Btn->setText(tr("D20 (TRPG)"));
    m_d100Btn->setText(tr("D100 (%)"));
    if (m_countLabel) m_countLabel->setText(tr("Dice Count:"));
    if (m_sidesLabel) m_sidesLabel->setText(tr("Sides (D...):"));
    if (m_modLabel) m_modLabel->setText(tr("Modifier (+/-):"));
    if (m_formulaLabel) m_formulaLabel->setText(tr("Or Notation Formula:"));
    m_rollBtn->setText(tr("🎲 Roll Dice (Press Space)"));
    m_resetBtn->setText(tr("Reset"));
    if (m_resTitle) m_resTitle->setText(tr("Roll Result:"));
    m_copyResultBtn->setText(tr("Copy Result"));
    if (m_histTitle) m_histTitle->setText(tr("Roll History:"));
    m_clearHistoryBtn->setText(tr("Clear History"));
    m_formulaEdit->setPlaceholderText(tr("e.g. 4d6+2, 1d20-1, 2d100, or d6 (Press Enter to roll)"));
    m_historyTable->setHorizontalHeaderLabels({tr("Time"), tr("Formula"), tr("Breakdown"), tr("Total")});
    if (!m_lastBatch.dice.empty()) {
        updateResultsView(m_lastBatch);
    } else {
        m_statsDisplayLabel->setText(tr("Min: - | Max: - | Avg: -"));
        m_formulaDisplay->setPlainText(tr("Formula: -"));
    }
}

} // namespace dice
