#include "HashPage.h"
#include "HashCalculator.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaProgressBar.h>
#include <ElaPlainTextEdit.h>
#include <ElaCheckBox.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QTabWidget>
#include <QVBoxLayout>

namespace security {

HashPage::HashPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("hashPage");
    setAcceptDrops(true);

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
    m_title = ui::label(tr("Multi-Algorithm Hash & Checksum Verifier"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("Calculate MD5, SHA-1, SHA-256, SHA-512, SHA3-256, and CRC32 for text or files. Real-time checksum comparison and anti-tampering verification."),
                       10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Mode Tabs Card (Text / File)
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(14, 12, 14, 12);
    inputCardLayout->setSpacing(10);

    m_modeTabs = new QTabWidget(inputCard);
    ui::styleTabWidget(m_modeTabs);

    // Tab 1: Text
    auto* textTab = new QWidget(m_modeTabs);
    textTab->setAutoFillBackground(false);
    auto* textTabLayout = new QVBoxLayout(textTab);
    textTabLayout->setContentsMargins(8, 8, 8, 8);
    m_textEdit = new ElaPlainTextEdit(textTab);
    m_textEdit->setFont(QFont("Consolas", 10));
    m_textEdit->setPlaceholderText(tr("Type or paste text here to compute hash immediately..."));
    m_textEdit->setMinimumHeight(80);
    m_textEdit->setMaximumHeight(120);
    textTabLayout->addWidget(m_textEdit);
    m_modeTabs->addTab(textTab, tr("Text Hash (文本哈希)"));

    // Tab 2: File
    auto* fileTab = new QWidget(m_modeTabs);
    fileTab->setAutoFillBackground(false);
    auto* fileTabLayout = new QVBoxLayout(fileTab);
    fileTabLayout->setContentsMargins(12, 12, 12, 12);
    fileTabLayout->setSpacing(10);

    auto* fileRow = new QHBoxLayout;
    m_fileInfoLabel = ui::label(tr("Drag and drop any file here, or click Browse"), 10, ui::Tone::Secondary, fileTab);
    m_browseBtn = new ElaPushButton(tr("Browse File..."), fileTab);
    ui::primaryButton(m_browseBtn);

    fileRow->addWidget(m_fileInfoLabel, 1);
    fileRow->addWidget(m_browseBtn);
    fileTabLayout->addLayout(fileRow);

    m_fileProgressBar = new ElaProgressBar(fileTab);
    m_fileProgressBar->setValue(0);
    m_fileProgressBar->setVisible(false);
    fileTabLayout->addWidget(m_fileProgressBar);

    m_modeTabs->addTab(fileTab, tr("File Checksum (文件哈希校验)"));

    inputCardLayout->addWidget(m_modeTabs);

    // Options Row
    auto* optRow = new QHBoxLayout;
    optRow->setContentsMargins(4, 0, 4, 0);

    m_uppercaseCheck = new ElaCheckBox(tr("Uppercase Hex (大写输出)"), inputCard);
    m_uppercaseCheck->setChecked(false);
    optRow->addWidget(m_uppercaseCheck);
    optRow->addStretch();

    inputCardLayout->addLayout(optRow);
    contentLayout->addWidget(inputCard);

    // Verification Card
    auto* verifyCard = new QFrame(content);
    ui::styleCard(verifyCard);
    auto* verifyCardLayout = new QHBoxLayout(verifyCard);
    verifyCardLayout->setContentsMargins(14, 12, 14, 12);
    verifyCardLayout->setSpacing(12);

    auto* vTitle = ui::label(tr("Verify Hash:"), 10, ui::Tone::Primary, verifyCard);
    m_verifyEdit = new ElaLineEdit(verifyCard);
    m_verifyEdit->setPlaceholderText(tr("Paste expected hash to compare (auto ignores case and whitespace)..."));

    m_verifyBadge = new QLabel(tr("WAITING"), verifyCard);
    m_verifyBadge->setAlignment(Qt::AlignCenter);
    m_verifyBadge->setMinimumWidth(130);
    QFont badgeFont = m_verifyBadge->font();
    badgeFont.setPointSize(10);
    badgeFont.setBold(true);
    m_verifyBadge->setFont(badgeFont);
    m_verifyBadge->setStyleSheet("padding: 6px 12px; border-radius: 6px; background: #262632; color: #888899;");

    verifyCardLayout->addWidget(vTitle);
    verifyCardLayout->addWidget(m_verifyEdit, 1);
    verifyCardLayout->addWidget(m_verifyBadge);

    contentLayout->addWidget(verifyCard);

    // Results Card
    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultCardLayout = new QVBoxLayout(resultCard);
    resultCardLayout->setContentsMargins(16, 14, 16, 14);
    resultCardLayout->setSpacing(10);

    auto* resHeaderRow = new QHBoxLayout;
    auto* resTitle = ui::label(tr("Computed Hash Values:"), 11, ui::Tone::Primary, resultCard);
    m_copyAllBtn = new ElaPushButton(tr("Copy All Report"), resultCard);

    resHeaderRow->addWidget(resTitle);
    resHeaderRow->addStretch();
    resHeaderRow->addWidget(m_copyAllBtn);
    resultCardLayout->addLayout(resHeaderRow);

    auto* resGrid = new QGridLayout;
    resGrid->setHorizontalSpacing(12);
    resGrid->setVerticalSpacing(8);

    const std::vector<QString> algos = {"MD5", "SHA-1", "SHA-256", "SHA-512", "SHA3-256", "CRC32"};
    m_hashRows.clear();

    QFont codeFont("Consolas", 10);

    for (size_t i = 0; i < algos.size(); ++i) {
        const QString& aName = algos[i];
        auto* aLabel = ui::label(aName + ":", 10, ui::Tone::Secondary, resultCard);
        aLabel->setMinimumWidth(80);

        auto* hEdit = new ElaLineEdit(resultCard);
        hEdit->setFont(codeFont);
        hEdit->setReadOnly(true);

        auto* cBtn = new ElaPushButton(tr("Copy"), resultCard);
        connect(cBtn, &ElaPushButton::clicked, this, [hEdit] {
            if (!hEdit->text().isEmpty()) {
                QApplication::clipboard()->setText(hEdit->text());
            }
        });

        resGrid->addWidget(aLabel, static_cast<int>(i), 0);
        resGrid->addWidget(hEdit, static_cast<int>(i), 1);
        resGrid->addWidget(cBtn, static_cast<int>(i), 2);

        m_hashRows.push_back({aName, aLabel, hEdit, cBtn});
    }

    resultCardLayout->addLayout(resGrid);

    m_statsLabel = ui::label(tr("Ready."), 9, ui::Tone::Secondary, resultCard);
    resultCardLayout->addWidget(m_statsLabel);

    contentLayout->addWidget(resultCard);

    // Connections
    connect(m_textEdit, &ElaPlainTextEdit::textChanged, this, &HashPage::onTextChanged);
    connect(m_browseBtn, &ElaPushButton::clicked, this, &HashPage::onBrowseFileClicked);
    connect(m_verifyEdit, &ElaLineEdit::textChanged, this, &HashPage::onVerifyHashChanged);
    connect(m_uppercaseCheck, &ElaCheckBox::toggled, this, &HashPage::onCaseToggled);
    connect(m_copyAllBtn, &ElaPushButton::clicked, this, &HashPage::onCopyAllClicked);

    // Initial test calculation
    m_textEdit->setPlainText("Hello World!");
}

void HashPage::onTextChanged() {
    if (m_modeTabs->currentIndex() == 0) {
        const QString text = m_textEdit->toPlainText();
        m_lastResult = HashCalculator::calculateText(text);
        updateResultsView(m_lastResult);
        checkVerification();
    }
}

void HashPage::onBrowseFileClicked() {
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Select File to Hash"));
    if (!filePath.isEmpty()) {
        processFile(filePath);
    }
}

void HashPage::processFile(const QString& filePath) {
    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) return;

    m_fileInfoLabel->setText(QString("%1 (%2 bytes)").arg(fi.fileName()).arg(fi.size()));
    m_fileProgressBar->setVisible(true);
    m_fileProgressBar->setRange(0, 100);
    m_fileProgressBar->setValue(0);

    m_lastResult = HashCalculator::calculateFile(filePath, [this](qint64 processed, qint64 total) {
        if (total > 0) {
            const int pct = static_cast<int>((processed * 100) / total);
            m_fileProgressBar->setValue(pct);
            QCoreApplication::processEvents();
        }
    });

    m_fileProgressBar->setVisible(false);
    updateResultsView(m_lastResult);
    checkVerification();
}

void HashPage::updateResultsView(const HashResult& res) {
    const bool upper = m_uppercaseCheck->isChecked();

    for (auto& row : m_hashRows) {
        for (const auto& entry : res.allHashes) {
            if (entry.algorithmName == row.algo) {
                row.hashEdit->setText(upper ? entry.hashHexUpper : entry.hashHexLower);
                break;
            }
        }
    }

    m_statsLabel->setText(tr("Source: %1 | Size: %2 bytes | Time: %3 ms")
                              .arg(res.sourceName)
                              .arg(res.dataSize)
                              .arg(QString::number(res.elapsedMs, 'f', 2)));
}

void HashPage::onVerifyHashChanged() {
    checkVerification();
}

void HashPage::checkVerification() {
    const QString expected = m_verifyEdit->text().trimmed();
    if (expected.isEmpty()) {
        m_verifyBadge->setText(tr("WAITING"));
        m_verifyBadge->setStyleSheet("padding: 6px 12px; border-radius: 6px; background: #262632; color: #888899;");
        return;
    }

    const QString matchedAlgo = HashCalculator::verifyMatch(m_lastResult, expected);
    if (!matchedAlgo.isEmpty()) {
        m_verifyBadge->setText(tr("✅ MATCHED (%1)").arg(matchedAlgo));
        m_verifyBadge->setStyleSheet("padding: 6px 12px; border-radius: 6px; background: #1b3b24; border: 1px solid #67C23A; color: #67C23A;");
    } else {
        m_verifyBadge->setText(tr("❌ NO MATCH"));
        m_verifyBadge->setStyleSheet("padding: 6px 12px; border-radius: 6px; background: #3b1b1b; border: 1px solid #F56C6C; color: #F56C6C;");
    }
}

void HashPage::onCaseToggled() {
    updateResultsView(m_lastResult);
}

void HashPage::onCopyAllClicked() {
    if (m_lastResult.allHashes.empty()) return;

    const bool upper = m_uppercaseCheck->isChecked();
    QStringList report;
    report << QString("--- Hash Report ---");
    report << QString("Source: %1").arg(m_lastResult.sourceName);
    report << QString("Size: %1 bytes").arg(m_lastResult.dataSize);

    for (const auto& entry : m_lastResult.allHashes) {
        report << QString("%1: %2").arg(entry.algorithmName, upper ? entry.hashHexUpper : entry.hashHexLower);
    }

    QApplication::clipboard()->setText(report.join("\n"));
    m_statsLabel->setText(tr("Full hash report copied to clipboard!"));
}

void HashPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void HashPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    const QString localPath = urls.first().toLocalFile();
    if (!localPath.isEmpty()) {
        m_modeTabs->setCurrentIndex(1); // Switch to File Tab
        processFile(localPath);
    }
}

void HashPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    ToolPage::changeEvent(event);
}

void HashPage::retranslate() {
    m_title->setText(tr("Multi-Algorithm Hash & Checksum Verifier"));
    m_hint->setText(tr("Calculate MD5, SHA-1, SHA-256, SHA-512, SHA3-256, and CRC32 for text or files. Real-time checksum comparison and anti-tampering verification."));
    m_modeTabs->setTabText(0, tr("Text Hash (文本哈希)"));
    m_modeTabs->setTabText(1, tr("File Checksum (文件哈希校验)"));
    m_browseBtn->setText(tr("Browse File..."));
    m_uppercaseCheck->setText(tr("Uppercase Hex (大写输出)"));
    m_copyAllBtn->setText(tr("Copy All Report"));
    m_verifyEdit->setPlaceholderText(tr("Paste expected hash to compare (auto ignores case and whitespace)..."));
}

} // namespace security
