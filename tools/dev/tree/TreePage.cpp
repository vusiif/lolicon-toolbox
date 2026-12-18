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
#include <ElaFlowLayout.h>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QFileDialog>
#include <QClipboard>
#include <QGuiApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QTimer>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QtConcurrentRun>

namespace tree_generator {

TreePage::TreePage(QWidget* parent) : ToolPage(parent)
{
    setObjectName("treePage");
    setAcceptDrops(true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    ui::styleToolScrollArea(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    outer->addWidget(scroll);

    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(20, 20, 20, 20);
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
    auto* optionsCard = new QFrame(content);
    ui::styleCard(optionsCard);
    auto* optionsLayout = new QVBoxLayout(optionsCard);
    optionsLayout->setContentsMargins(14, 12, 14, 12);
    optionsLayout->setSpacing(10);
    layout->addWidget(optionsCard);

    // Path selection row
    optionsLayout->addWidget(m_pathLabel);
    auto* pathRow = new QHBoxLayout;
    pathRow->setSpacing(8);

    m_pathEdit = new ElaLineEdit(this);
    pathRow->addWidget(m_pathEdit, 1);

    m_browseBtn = new ElaPushButton(this);
    m_browseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_browseBtn, &ElaPushButton::clicked, this, &TreePage::onBrowsePath);
    pathRow->addWidget(m_browseBtn);
    optionsLayout->addLayout(pathRow);

    // Options grid
    auto* optionsForm = new QFormLayout;
    optionsForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    optionsForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    optionsForm->setSpacing(8);

    // Depth slider row
    auto* depthRow = new QHBoxLayout;
    depthRow->setSpacing(8);
    m_depthSlider = new ElaSlider(Qt::Horizontal, this);
    m_depthSlider->setRange(0, 10);
    m_depthSlider->setValue(4);
    depthRow->addWidget(m_depthSlider, 1);
    depthRow->addWidget(m_depthValueLabel);
    optionsForm->addRow(m_depthLabel, depthRow);

    // Format dropdown row
    m_formatCombo = new ElaComboBox(this);
    m_formatCombo->addItems({QString(), QString(), QString()});
    m_formatCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_formatCombo->setMinimumContentsLength(12);
    optionsForm->addRow(m_formatLabel, m_formatCombo);

    optionsLayout->addLayout(optionsForm);

    // Checkbox toggles row 1
    auto* exclusions = new ElaFlowLayout(0, 12, 6);
    exclusions->setIsAnimation(false);
    m_chkIgnoreCommon = new ElaCheckBox(this);
    m_chkIgnoreCommon->setChecked(true);
    exclusions->addWidget(m_chkIgnoreCommon);

    m_chkGitignore = new ElaCheckBox(this);
    m_chkGitignore->setChecked(true);
    exclusions->addWidget(m_chkGitignore);

    m_chkDirsOnly = new ElaCheckBox(this);
    m_chkDirsOnly->setChecked(false);
    exclusions->addWidget(m_chkDirsOnly);
    optionsLayout->addLayout(exclusions);

    // Checkbox toggles row 2
    auto* displayOptions = new ElaFlowLayout(0, 12, 6);
    displayOptions->setIsAnimation(false);
    m_chkShowSize = new ElaCheckBox(this);
    m_chkShowSize->setChecked(true);
    displayOptions->addWidget(m_chkShowSize);

    m_chkShowIcons = new ElaCheckBox(this);
    m_chkShowIcons->setChecked(false);
    displayOptions->addWidget(m_chkShowIcons);

    m_chkShowHidden = new ElaCheckBox(this);
    m_chkShowHidden->setChecked(false);
    displayOptions->addWidget(m_chkShowHidden);
    optionsLayout->addLayout(displayOptions);

    // Custom filters row
    optionsLayout->addWidget(m_customFilterLabel);

    m_customExcludeEdit = new ElaLineEdit(this);
    optionsLayout->addWidget(m_customExcludeEdit);

    m_customIncludeEdit = new ElaLineEdit(this);
    optionsLayout->addWidget(m_customIncludeEdit);

    auto* actions = new QFrame(this);
    ui::styleCard(actions);
    auto* footer = new QVBoxLayout(actions);
    footer->setContentsMargins(14, 8, 14, 8);
    outer->addWidget(actions);

    // Keep generation and export accessible while the options and result scroll.
    auto* actionRow = new ElaFlowLayout(0, 8, 6);
    actionRow->setIsAnimation(false);

    m_generateBtn = new ElaPushButton(this);
    m_generateBtn->setObjectName("treeGenerate");
    m_generateBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_generateBtn);
    actionRow->addWidget(m_generateBtn);

    m_copyBtn = new ElaPushButton(this);
    m_copyBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_copyBtn);

    m_saveBtn = new ElaPushButton(this);
    m_saveBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_saveBtn);

    m_clearBtn = new ElaPushButton(this);
    m_clearBtn->setCursor(Qt::PointingHandCursor);
    actionRow->addWidget(m_clearBtn);
    footer->addLayout(actionRow);

    layout->addWidget(m_statsLabel);

    // Result view
    m_resultText = new ElaPlainTextEdit(this);
    m_resultText->setObjectName("treeResultText");
    m_resultText->setReadOnly(true);
    m_resultText->setMinimumHeight(200);
    m_resultText->setFont(QFont("Consolas", 10));
    m_resultText->setLineWrapMode(QPlainTextEdit::NoWrap);
    layout->addWidget(m_resultText, 1);

    // Slider connection
    connect(m_depthSlider, &ElaSlider::valueChanged, this, [this](int val) {
        if (val == 0) {
            m_depthValueLabel->setText(tr("Unlimited"));
        } else {
            m_depthValueLabel->setText(tr("%1 levels").arg(val));
        }
    });

    connect(m_generateBtn, &ElaPushButton::clicked, this, &TreePage::onGenerateTree);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &TreePage::onCopyResult);
    connect(m_saveBtn, &ElaPushButton::clicked, this, &TreePage::onSaveToFile);
    connect(m_clearBtn, &ElaPushButton::clicked, this, &TreePage::onClear);

    connect(&m_watcher, &QFutureWatcher<TreeResult>::finished, this, [this]() {
        if (m_submittedRevision != m_revision) {
            return;
        }
        const TreeResult res = m_watcher.result();
        m_lastResult = res;
        if (!res.success) {
            m_resultText->clear();
            m_hasResult = false;
            m_copyBtn->setEnabled(false);
            m_saveBtn->setEnabled(false);
            m_statsState = StatsState::Error;
            m_lastErrorMessage = res.errorMessage;
            updateStatsLabel();
            return;
        }

        m_hasResult = true;
        m_copyBtn->setEnabled(true);
        m_saveBtn->setEnabled(true);
        m_resultText->setPlainText(res.renderedText);
        m_statsState = StatsState::Ready;
        m_lastErrorMessage.clear();
        updateStatsLabel();
    });

    m_copyBtn->setEnabled(false);
    m_saveBtn->setEnabled(false);
    retranslateUi();
}

TreePage::~TreePage()
{
    if (m_cancelToken) {
        m_cancelToken->store(true);
    }
    m_watcher.disconnect(this);
    if (m_watcher.isRunning()) {
        m_watcher.waitForFinished();
    }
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
        const QFileInfo fi(localPath);
        if (!fi.isSymLink() && !fi.isJunction() && fi.isDir()) {
            m_pathEdit->setText(localPath);
            onGenerateTree();
            event->acceptProposedAction();
        }
    }
}

void TreePage::onBrowsePath()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("Select Folder"), m_pathEdit->text());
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
    if (m_cancelToken) {
        m_cancelToken->store(true);
    }
    ++m_revision;

    QString path = m_pathEdit->text().trimmed();
    if (path.isEmpty()) {
        m_resultText->clear();
        m_hasResult = false;
        m_copyBtn->setEnabled(false);
        m_saveBtn->setEnabled(false);
        m_statsState = StatsState::SelectFolder;
        updateStatsLabel();
        return;
    }

    m_hasResult = false;
    m_copyBtn->setEnabled(false);
    m_saveBtn->setEnabled(false);
    m_statsState = StatsState::Scanning;
    updateStatsLabel();

    const TreeOptions opt = buildOptions();
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_submittedRevision = m_revision;
    const auto token = m_cancelToken;
    m_watcher.setFuture(QtConcurrent::run([path, opt, token]() {
        return TreeEngine::generate(path, opt, token);
    }));
}

void TreePage::onCopyResult()
{
    if (!m_hasResult) return;
    QString text = m_resultText->toPlainText();
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        m_copyBtn->setText(tr("Copied"));
        QTimer::singleShot(1200, m_copyBtn, [btn = m_copyBtn]() {
            if (btn) btn->setText(tr("Copy"));
        });
    }
}

void TreePage::onSaveToFile()
{
    if (!m_hasResult) return;
    QString text = m_resultText->toPlainText();
    if (text.isEmpty()) return;

    QString defaultFilter;
    if (m_formatCombo->currentIndex() == 1) {
        defaultFilter = tr("Markdown files (*.md)");
    } else if (m_formatCombo->currentIndex() == 2) {
        defaultFilter = tr("JSON files (*.json)");
    } else {
        defaultFilter = tr("Text files (*.txt)");
    }

    QString savePath = QFileDialog::getSaveFileName(
        this,
        tr("Save Directory Tree"),
        QString(),
        tr("Text files (*.txt);;Markdown files (*.md);;JSON files (*.json);;All files (*.*)"),
        &defaultFilter,
        QFileDialog::DontConfirmOverwrite
    );

    if (!savePath.isEmpty()) {
        QFile file(savePath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Text)) {
            m_statsState = StatsState::ExportOpenError;
            m_lastErrorMessage = file.errorString();
            updateStatsLabel();
            return;
        }
        QTextStream out(&file);
        out << text;
        out.flush();
        const bool ok = (out.status() == QTextStream::Ok && file.flush() && file.error() == QFileDevice::NoError);
        file.close();
        if (!ok || file.error() != QFileDevice::NoError) {
            m_lastErrorMessage = file.errorString();
            file.remove();
            m_statsState = StatsState::ExportWriteError;
            updateStatsLabel();
            return;
        }
        m_saveBtn->setText(tr("Saved"));
        QTimer::singleShot(1200, m_saveBtn, [btn = m_saveBtn]() {
            if (btn) btn->setText(tr("Export…"));
        });
    }
}

void TreePage::onClear()
{
    if (m_cancelToken) {
        m_cancelToken->store(true);
    }
    ++m_revision;
    m_hasResult = false;
    m_copyBtn->setEnabled(false);
    m_saveBtn->setEnabled(false);
    m_pathEdit->clear();
    m_resultText->clear();
    m_lastResult = {};
    m_lastErrorMessage.clear();
    m_statsState = StatsState::Empty;
    updateStatsLabel();
}

void TreePage::updateStatsLabel()
{
    switch (m_statsState) {
    case StatsState::Empty:
        ui::setTone(m_statsLabel, ui::Tone::Secondary);
        m_statsLabel->setText(tr("0 folders · 0 files · 0 B"));
        break;
    case StatsState::SelectFolder:
        ui::setTone(m_statsLabel, ui::Tone::Secondary);
        m_statsLabel->setText(tr("Select a folder to generate its tree."));
        break;
    case StatsState::Scanning:
        ui::setTone(m_statsLabel, ui::Tone::Secondary);
        m_statsLabel->setText(tr("Scanning folder…"));
        break;
    case StatsState::Error:
        ui::setTone(m_statsLabel, ui::Tone::Danger);
        m_statsLabel->setText(tr("Could not generate the tree: %1").arg(m_lastErrorMessage));
        break;
    case StatsState::Ready:
        if (m_lastResult.truncated) {
            ui::setTone(m_statsLabel, ui::Tone::Danger);
            m_statsLabel->setText(tr("%1 folders · %2 files · %3 (truncated at entry limit)")
                .arg(m_lastResult.dirCount)
                .arg(m_lastResult.fileCount)
                .arg(TreeEngine::formatSize(m_lastResult.totalSize)));
        } else {
            ui::setTone(m_statsLabel, ui::Tone::Secondary);
            m_statsLabel->setText(tr("%1 folders · %2 files · %3")
                .arg(m_lastResult.dirCount)
                .arg(m_lastResult.fileCount)
                .arg(TreeEngine::formatSize(m_lastResult.totalSize)));
        }
        break;
    case StatsState::ExportOpenError:
        ui::setTone(m_statsLabel, ui::Tone::Danger);
        m_statsLabel->setText(tr("Failed to open file for export: %1").arg(m_lastErrorMessage));
        break;
    case StatsState::ExportWriteError:
        ui::setTone(m_statsLabel, ui::Tone::Danger);
        m_statsLabel->setText(tr("Failed to write export file: %1").arg(m_lastErrorMessage));
        break;
    }
}

void TreePage::retranslateUi()
{
    m_title->setText(tr("Directory Tree"));
    m_description->setText(tr("Preview a folder as text, Markdown, or JSON."));
    m_pathLabel->setText(tr("Folder"));
    m_depthLabel->setText(tr("Scan depth"));
    m_formatLabel->setText(tr("Output format"));
    m_customFilterLabel->setText(tr("Filters (separate with semicolons)"));
    m_pathEdit->setPlaceholderText(tr("Select or drop a folder"));
    m_formatCombo->setItemText(0, tr("ASCII tree (Markdown)"));
    m_formatCombo->setItemText(1, tr("Markdown list"));
    m_formatCombo->setItemText(2, tr("JSON tree"));
    m_customExcludeEdit->setPlaceholderText(tr("Exclude patterns, e.g. *.log; *.tmp"));
    m_customIncludeEdit->setPlaceholderText(tr("Include only, e.g. *.cpp; *.h"));

    int depthVal = m_depthSlider->value();
    m_depthValueLabel->setText(depthVal == 0 ? tr("Unlimited") : tr("%1 levels").arg(depthVal));

    m_chkIgnoreCommon->setText(tr("Skip common build folders"));
    m_chkGitignore->setText(tr("Respect .gitignore"));
    m_chkDirsOnly->setText(tr("Folders only"));
    m_chkShowSize->setText(tr("File sizes"));
    m_chkShowIcons->setText(tr("Use emoji icons"));
    m_chkShowHidden->setText(tr("Hidden files"));

    m_browseBtn->setText(tr("Browse…"));
    m_generateBtn->setText(tr("Generate"));
    m_copyBtn->setText(tr("Copy"));
    m_saveBtn->setText(tr("Export…"));
    m_clearBtn->setText(tr("Clear"));

    updateStatsLabel();
}

} // namespace tree_generator
