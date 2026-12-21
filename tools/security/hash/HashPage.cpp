#include "HashPage.h"
#include "HashCalculator.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include "fun_progress/FunProgressBar.h"
#include <ElaPlainTextEdit.h>
#include <ElaCheckBox.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>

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
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>

namespace security {

namespace {
struct HashCancelled {};
} // namespace

HashPage::HashPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("hashPage");
    setAcceptDrops(true);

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
    m_title = ui::label(tr("Hash & Checksum"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("Calculate hashes for text or files, then compare with an expected value."),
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
    m_textEdit->setFont(ui::monoFont(10));
    m_textEdit->setPlaceholderText(tr("Type or paste text here to compute hash immediately..."));
    m_textEdit->setMinimumHeight(80);
    m_textEdit->setMaximumHeight(120);
    textTabLayout->addWidget(m_textEdit);
    m_modeTabs->addTab(textTab, tr("Text"));

    // Tab 2: File
    auto* fileTab = new QWidget(m_modeTabs);
    fileTab->setAutoFillBackground(false);
    auto* fileTabLayout = new QVBoxLayout(fileTab);
    fileTabLayout->setContentsMargins(12, 12, 12, 12);
    fileTabLayout->setSpacing(10);

    auto* fileRow = new QHBoxLayout;
    m_fileInfoLabel = ui::label(tr("Drag and drop any file here, or click Browse"), 10, ui::Tone::Secondary, fileTab);
    m_fileInfoLabel->setTextFormat(Qt::PlainText);
    m_browseBtn = new ElaPushButton(tr("Browse File..."), fileTab);
    ui::primaryButton(m_browseBtn);

    fileRow->addWidget(m_fileInfoLabel, 1);
    fileRow->addWidget(m_browseBtn);
    fileTabLayout->addLayout(fileRow);

    m_fileProgressBar = new ui::FunProgressBar(fileTab);
    m_fileProgressBar->setValue(0);
    m_fileProgressBar->setVisible(false);
    fileTabLayout->addWidget(m_fileProgressBar);

    m_modeTabs->addTab(fileTab, tr("File"));

    inputCardLayout->addWidget(m_modeTabs);

    // Options Row
    auto* optRow = new QHBoxLayout;
    optRow->setContentsMargins(4, 0, 4, 0);

    m_uppercaseCheck = new ElaCheckBox(tr("Uppercase hex"), inputCard);
    m_uppercaseCheck->setChecked(false);
    optRow->addWidget(m_uppercaseCheck);
    optRow->addStretch();

    inputCardLayout->addLayout(optRow);
    contentLayout->addWidget(inputCard);

    // Verification Card
    auto* verifyCard = new QFrame(content);
    ui::styleCard(verifyCard);
    auto* verifyCardLayout = new QVBoxLayout(verifyCard);
    verifyCardLayout->setContentsMargins(14, 12, 14, 12);
    verifyCardLayout->setSpacing(12);

    auto* verifyHeader = new ElaFlowLayout(0, 12, 6);
    verifyHeader->setIsAnimation(false);
    auto* vTitle = ui::label(tr("Verify Hash:"), 10, ui::Tone::Primary, verifyCard);
    m_verifyEdit = new ElaLineEdit(verifyCard);
    m_verifyEdit->setPlaceholderText(tr("Paste expected hash to compare (auto ignores case and whitespace)..."));

    m_verifyBadge = ui::label(tr("Waiting for a value"), 10, ui::Tone::Secondary, verifyCard);
    QFont badgeFont = m_verifyBadge->font();
    badgeFont.setBold(true);
    m_verifyBadge->setFont(badgeFont);

    verifyHeader->addWidget(vTitle);
    verifyHeader->addWidget(m_verifyBadge);
    verifyCardLayout->addLayout(verifyHeader);
    verifyCardLayout->addWidget(m_verifyEdit);

    contentLayout->addWidget(verifyCard);

    // Results Card
    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultCardLayout = new QVBoxLayout(resultCard);
    resultCardLayout->setContentsMargins(16, 14, 16, 14);
    resultCardLayout->setSpacing(10);

    auto* resHeaderRow = new ElaFlowLayout(0, 8, 6);
    resHeaderRow->setIsAnimation(false);
    auto* resTitle = ui::label(tr("Hashes"), 11, ui::Tone::Primary, resultCard);
    m_copyAllBtn = new ElaPushButton(tr("Copy All Report"), resultCard);

    resHeaderRow->addWidget(resTitle);
    resHeaderRow->addWidget(m_copyAllBtn);
    resultCardLayout->addLayout(resHeaderRow);

    auto* resGrid = new QGridLayout;
    resGrid->setHorizontalSpacing(12);
    resGrid->setVerticalSpacing(8);
    resGrid->setColumnStretch(1, 1);

    const std::vector<QString> algos = {"MD5", "SHA-1", "SHA-256", "SHA-512", "SHA3-256", "CRC32"};
    m_hashRows.clear();

    QFont codeFont("Consolas", 10);

    for (size_t i = 0; i < algos.size(); ++i) {
        const QString& aName = algos[i];
        auto* aLabel = ui::label(aName + ":", 10, ui::Tone::Secondary, resultCard);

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
    m_progressTimer = new QTimer(this);
    m_progressTimer->setInterval(50);
    connect(m_progressTimer, &QTimer::timeout, this, &HashPage::onFileProgressTimeout);
    connect(&m_fileWatcher, &QFutureWatcher<HashResult>::finished, this, &HashPage::onFileHashFinished);

    connect(m_textEdit, &ElaPlainTextEdit::textChanged, this, &HashPage::onTextChanged);
    connect(m_browseBtn, &ElaPushButton::clicked, this, &HashPage::onBrowseFileClicked);
    connect(m_verifyEdit, &ElaLineEdit::textChanged, this, &HashPage::onVerifyHashChanged);
    connect(m_uppercaseCheck, &ElaCheckBox::toggled, this, &HashPage::onCaseToggled);
    connect(m_copyAllBtn, &ElaPushButton::clicked, this, &HashPage::onCopyAllClicked);

    // Initial test calculation
    m_textEdit->setPlainText("Hello World!");
}

HashPage::~HashPage() {
    cancelFileHashing();
    m_fileWatcher.waitForFinished();
}

void HashPage::onTextChanged() {
    if (m_modeTabs->currentIndex() == 0) {
        cancelFileHashing();
        m_fileProgressBar->setVisible(false);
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

void HashPage::cancelFileHashing() {
    ++m_fileRevision;
    m_activeRevision = 0;
    if (m_progressTimer) {
        m_progressTimer->stop();
    }
    if (m_cancelToken) {
        m_cancelToken->store(true, std::memory_order_relaxed);
    }
}

void HashPage::processFile(const QString& filePath) {
    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) return;

    cancelFileHashing();
    const quint64 rev = ++m_fileRevision;
    m_activeRevision = rev;
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_progressPct = std::make_shared<std::atomic<int>>(0);

    m_fileInfoLabel->setText(QString("%1 (%2 bytes)").arg(fi.fileName()).arg(fi.size()));
    m_fileProgressBar->setVisible(true);
    m_fileProgressBar->setRange(0, 100);
    m_fileProgressBar->setValue(0);
    m_statsLabel->setText(tr("Hashing %1...").arg(fi.fileName()));

    const auto cancelToken = m_cancelToken;
    const auto progressPct = m_progressPct;
    auto future = QtConcurrent::run([filePath, cancelToken, progressPct] {
        try {
            return HashCalculator::calculateFile(filePath, [cancelToken, progressPct](qint64 processed, qint64 total) {
                if (cancelToken && cancelToken->load(std::memory_order_relaxed)) {
                    throw HashCancelled{};
                }
                if (total > 0 && progressPct) {
                    const int pct = static_cast<int>((processed * 100) / total);
                    progressPct->store(std::clamp(pct, 0, 100), std::memory_order_relaxed);
                }
            });
        } catch (const HashCancelled&) {
            HashResult cancelled;
            cancelled.sourceName = filePath;
            cancelled.success = false;
            return cancelled;
        }
    });

    m_fileWatcher.setFuture(future);
    m_progressTimer->start();
}

void HashPage::onFileProgressTimeout() {
    if (m_activeRevision == 0 || m_activeRevision != m_fileRevision || !m_progressPct) {
        m_progressTimer->stop();
        return;
    }
    m_fileProgressBar->setValue(m_progressPct->load(std::memory_order_relaxed));
}

void HashPage::onFileHashFinished() {
    if (m_activeRevision == 0 || m_activeRevision != m_fileRevision) return;
    if (!m_fileWatcher.isFinished()) return;
    if (m_cancelToken && m_cancelToken->load(std::memory_order_relaxed)) return;

    m_activeRevision = 0;
    m_progressTimer->stop();
    m_fileProgressBar->setValue(100);
    m_fileProgressBar->setVisible(false);

    m_lastResult = m_fileWatcher.result();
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
        m_verifyBadge->setText(tr("Waiting for a value"));
        ui::setTone(m_verifyBadge, ui::Tone::Secondary);
        return;
    }

    const QString matchedAlgo = HashCalculator::verifyMatch(m_lastResult, expected);
    if (!matchedAlgo.isEmpty()) {
        m_verifyBadge->setText(tr("Match (%1)").arg(matchedAlgo));
        ui::setTone(m_verifyBadge, ui::Tone::Success);
    } else {
        m_verifyBadge->setText(tr("No match"));
        ui::setTone(m_verifyBadge, ui::Tone::Danger);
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
    m_title->setText(tr("Hash & Checksum"));
    m_hint->setText(tr("Calculate hashes for text or files, then compare with an expected value."));
    m_modeTabs->setTabText(0, tr("Text"));
    m_modeTabs->setTabText(1, tr("File"));
    m_browseBtn->setText(tr("Browse File..."));
    m_uppercaseCheck->setText(tr("Uppercase hex"));
    m_copyAllBtn->setText(tr("Copy All Report"));
    m_verifyEdit->setPlaceholderText(tr("Paste expected hash to compare (auto ignores case and whitespace)..."));
    checkVerification();
}

} // namespace security
