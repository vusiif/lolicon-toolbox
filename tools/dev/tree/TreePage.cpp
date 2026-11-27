#include "TreePage.h"
#include "TreeEngine.h"
#include "UiTheme.h"
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaPlainTextEdit.h>
#include <ElaCheckBox.h>
#include <ElaComboBox.h>
#include <ElaSlider.h>
#include <ElaScrollArea.h>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QFileDialog>
#include <QClipboard>
#include <QGuiApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QTimer>
#include <QFile>
#include <QTextStream>

namespace tree_generator {

TreePage::TreePage(QWidget* parent) : ToolPage(parent)
{
    setObjectName("treePage");
    setAcceptDrops(true);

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

    m_title = ui::label({}, 18, ui::Tone::Primary, this);
    m_description = ui::label({}, 10, ui::Tone::Secondary, this);
    m_pathLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    m_depthLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    m_depthValueLabel = ui::label({}, 10, ui::Tone::Primary, this);
    m_formatLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    m_customFilterLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    m_statsLabel = ui::label({}, 9, ui::Tone::Secondary, this);

    layout->addWidget(m_title);
    layout->addWidget(m_description);
    layout->addSpacing(4);

    // Path selection row
    layout->addWidget(m_pathLabel);
    auto* pathRow = new QHBoxLayout;
    pathRow->setSpacing(8);

    m_pathEdit = new ElaLineEdit(this);
    m_pathEdit->setPlaceholderText(tr("选择文件夹路径或直接将文件夹拖拽至此..."));
    pathRow->addWidget(m_pathEdit, 1);

    m_browseBtn = new ElaPushButton(this);
    m_browseBtn->setMinimumWidth(80);
    m_browseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_browseBtn, &ElaPushButton::clicked, this, &TreePage::onBrowsePath);
    pathRow->addWidget(m_browseBtn);
    layout->addLayout(pathRow);

    // Options grid
    auto* optionsGrid = new QGridLayout;
    optionsGrid->setSpacing(10);

    // Depth slider row
    auto* depthRow = new QHBoxLayout;
    depthRow->setSpacing(8);
    m_depthSlider = new ElaSlider(Qt::Horizontal, this);
    m_depthSlider->setRange(0, 10);
    m_depthSlider->setValue(4);
    depthRow->addWidget(m_depthSlider, 1);
    depthRow->addWidget(m_depthValueLabel);
    optionsGrid->addWidget(m_depthLabel, 0, 0);
    optionsGrid->addLayout(depthRow, 0, 1);

    // Format dropdown row
    m_formatCombo = new ElaComboBox(this);
    m_formatCombo->addItem(tr("ASCII 树状图 (Markdown 代码块)"));
    m_formatCombo->addItem(tr("Markdown 缩进列表 (- item)"));
    m_formatCombo->addItem(tr("JSON 树状结构"));
    optionsGrid->addWidget(m_formatLabel, 1, 0);
    optionsGrid->addWidget(m_formatCombo, 1, 1);

    layout->addLayout(optionsGrid);

    // Checkbox toggles row 1
    auto* chkRow1 = new QHBoxLayout;
    chkRow1->setSpacing(16);
    m_chkIgnoreCommon = new ElaCheckBox(this);
    m_chkIgnoreCommon->setChecked(true);
    chkRow1->addWidget(m_chkIgnoreCommon);

    m_chkGitignore = new ElaCheckBox(this);
    m_chkGitignore->setChecked(true);
    chkRow1->addWidget(m_chkGitignore);

    m_chkDirsOnly = new ElaCheckBox(this);
    m_chkDirsOnly->setChecked(false);
    chkRow1->addWidget(m_chkDirsOnly);
    chkRow1->addStretch();
    layout->addLayout(chkRow1);

    // Checkbox toggles row 2
    auto* chkRow2 = new QHBoxLayout;
    chkRow2->setSpacing(16);
    m_chkShowSize = new ElaCheckBox(this);
    m_chkShowSize->setChecked(true);
    chkRow2->addWidget(m_chkShowSize);

    m_chkShowIcons = new ElaCheckBox(this);
    m_chkShowIcons->setChecked(false);
    chkRow2->addWidget(m_chkShowIcons);

    m_chkShowHidden = new ElaCheckBox(this);
    m_chkShowHidden->setChecked(false);
    chkRow2->addWidget(m_chkShowHidden);
    chkRow2->addStretch();
    layout->addLayout(chkRow2);

    // Custom filters row
    layout->addWidget(m_customFilterLabel);
    auto* filterRow = new QHBoxLayout;
    filterRow->setSpacing(8);

    m_customExcludeEdit = new ElaLineEdit(this);
    m_customExcludeEdit->setPlaceholderText(tr("排除通配符 (分号分隔，如: *.log; *.tmp; cache)"));
    filterRow->addWidget(m_customExcludeEdit, 1);

    m_customIncludeEdit = new ElaLineEdit(this);
    m_customIncludeEdit->setPlaceholderText(tr("仅包含通配符 (分号分隔，如: *.cpp; *.h; *.py)"));
    filterRow->addWidget(m_customIncludeEdit, 1);
    layout->addLayout(filterRow);

    // Action buttons row
    auto* actionRow = new QHBoxLayout;
    actionRow->setSpacing(8);

    m_generateBtn = new ElaPushButton(this);
    m_generateBtn->setMinimumWidth(110);
    m_generateBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_generateBtn);
    actionRow->addWidget(m_generateBtn);

    m_copyBtn = new ElaPushButton(this);
    m_copyBtn->setMinimumWidth(90);
    m_copyBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_copyBtn);

    m_saveBtn = new ElaPushButton(this);
    m_saveBtn->setMinimumWidth(90);
    m_saveBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_saveBtn);

    actionRow->addStretch();

    m_clearBtn = new ElaPushButton(this);
    m_clearBtn->setMinimumWidth(80);
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_clearBtn);
    layout->addLayout(actionRow);

    layout->addWidget(m_statsLabel);

    // Result view
    m_resultText = new ElaPlainTextEdit(this);
    m_resultText->setObjectName("treeResultText");
    m_resultText->setReadOnly(true);
    m_resultText->setMinimumHeight(300);
    m_resultText->setFont(QFont("Consolas", 10));
    m_resultText->setLineWrapMode(QPlainTextEdit::NoWrap);
    layout->addWidget(m_resultText, 1);

    // Slider connection
    connect(m_depthSlider, &ElaSlider::valueChanged, this, [this](int val) {
        if (val == 0) {
            m_depthValueLabel->setText(tr("不限"));
        } else {
            m_depthValueLabel->setText(tr("%1 层").arg(val));
        }
    });

    connect(m_generateBtn, &ElaPushButton::clicked, this, &TreePage::onGenerateTree);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &TreePage::onCopyResult);
    connect(m_saveBtn, &ElaPushButton::clicked, this, &TreePage::onSaveToFile);
    connect(m_clearBtn, &ElaPushButton::clicked, this, &TreePage::onClear);

    retranslateUi();
}

void TreePage::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ToolPage::changeEvent(event);
}

void TreePage::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void TreePage::dropEvent(QDropEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        QString localPath = event->mimeData()->urls().first().toLocalFile();
        if (QFileInfo(localPath).isDir()) {
            m_pathEdit->setText(localPath);
            onGenerateTree();
            event->acceptProposedAction();
        }
    }
}

void TreePage::onBrowsePath()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("选择文件夹"), m_pathEdit->text());
    if (!dir.isEmpty()) {
        m_pathEdit->setText(dir);
        onGenerateTree();
    }
}

TreeOptions TreePage::buildOptions() const
{
    TreeOptions opt;
    opt.maxDepth = m_depthSlider->value();
    opt.ignoreCommon = m_chkIgnoreCommon->isChecked();
    opt.useGitignore = m_chkGitignore->isChecked();
    opt.directoriesOnly = m_chkDirsOnly->isChecked();
    opt.showHidden = m_chkShowHidden->isChecked();
    opt.showSize = m_chkShowSize->isChecked();
    opt.showIcons = m_chkShowIcons->isChecked();

    int fmtIdx = m_formatCombo->currentIndex();
    if (fmtIdx == 1) {
        opt.format = TreeFormat::MarkdownList;
    } else if (fmtIdx == 2) {
        opt.format = TreeFormat::JsonTree;
    } else {
        opt.format = TreeFormat::AsciiTree;
    }

    if (!m_customExcludeEdit->text().trimmed().isEmpty()) {
        opt.customExcludePatterns = m_customExcludeEdit->text().split(';', Qt::SkipEmptyParts);
    }
    if (!m_customIncludeEdit->text().trimmed().isEmpty()) {
        opt.customIncludePatterns = m_customIncludeEdit->text().split(';', Qt::SkipEmptyParts);
    }
    return opt;
}

void TreePage::onGenerateTree()
{
    QString path = m_pathEdit->text().trimmed();
    if (path.isEmpty()) {
        m_resultText->setPlainText(tr("请先选择或输入要扫描的目录路径。"));
        return;
    }

    TreeOptions opt = buildOptions();
    TreeResult res = TreeEngine::generate(path, opt);

    if (!res.success) {
        m_resultText->setPlainText(tr("生成失败：%1").arg(res.errorMessage));
        m_statsLabel->setText(tr("扫描错误"));
        return;
    }

    m_resultText->setPlainText(res.renderedText);
    m_statsLabel->setText(tr("目录数: %1 | 文件数: %2 | 累计大小: %3")
        .arg(res.dirCount)
        .arg(res.fileCount)
        .arg(TreeEngine::formatSize(res.totalSize)));
}

void TreePage::onCopyResult()
{
    QString text = m_resultText->toPlainText();
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        m_copyBtn->setText(tr("已复制!"));
        QTimer::singleShot(1200, m_copyBtn, [btn = m_copyBtn]() {
            if (btn) btn->setText(tr("复制"));
        });
    }
}

void TreePage::onSaveToFile()
{
    QString text = m_resultText->toPlainText();
    if (text.isEmpty()) return;

    QString defaultFilter;
    if (m_formatCombo->currentIndex() == 1) {
        defaultFilter = tr("Markdown 文件 (*.md)");
    } else if (m_formatCombo->currentIndex() == 2) {
        defaultFilter = tr("JSON 文件 (*.json)");
    } else {
        defaultFilter = tr("文本文件 (*.txt)");
    }

    QString savePath = QFileDialog::getSaveFileName(
        this,
        tr("保存文件树"),
        QString(),
        tr("文本文件 (*.txt);;Markdown 文件 (*.md);;JSON 文件 (*.json);;所有文件 (*.*)"),
        &defaultFilter
    );

    if (!savePath.isEmpty()) {
        QFile file(savePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << text;
            file.close();
            m_saveBtn->setText(tr("已保存!"));
            QTimer::singleShot(1200, m_saveBtn, [btn = m_saveBtn]() {
                if (btn) btn->setText(tr("导出为文件..."));
            });
        }
    }
}

void TreePage::onClear()
{
    m_pathEdit->clear();
    m_resultText->clear();
    m_statsLabel->setText(tr("目录数: 0 | 文件数: 0 | 累计大小: 0 B"));
}

void TreePage::retranslateUi()
{
    m_title->setText(tr("文件树生成器"));
    m_description->setText(tr("一键生成优雅的项目目录结构树，支持递归深度限制、.gitignore 规则过滤、常见构建目录自动排除与多种导出格式。"));
    m_pathLabel->setText(tr("目标文件夹："));
    m_depthLabel->setText(tr("最大扫描深度："));
    m_formatLabel->setText(tr("输出样式格式："));
    m_customFilterLabel->setText(tr("自定义通配符规则："));

    int depthVal = m_depthSlider->value();
    m_depthValueLabel->setText(depthVal == 0 ? tr("不限") : tr("%1 层").arg(depthVal));

    m_chkIgnoreCommon->setText(tr("自动忽略常见冗余 (.git, node_modules, build, .vs, .idea...)"));
    m_chkGitignore->setText(tr("自动读取并遵循当前项目的 .gitignore 规则"));
    m_chkDirsOnly->setText(tr("仅显示文件夹"));
    m_chkShowSize->setText(tr("显示文件大小"));
    m_chkShowIcons->setText(tr("使用 Emoji 图标 (📁/📄)"));
    m_chkShowHidden->setText(tr("显示隐藏文件"));

    m_browseBtn->setText(tr("浏览..."));
    m_generateBtn->setText(tr("生成文件树"));
    m_copyBtn->setText(tr("复制"));
    m_saveBtn->setText(tr("导出为文件..."));
    m_clearBtn->setText(tr("清空"));

    m_statsLabel->setText(tr("目录数: 0 | 文件数: 0 | 累计大小: 0 B"));
}

} // namespace tree_generator
