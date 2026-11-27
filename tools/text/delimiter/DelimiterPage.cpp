#include "DelimiterPage.h"
#include "DelimiterEngine.h"
#include "UiTheme.h"
#include <ElaTabWidget.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaCheckBox.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>
#include <QHBoxLayout>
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
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    outer->addWidget(scroll);

    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(32, 28, 32, 28);
    layout->setSpacing(12);

    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_description = ui::label({}, 10, ui::Tone::Secondary, content);
    m_description->setWordWrap(true);
    layout->addWidget(m_title);
    layout->addWidget(m_description);
    layout->addSpacing(4);

    // Status Banner
    m_statusBanner = new QLabel(content);
    m_statusBanner->setWordWrap(true);
    m_statusBanner->setStyleSheet("QLabel { padding: 10px 14px; border-radius: 6px; font-weight: bold; }");
    layout->addWidget(m_statusBanner);

    // Options Flow
    auto* optionsRow = new ElaFlowLayout(0, 12, 8);
    optionsRow->setIsAnimation(false);

    m_chkCodeBrackets = new ElaCheckBox(content);
    m_chkCodeBrackets->setChecked(true);
    optionsRow->addWidget(m_chkCodeBrackets);

    m_chkAngleBrackets = new ElaCheckBox(content);
    m_chkAngleBrackets->setChecked(false);
    optionsRow->addWidget(m_chkAngleBrackets);

    m_chkQuotes = new ElaCheckBox(content);
    m_chkQuotes->setChecked(true);
    optionsRow->addWidget(m_chkQuotes);

    m_chkChinese = new ElaCheckBox(content);
    m_chkChinese->setChecked(true);
    optionsRow->addWidget(m_chkChinese);

    m_chkIgnoreEscaped = new ElaCheckBox(content);
    m_chkIgnoreEscaped->setChecked(true);
    optionsRow->addWidget(m_chkIgnoreEscaped);

    layout->addLayout(optionsRow);

    // Actions Flow
    auto* actionsRow = new ElaFlowLayout(0, 8, 8);
    actionsRow->setIsAnimation(false);

    m_autoCloseBtn = new ElaPushButton(content);
    m_autoCloseBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_autoCloseBtn);
    actionsRow->addWidget(m_autoCloseBtn);

    m_loadSampleBtn = new ElaPushButton(content);
    m_loadSampleBtn->setCursor(Qt::PointingHandCursor);
    actionsRow->addWidget(m_loadSampleBtn);

    m_copyBtn = new ElaPushButton(content);
    m_copyBtn->setCursor(Qt::PointingHandCursor);
    actionsRow->addWidget(m_copyBtn);

    m_clearBtn = new ElaPushButton(content);
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    actionsRow->addWidget(m_clearBtn);

    layout->addLayout(actionsRow);

    // Text Editor
    m_editor = new ElaPlainTextEdit(this);
    m_editor->setFont(QFont("Consolas", 10));
    m_editor->setMinimumHeight(180);
    layout->addWidget(m_editor);

    // Tab Widget for Issues and Statistics
    m_tabWidget = new ElaTabWidget(this);
    ui::styleTabWidget(m_tabWidget);

    // Tab 1: Issues Table
    m_issuesTable = new QTableWidget(0, 5, this);
    ui::styleTableWidget(m_issuesTable);
    m_issuesTable->setHorizontalHeaderLabels({tr("#"), tr("位置"), tr("类型"), tr("符号"), tr("说明与建议")});
    m_issuesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_issuesTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_issuesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_issuesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_issuesTable->setMinimumHeight(180);
    m_tabWidget->addTab(m_issuesTable, tr("检测到的闭合问题"));

    // Tab 2: Pair Statistics
    m_statsTable = new QTableWidget(0, 5, this);
    ui::styleTableWidget(m_statsTable);
    m_statsTable->setHorizontalHeaderLabels({tr("符号类别"), tr("开启符"), tr("闭合符"), tr("开启/闭合次数"), tr("平衡状态")});
    m_statsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_statsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_statsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_statsTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_statsTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_statsTable->setMinimumHeight(180);
    m_tabWidget->addTab(m_statsTable, tr("成对符号统计清单"));

    layout->addWidget(m_tabWidget);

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

    // Update Status Banner
    if (text.trimmed().isEmpty()) {
        m_statusBanner->setText(tr("请输入或粘贴文本以进行成对符号与括号闭合检测。"));
        m_statusBanner->setStyleSheet("QLabel { background-color: rgba(144, 147, 153, 0.15); color: #909399; padding: 10px 14px; border-radius: 6px; }");
        m_autoCloseBtn->setEnabled(false);
    } else if (m_lastResult.isBalanced) {
        m_statusBanner->setText(tr("✔ 所有成对符号与括号完全平衡闭合，未发现语法冲突或遗漏！"));
        m_statusBanner->setStyleSheet("QLabel { background-color: rgba(103, 194, 58, 0.18); color: #67c23a; padding: 10px 14px; border-radius: 6px; }");
        m_autoCloseBtn->setEnabled(false);
    } else {
        m_statusBanner->setText(tr("⚠ 检测到 %1 处闭合错误或不匹配符号！点击下方列表可快速跳转到对应位置。").arg(m_lastResult.issues.size()));
        m_statusBanner->setStyleSheet("QLabel { background-color: rgba(245, 108, 108, 0.18); color: #f56c6c; padding: 10px 14px; border-radius: 6px; }");
        m_autoCloseBtn->setEnabled(!m_lastResult.autoClosedText.isEmpty() && m_lastResult.autoClosedText != text);
    }

    // Highlight issues in editor
    QList<QTextEdit::ExtraSelection> extraSelections;
    for (const auto& issue : m_lastResult.issues) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = m_editor->textCursor();
        sel.cursor.setPosition(issue.position);
        sel.cursor.setPosition(issue.position + 1, QTextCursor::KeepAnchor);
        sel.format.setBackground(QColor(245, 108, 108, 70));
        extraSelections.append(sel);
    }
    m_editor->setExtraSelections(extraSelections);

    // Update Issues Table
    m_issuesTable->setRowCount(0);
    for (int r = 0; r < m_lastResult.issues.size(); ++r) {
        const auto& issue = m_lastResult.issues[r];
        m_issuesTable->insertRow(r);
        m_issuesTable->setItem(r, 0, new QTableWidgetItem(QString::number(r + 1)));
        m_issuesTable->setItem(r, 1, new QTableWidgetItem(QString("第 %1 行, 第 %2 列").arg(issue.line).arg(issue.column)));

        QString typeName;
        switch (issue.type) {
        case DelimiterIssueType::Unclosed: typeName = tr("未闭合"); break;
        case DelimiterIssueType::ExtraCloser: typeName = tr("多余闭合符"); break;
        case DelimiterIssueType::Mismatched: typeName = tr("类型错配"); break;
        }
        auto* typeItem = new QTableWidgetItem(typeName);
        typeItem->setForeground(QBrush(QColor(245, 108, 108)));
        m_issuesTable->setItem(r, 2, typeItem);

        m_issuesTable->setItem(r, 3, new QTableWidgetItem(issue.foundChar));
        m_issuesTable->setItem(r, 4, new QTableWidgetItem(issue.description));
    }

    // Update Stats Table
    m_statsTable->setRowCount(0);
    for (int r = 0; r < m_lastResult.stats.size(); ++r) {
        const auto& stat = m_lastResult.stats[r];
        m_statsTable->insertRow(r);
        m_statsTable->setItem(r, 0, new QTableWidgetItem(stat.name));
        m_statsTable->setItem(r, 1, new QTableWidgetItem(stat.opener));
        m_statsTable->setItem(r, 2, new QTableWidgetItem(stat.closer));
        m_statsTable->setItem(r, 3, new QTableWidgetItem(QString("%1 / %2").arg(stat.openCount).arg(stat.closeCount)));

        QString balText;
        if (stat.balance == 0) {
            balText = tr("✔ 完全平衡 (0)");
        } else if (stat.balance > 0) {
            balText = tr("▲ 缺少 %1 个闭合").arg(stat.balance);
        } else {
            balText = tr("▼ 多出 %1 个闭合").arg(-stat.balance);
        }
        auto* balItem = new QTableWidgetItem(balText);
        if (stat.balance != 0) {
            balItem->setForeground(QBrush(QColor(230, 162, 60)));
        }
        m_statsTable->setItem(r, 4, balItem);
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
    static int sampleIdx = 0;
    QString sample;
    switch (sampleIdx % 3) {
    case 0:
        sample = "{\n"
                 "    \"service\": \"toolbox\",\n"
                 "    \"active\": true,\n"
                 "    \"items\": [\n"
                 "        {\"id\": 1, \"name\": \"regex\"},\n"
                 "        {\"id\": 2, \"name\": \"case\"\n"
                 "    ]\n"
                 "    // 提示：此处末尾遗漏了大括号 '}'";
        break;
    case 1:
        sample = "void calculate(int x, int y) {\n"
                 "    int result = (x + y * [10 - 2);\n"
                 "    // 提示：上面一行包含了中括号和小括号的错配与未闭合！\n"
                 "    return result;\n"
                 "}";
        break;
    case 2:
        sample = "【系统公告】\n"
                 "欢迎使用新版工具箱！本版新增了《文件树生成器》与“正则表达式助手。\n"
                 "请注意本段文字中的双引号未正常闭合。";
        break;
    }
    sampleIdx++;
    m_editor->setPlainText(sample);
}

void DelimiterPage::onCopyText()
{
    QString text = m_editor->toPlainText();
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        m_copyBtn->setText(tr("已复制!"));
        QTimer::singleShot(1200, m_copyBtn, [btn = m_copyBtn]() {
            if (btn) btn->setText(tr("复制"));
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
    m_title->setText(tr("引号与括号闭合检测器"));
    m_description->setText(tr("智能检测代码与文本中的未闭合括号、多余孤立闭合符、类型错配及交叉非法嵌套，支持一键光标定位与自动补全闭合。"));

    m_chkCodeBrackets->setText(tr("代码括号 () [] {}"));
    m_chkAngleBrackets->setText(tr("尖括号 <> (泛型/标签)"));
    m_chkQuotes->setText(tr("常用引号 \"\" '' ``"));
    m_chkChinese->setText(tr("中文标点 （）【】《》「」『』“”‘’"));
    m_chkIgnoreEscaped->setText(tr("识别转义符 (\\\" \\' \\\\)"));

    m_autoCloseBtn->setText(tr("一键自动补全闭合"));
    m_loadSampleBtn->setText(tr("载入示例"));
    m_copyBtn->setText(tr("复制"));
    m_clearBtn->setText(tr("清空"));

    m_tabWidget->setTabText(0, tr("检测到的闭合问题"));
    m_tabWidget->setTabText(1, tr("成对符号统计清单"));

    m_issuesTable->setHorizontalHeaderLabels({tr("#"), tr("位置"), tr("类型"), tr("符号"), tr("说明与建议")});
    m_statsTable->setHorizontalHeaderLabels({tr("符号类别"), tr("开启符"), tr("闭合符"), tr("开启/闭合次数"), tr("平衡状态")});

    onAnalyze();
}

} // namespace delimiter_tool