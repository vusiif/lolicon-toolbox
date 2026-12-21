#include "DelimiterPage.h"
#include "DelimiterEngine.h"
#include "UiTheme.h"
#include <QTabWidget>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaCheckBox.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>
#include <QFrame>
#include <QFont>
#include <QVBoxLayout>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QClipboard>
#include <QGuiApplication>
#include <QTimer>
#include <QTextCursor>
#include <QTextEdit>

namespace delimiter_tool {

DelimiterPage::DelimiterPage(QWidget* parent) : ToolPage(parent)
{
    setObjectName("delimiterPage");

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setObjectName("delimiterScroll");
    ui::styleToolScrollArea(scroll);
    m_scroll = scroll;

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    outer->addWidget(scroll);

    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(12);

    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_description = ui::label({}, 10, ui::Tone::Secondary, content);
    m_description->setWordWrap(true);
    layout->addWidget(m_title);
    layout->addWidget(m_description);
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputLayout = new QVBoxLayout(inputCard);
    inputLayout->setContentsMargins(12, 12, 12, 12);
    inputLayout->setSpacing(8);
    layout->addWidget(inputCard);

    auto* toolsRow = new ElaFlowLayout(0, 8, 6);
    toolsRow->setIsAnimation(false);
    m_loadSampleBtn = new ElaPushButton(inputCard);
    m_loadSampleBtn->setCursor(Qt::PointingHandCursor);
    toolsRow->addWidget(m_loadSampleBtn);
    m_copyBtn = new ElaPushButton(inputCard);
    m_copyBtn->setCursor(Qt::PointingHandCursor);
    toolsRow->addWidget(m_copyBtn);
    m_clearBtn = new ElaPushButton(inputCard);
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    toolsRow->addWidget(m_clearBtn);
    inputLayout->addLayout(toolsRow);

    m_editor = new ElaPlainTextEdit(inputCard);
    m_editor->setObjectName("delimiterEditor");
    m_editor->setStyleSheet(QStringLiteral("#delimiterEditor{background-color:transparent;}"));
    m_editor->setFont(ui::monoFont(10));
    m_editor->setMinimumHeight(104);
    m_editor->setMaximumHeight(154);
    inputLayout->addWidget(m_editor);

    auto* optionsRow = new ElaFlowLayout(0, 12, 8);
    optionsRow->setIsAnimation(false);

    m_chkCodeBrackets = new ElaCheckBox(inputCard);
    m_chkCodeBrackets->setChecked(true);
    optionsRow->addWidget(m_chkCodeBrackets);

    m_chkAngleBrackets = new ElaCheckBox(inputCard);
    m_chkAngleBrackets->setChecked(false);
    optionsRow->addWidget(m_chkAngleBrackets);

    m_chkQuotes = new ElaCheckBox(inputCard);
    m_chkQuotes->setChecked(true);
    optionsRow->addWidget(m_chkQuotes);

    m_chkChinese = new ElaCheckBox(inputCard);
    m_chkChinese->setChecked(true);
    optionsRow->addWidget(m_chkChinese);

    m_chkIgnoreEscaped = new ElaCheckBox(inputCard);
    m_chkIgnoreEscaped->setChecked(true);
    optionsRow->addWidget(m_chkIgnoreEscaped);

    inputLayout->addLayout(optionsRow);

    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultLayout = new QVBoxLayout(resultCard);
    resultLayout->setContentsMargins(12, 12, 12, 12);
    resultLayout->setSpacing(8);
    m_statusBanner = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    auto statusFont = m_statusBanner->font();
    statusFont.setBold(true);
    m_statusBanner->setFont(statusFont);
    resultLayout->addWidget(m_statusBanner);

    m_autoCloseBtn = new ElaPushButton(resultCard);
    m_autoCloseBtn->setObjectName("delimiterAutoClose");
    m_autoCloseBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_autoCloseBtn);
    resultLayout->addWidget(m_autoCloseBtn, 0, Qt::AlignLeft);

    // Tab Widget for Issues and Statistics
    m_tabWidget = new QTabWidget(resultCard);
    m_tabWidget->setObjectName("delimiterResults");
    ui::styleTabWidget(m_tabWidget);

    // Tab 1: Issues Table
    m_issuesTable = new QTableWidget(0, 5, m_tabWidget);
    m_issuesTable->setObjectName("delimiterIssues");
    ui::styleTableWidget(m_issuesTable);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Interactive);
    m_issuesTable->setColumnWidth(4, 240);
    m_issuesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_issuesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_issuesTable->setMinimumHeight(180);
    m_tabWidget->addTab(m_issuesTable, QString());

    // Tab 2: Pair Statistics
    m_statsTable = new QTableWidget(0, 3, m_tabWidget);
    m_statsTable->setObjectName("delimiterPairStats");
    ui::styleTableWidget(m_statsTable);
    m_statsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_statsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_statsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_statsTable->setMinimumHeight(180);
    m_tabWidget->addTab(m_statsTable, QString());

    resultLayout->addWidget(m_tabWidget);
    layout->addWidget(resultCard);

    connect(m_editor, &ElaPlainTextEdit::textChanged, this, &DelimiterPage::onAnalyze);
    connect(m_chkCodeBrackets, &ElaCheckBox::toggled, this, &DelimiterPage::onAnalyze);
    connect(m_chkAngleBrackets, &ElaCheckBox::toggled, this, &DelimiterPage::onAnalyze);
    connect(m_chkQuotes, &ElaCheckBox::toggled, this, &DelimiterPage::onAnalyze);
    connect(m_chkChinese, &ElaCheckBox::toggled, this, &DelimiterPage::onAnalyze);
    connect(m_chkIgnoreEscaped, &ElaCheckBox::toggled, this, &DelimiterPage::onAnalyze);

    connect(m_autoCloseBtn, &ElaPushButton::clicked, this, &DelimiterPage::onAutoClose);
    connect(m_loadSampleBtn, &ElaPushButton::clicked, this, &DelimiterPage::onLoadSample);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &DelimiterPage::onCopyText);
    connect(m_clearBtn, &ElaPushButton::clicked, this, &DelimiterPage::onClearText);
    connect(m_issuesTable, &QTableWidget::itemSelectionChanged, this, &DelimiterPage::onIssueSelected);

    ui::onThemeChanged(this, [this] { refreshThemeColors(); });
    retranslateUi();
    onAnalyze();
}

void DelimiterPage::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ToolPage::changeEvent(event);
}

void DelimiterPage::onAnalyze()
{
    QString text = m_editor->toPlainText();

    DelimiterCheckOptions opts;
    opts.checkCodeBrackets = m_chkCodeBrackets->isChecked();
    opts.checkAngleBrackets = m_chkAngleBrackets->isChecked();
    opts.checkQuotes = m_chkQuotes->isChecked();
    opts.checkChinese = m_chkChinese->isChecked();
    opts.ignoreEscaped = m_chkIgnoreEscaped->isChecked();

    m_lastResult = DelimiterEngine::analyze(text, opts);
    m_copyBtn->setEnabled(!text.isEmpty());
    m_clearBtn->setEnabled(!text.isEmpty());

    // Update Status Banner
    if (text.trimmed().isEmpty()) {
        m_statusBanner->setText(tr("Enter or paste text to check."));
        ui::setTone(m_statusBanner, ui::Tone::Secondary);
        m_autoCloseBtn->setEnabled(false);
    } else if (m_lastResult.isBalanced) {
        m_statusBanner->setText(tr("All delimiters are balanced."));
        ui::setTone(m_statusBanner, ui::Tone::Success);
        m_autoCloseBtn->setEnabled(false);
    } else {
        m_statusBanner->setText(tr("Issues found: %1. Select an issue to jump to it.").arg(m_lastResult.issues.size()));
        ui::setTone(m_statusBanner, ui::Tone::Danger);
        m_autoCloseBtn->setEnabled(!m_lastResult.autoClosedText.isEmpty() && m_lastResult.autoClosedText != text);
    }

    // Highlight issues in editor
    const auto pal = ui::activePalette();
    QColor issueHighlight = pal.danger;
    issueHighlight.setAlpha(pal.surfaceBg.lightness() < 128 ? 76 : 48);
    QList<QTextEdit::ExtraSelection> extraSelections;
    for (const auto& issue : m_lastResult.issues) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = m_editor->textCursor();
        sel.cursor.setPosition(issue.position);
        sel.cursor.setPosition(issue.position + 1, QTextCursor::KeepAnchor);
        sel.format.setBackground(issueHighlight);
        extraSelections.append(sel);
    }
    m_editor->setExtraSelections(extraSelections);

    // Update Issues Table
    m_issuesTable->setRowCount(0);
    for (int r = 0; r < m_lastResult.issues.size(); ++r) {
        const auto& issue = m_lastResult.issues[r];
        m_issuesTable->insertRow(r);
        m_issuesTable->setItem(r, 0, new QTableWidgetItem(QString::number(r + 1)));
        m_issuesTable->setItem(r, 1, new QTableWidgetItem(tr("Line %1, column %2").arg(issue.line).arg(issue.column)));

        QString typeName;
        QString suggestion;
        switch (issue.type) {
        case DelimiterIssueType::Unclosed:
            typeName = tr("Unclosed");
            suggestion = tr("Add %1 to close %2.").arg(issue.expectedChar, issue.foundChar);
            break;
        case DelimiterIssueType::ExtraCloser:
            typeName = tr("Extra closer");
            suggestion = tr("Remove the extra %1.").arg(issue.foundChar);
            break;
        case DelimiterIssueType::Mismatched:
            typeName = tr("Mismatch");
            suggestion = tr("Expected %1 here.").arg(issue.expectedChar);
            break;
        }
        auto* typeItem = new QTableWidgetItem(typeName);
        typeItem->setForeground(QBrush(pal.danger));
        m_issuesTable->setItem(r, 2, typeItem);

        m_issuesTable->setItem(r, 3, new QTableWidgetItem(issue.foundChar));
        auto* description = new QTableWidgetItem(suggestion);
        description->setToolTip(suggestion);
        m_issuesTable->setItem(r, 4, description);
    }

    // Update Stats Table
    m_statsTable->setRowCount(0);
    for (int r = 0; r < m_lastResult.stats.size(); ++r) {
        const auto& stat = m_lastResult.stats[r];
        m_statsTable->insertRow(r);
        m_statsTable->setItem(r, 0, new QTableWidgetItem(QStringLiteral("%1 %2").arg(stat.opener, stat.closer)));
        m_statsTable->setItem(r, 1, new QTableWidgetItem(QString("%1 / %2").arg(stat.openCount).arg(stat.closeCount)));

        QString balText;
        if (stat.balance == 0) {
            balText = tr("Balanced");
        } else if (stat.balance > 0) {
            balText = tr("Missing %1 closers").arg(stat.balance);
        } else {
            balText = tr("Extra closers: %1").arg(-stat.balance);
        }
        auto* balItem = new QTableWidgetItem(balText);
        if (stat.balance != 0) {
            balItem->setForeground(QBrush(pal.warning));
        }
        m_statsTable->setItem(r, 2, balItem);
    }
}

void DelimiterPage::refreshThemeColors()
{
    const auto pal = ui::activePalette();
    QColor issueHighlight = pal.danger;
    issueHighlight.setAlpha(pal.surfaceBg.lightness() < 128 ? 76 : 48);

    QList<QTextEdit::ExtraSelection> extraSelections;
    for (const auto& issue : m_lastResult.issues) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = m_editor->textCursor();
        sel.cursor.setPosition(issue.position);
        sel.cursor.setPosition(issue.position + 1, QTextCursor::KeepAnchor);
        sel.format.setBackground(issueHighlight);
        extraSelections.append(sel);
    }
    m_editor->setExtraSelections(extraSelections);

    for (int r = 0; r < m_issuesTable->rowCount(); ++r) {
        if (auto* item = m_issuesTable->item(r, 2)) {
            item->setForeground(QBrush(pal.danger));
        }
    }
    for (int r = 0; r < m_statsTable->rowCount() && r < m_lastResult.stats.size(); ++r) {
        if (auto* item = m_statsTable->item(r, 2)) {
            if (m_lastResult.stats[r].balance != 0) {
                item->setForeground(QBrush(pal.warning));
            } else {
                item->setData(Qt::ForegroundRole, QVariant());
            }
        }
    }
}

void DelimiterPage::onIssueSelected()
{
    int row = m_issuesTable->currentRow();
    if (row >= 0 && row < m_lastResult.issues.size()) {
        const auto& issue = m_lastResult.issues[row];
        QTextCursor cur = m_editor->textCursor();
        cur.setPosition(issue.position);
        cur.setPosition(issue.position + 1, QTextCursor::KeepAnchor);
        m_editor->setTextCursor(cur);
        m_editor->centerCursor();
        m_scroll->ensureWidgetVisible(m_editor, 0, 8);
        m_editor->setFocus();
    }
}

void DelimiterPage::onAutoClose()
{
    if (!m_lastResult.autoClosedText.isEmpty()) {
        m_editor->setPlainText(m_lastResult.autoClosedText);
    }
}

void DelimiterPage::onLoadSample()
{
    QString sample;
    switch (m_sampleIdx % 3) {
    case 0:
        sample = tr("{\n"
                    "    \"service\": \"toolbox\",\n"
                    "    \"active\": true,\n"
                    "    \"items\": [\n"
                    "        {\"id\": 1, \"name\": \"regex\"},\n"
                    "        {\"id\": 2, \"name\": \"case\"\n"
                    "    ]\n"
                    "    // Note: missing closing brace '}' at the end");
        break;
    case 1:
        sample = tr("void calculate(int x, int y) {\n"
                    "    int result = (x + y * [10 - 2);\n"
                    "    // Note: the line above has mismatched and unclosed brackets!\n"
                    "    return result;\n"
                    "}");
        break;
    case 2:
        sample = tr("【System Notice】\n"
                    "Welcome to Toolbox! This release adds 《File Tree Generator》 and “Regex Assistant.\n"
                    "Notice the opening double quote in this sentence is not closed.");
        break;
    }
    m_sampleIdx++;
    m_editor->setPlainText(sample);
}

void DelimiterPage::onCopyText()
{
    QString text = m_editor->toPlainText();
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        m_copyBtn->setText(tr("Copied"));
        QTimer::singleShot(1200, m_copyBtn, [btn = m_copyBtn]() {
            if (btn) btn->setText(tr("Copy"));
        });
    }
}

void DelimiterPage::onClearText()
{
    m_editor->clear();
    onAnalyze();
}

void DelimiterPage::retranslateUi()
{
    m_title->setText(tr("Delimiter Checker"));
    m_description->setText(tr("Find unbalanced brackets or quotes in text or code."));

    m_chkCodeBrackets->setText(tr("Brackets () [] {}"));
    m_chkAngleBrackets->setText(tr("Angle brackets <>"));
    m_chkQuotes->setText(tr("Quotes"));
    m_chkChinese->setText(tr("Chinese punctuation"));
    m_chkIgnoreEscaped->setText(tr("Ignore escaped characters"));

    m_autoCloseBtn->setText(tr("Complete pairs"));
    m_loadSampleBtn->setText(tr("Load example"));
    m_copyBtn->setText(tr("Copy"));
    m_clearBtn->setText(tr("Clear"));

    m_tabWidget->setTabText(0, tr("Issues"));
    m_tabWidget->setTabText(1, tr("Pair counts"));

    m_issuesTable->setHorizontalHeaderLabels({tr("#"), tr("Location"), tr("Type"), tr("Character"), tr("Suggestion")});
    m_statsTable->setHorizontalHeaderLabels({tr("Pair"), tr("Open / close"), tr("Status")});

    onAnalyze();
}

} // namespace delimiter_tool
