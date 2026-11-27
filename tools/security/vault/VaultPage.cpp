#include "VaultPage.h"
#include "VaultCore.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaTabWidget.h>
#include <ElaScrollArea.h>

#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>

namespace vault {

namespace {

QString formatBytes(qint64 bytes) {
    if (bytes < 1024) return QString("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QString("%1 KB (%2 B)").arg(QString::number(bytes / 1024.0, 'f', 2)).arg(bytes);
    if (bytes < 1024 * 1024 * 1024) return QString("%1 MB (%2 B)").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 2)).arg(bytes);
    return QString("%1 GB").arg(QString::number(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 2));
}

} // namespace

VaultPage::VaultPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("vaultPage");
    setAcceptDrops(true);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setWidgetResizable(true);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);

    // Live theme adaptation
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* mainLayout = new QVBoxLayout(content);
    mainLayout->setContentsMargins(32, 28, 32, 28);
    mainLayout->setSpacing(16);

    // Header
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    mainLayout->addWidget(m_title);
    mainLayout->addWidget(m_hint);

    // Tab Widget
    m_tabWidget = new ElaTabWidget(content);
    mainLayout->addWidget(m_tabWidget, 1);

    // ------------------------------------------------------------------------
    // Tab 1: Encrypt & Pack to .rpx
    // ------------------------------------------------------------------------
    auto* encTab = new QWidget(m_tabWidget);
    auto* encTabLayout = new QVBoxLayout(encTab);
    encTabLayout->setContentsMargins(12, 16, 12, 16);
    encTabLayout->setSpacing(14);

    // Source Selection Card
    auto* srcCard = new QFrame(encTab);
    ui::styleCard(srcCard);
    auto* srcLayout = new QVBoxLayout(srcCard);
    srcLayout->setContentsMargins(14, 14, 14, 14);
    srcLayout->setSpacing(10);

    auto* srcTitle = ui::label(tr("1. Choose Target File to Encrypt"), 11, ui::Tone::Primary, srcCard);
    srcLayout->addWidget(srcTitle);

    auto* srcSelectRow = new QHBoxLayout;
    m_srcFileLabel = ui::label(tr("No file selected. Drag and drop file here, or click Browse."), 9, ui::Tone::Secondary, srcCard);
    m_srcFileLabel->setWordWrap(true);
    m_srcBrowseBtn = new ElaPushButton(tr("Browse File..."), srcCard);
    srcSelectRow->addWidget(m_srcFileLabel, 1);
    srcSelectRow->addWidget(m_srcBrowseBtn);
    srcLayout->addLayout(srcSelectRow);

    m_srcInfoLabel = ui::label({}, 9, ui::Tone::Secondary, srcCard);
    srcLayout->addWidget(m_srcInfoLabel);
    encTabLayout->addWidget(srcCard);

    // Password & Output Configuration Card
    auto* encParamCard = new QFrame(encTab);
    ui::styleCard(encParamCard);
    auto* encParamLayout = new QFormLayout(encParamCard);
    encParamLayout->setContentsMargins(14, 14, 14, 14);
    encParamLayout->setSpacing(12);

    auto* encParamTitle = ui::label(tr("2. Configure Encryption Credentials"), 11, ui::Tone::Primary, encParamCard);
    encParamLayout->addRow(encParamTitle);

    // Password row
    auto* pwdRow = new QHBoxLayout;
    m_encPasswordEdit = new ElaLineEdit(encParamCard);
    m_encPasswordEdit->setEchoMode(QLineEdit::Password);
    m_randomPwdBtn = new ElaPushButton(tr("🎲 Random"), encParamCard);
    pwdRow->addWidget(m_encPasswordEdit, 1);
    pwdRow->addWidget(m_randomPwdBtn);
    encParamLayout->addRow(ui::label(tr("Container Password:"), 9, ui::Tone::Secondary, encParamCard), pwdRow);

    // Strength row
    m_pwdStrengthLabel = ui::label(tr("Strength: Not set"), 9, ui::Tone::Secondary, encParamCard);
    encParamLayout->addRow(ui::label({}, 9, ui::Tone::Secondary, encParamCard), m_pwdStrengthLabel);

    // Confirm password row
    m_encConfirmEdit = new ElaLineEdit(encParamCard);
    m_encConfirmEdit->setEchoMode(QLineEdit::Password);
    encParamLayout->addRow(ui::label(tr("Confirm Password:"), 9, ui::Tone::Secondary, encParamCard), m_encConfirmEdit);

    // Destination RPX file
    auto* destRow = new QHBoxLayout;
    m_destRpxEdit = new ElaLineEdit(encParamCard);
    m_destBrowseBtn = new ElaPushButton(tr("Save As..."), encParamCard);
    destRow->addWidget(m_destRpxEdit, 1);
    destRow->addWidget(m_destBrowseBtn);
    encParamLayout->addRow(ui::label(tr("Save Destination (.rpx):"), 9, ui::Tone::Secondary, encParamCard), destRow);

    // Action button
    m_encryptBtn = new ElaPushButton(tr("🔒 Encrypt & Pack to .rpx"), encParamCard);
    ui::primaryButton(m_encryptBtn);
    m_encryptBtn->setEnabled(false);
    encParamLayout->addRow(m_encryptBtn);

    encTabLayout->addWidget(encParamCard);
    encTabLayout->addStretch();
    m_tabWidget->addTab(encTab, tr("Pack Container (.rpx)"));

    // ------------------------------------------------------------------------
    // Tab 2: Decrypt & Extract from .rpx
    // ------------------------------------------------------------------------
    auto* decTab = new QWidget(m_tabWidget);
    auto* decTabLayout = new QVBoxLayout(decTab);
    decTabLayout->setContentsMargins(12, 16, 12, 16);
    decTabLayout->setSpacing(14);

    // RPX Selection Card
    auto* rpxCard = new QFrame(decTab);
    ui::styleCard(rpxCard);
    auto* rpxLayout = new QVBoxLayout(rpxCard);
    rpxLayout->setContentsMargins(14, 14, 14, 14);
    rpxLayout->setSpacing(10);

    auto* rpxTitle = ui::label(tr("1. Choose Encrypted Container (.rpx)"), 11, ui::Tone::Primary, rpxCard);
    rpxLayout->addWidget(rpxTitle);

    auto* rpxSelectRow = new QHBoxLayout;
    m_rpxFileLabel = ui::label(tr("No .rpx file selected. Drag and drop file here, or click Browse."), 9, ui::Tone::Secondary, rpxCard);
    m_rpxFileLabel->setWordWrap(true);
    m_rpxBrowseBtn = new ElaPushButton(tr("Browse .rpx..."), rpxCard);
    rpxSelectRow->addWidget(m_rpxFileLabel, 1);
    rpxSelectRow->addWidget(m_rpxBrowseBtn);
    rpxLayout->addLayout(rpxSelectRow);

    m_rpxInfoLabel = ui::label({}, 9, ui::Tone::Secondary, rpxCard);
    rpxLayout->addWidget(m_rpxInfoLabel);
    decTabLayout->addWidget(rpxCard);

    // Container Info Inspector Card
    auto* infoCard = new QFrame(decTab);
    ui::styleCard(infoCard);
    auto* infoLayout = new QVBoxLayout(infoCard);
    infoLayout->setContentsMargins(14, 14, 14, 14);
    infoLayout->setSpacing(8);

    auto* infoTitle = ui::label(tr("Container Metadata & Security Specification"), 11, ui::Tone::Primary, infoCard);
    infoLayout->addWidget(infoTitle);

    m_containerInfoCard = ui::label(tr("Select an .rpx file above to inspect its metadata and security properties."), 9, ui::Tone::Secondary, infoCard);
    m_containerInfoCard->setWordWrap(true);
    infoLayout->addWidget(m_containerInfoCard);
    decTabLayout->addWidget(infoCard);

    // Decryption Action Card
    auto* decParamCard = new QFrame(decTab);
    ui::styleCard(decParamCard);
    auto* decParamLayout = new QFormLayout(decParamCard);
    decParamLayout->setContentsMargins(14, 14, 14, 14);
    decParamLayout->setSpacing(12);

    auto* decParamTitle = ui::label(tr("2. Unlock & Extract"), 11, ui::Tone::Primary, decParamCard);
    decParamLayout->addRow(decParamTitle);

    m_decPasswordEdit = new ElaLineEdit(decParamCard);
    m_decPasswordEdit->setEchoMode(QLineEdit::Password);
    decParamLayout->addRow(ui::label(tr("Container Password:"), 9, ui::Tone::Secondary, decParamCard), m_decPasswordEdit);

    auto* decOutRow = new QHBoxLayout;
    m_decOutputDirEdit = new ElaLineEdit(decParamCard);
    m_decOutputDirBrowseBtn = new ElaPushButton(tr("Browse Dir..."), decParamCard);
    decOutRow->addWidget(m_decOutputDirEdit, 1);
    decOutRow->addWidget(m_decOutputDirBrowseBtn);
    decParamLayout->addRow(ui::label(tr("Extract Folder:"), 9, ui::Tone::Secondary, decParamCard), decOutRow);

    m_decryptBtn = new ElaPushButton(tr("🔓 Verify & Decrypt Payload"), decParamCard);
    ui::primaryButton(m_decryptBtn);
    m_decryptBtn->setEnabled(false);
    decParamLayout->addRow(m_decryptBtn);

    decTabLayout->addWidget(decParamCard);
    decTabLayout->addStretch();
    m_tabWidget->addTab(decTab, tr("Extract Container (.rpx)"));

    // Global Status Label
    m_statusLabel = ui::label(tr("Ready."), 9, ui::Tone::Secondary, content);
    m_statusLabel->setWordWrap(true);
    mainLayout->addWidget(m_statusLabel);

    // Connects
    connect(m_srcBrowseBtn, &ElaPushButton::clicked, this, &VaultPage::chooseSourceFile);
    connect(m_destBrowseBtn, &ElaPushButton::clicked, this, &VaultPage::chooseDestRpxFile);
    connect(m_randomPwdBtn, &ElaPushButton::clicked, this, &VaultPage::generateRandomPassword);
    connect(m_encPasswordEdit, &ElaLineEdit::textChanged, this, &VaultPage::onPasswordChanged);
    connect(m_encConfirmEdit, &ElaLineEdit::textChanged, this, [this] { updateEncryptControls(); });
    connect(m_destRpxEdit, &ElaLineEdit::textChanged, this, [this] { updateEncryptControls(); });
    connect(m_encryptBtn, &ElaPushButton::clicked, this, &VaultPage::runEncrypt);

    connect(m_rpxBrowseBtn, &ElaPushButton::clicked, this, &VaultPage::chooseRpxFile);
    connect(m_decOutputDirBrowseBtn, &ElaPushButton::clicked, this, &VaultPage::chooseDecOutputDir);
    connect(m_decPasswordEdit, &ElaLineEdit::textChanged, this, [this] { updateDecryptControls(); });
    connect(m_decOutputDirEdit, &ElaLineEdit::textChanged, this, [this] { updateDecryptControls(); });
    connect(m_decryptBtn, &ElaPushButton::clicked, this, &VaultPage::runDecrypt);

    retranslate();
}

void VaultPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
}

void VaultPage::retranslate() {
    m_title->setText(tr("Secure Vault & Encrypted Container Studio"));
    m_hint->setText(tr("Military-grade authenticated encryption (AES-256-GCM + PBKDF2 60,000 iterations) seamlessly interoperable with Android RePix .rpx vault containers."));

    m_tabWidget->setTabText(0, tr("Pack Container (.rpx)"));
    m_tabWidget->setTabText(1, tr("Extract Container (.rpx)"));

    m_srcBrowseBtn->setText(tr("Browse File..."));
    m_randomPwdBtn->setText(tr("🎲 Random"));
    m_destBrowseBtn->setText(tr("Save As..."));
    m_encryptBtn->setText(tr("🔒 Encrypt & Pack to .rpx"));

    m_rpxBrowseBtn->setText(tr("Browse .rpx..."));
    m_decOutputDirBrowseBtn->setText(tr("Browse Dir..."));
    m_decryptBtn->setText(tr("🔓 Verify & Decrypt Payload"));

    onPasswordChanged(m_encPasswordEdit->text());
}

void VaultPage::chooseSourceFile() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select File to Encrypt"), QString(),
        tr("All Files (*.*)"));
    if (!file.isEmpty()) {
        loadEncryptSource(file);
    }
}

void VaultPage::loadEncryptSource(const QString& path) {
    m_sourceFilePath = path;
    QFileInfo fi(path);
    m_srcFileLabel->setText(fi.fileName());
    m_srcInfoLabel->setText(tr("Source: %1 | Size: %2").arg(path, formatBytes(fi.size())));

    // Suggest default destination .rpx in same folder
    const QString defaultDest = fi.dir().filePath(fi.fileName() + ".rpx");
    m_destRpxEdit->setText(defaultDest);

    updateEncryptControls();
}

void VaultPage::chooseDestRpxFile() {
    const QString dest = QFileDialog::getSaveFileName(
        this, tr("Save Encrypted Container (.rpx)"), m_destRpxEdit->text(),
        tr("RePix Container (*.rpx);;All Files (*.*)"), nullptr, QFileDialog::DontConfirmOverwrite);
    if (!dest.isEmpty()) {
        m_destRpxEdit->setText(dest);
        updateEncryptControls();
    }
}

void VaultPage::generateRandomPassword() {
    const QString pwd = VaultCore::generateStrongPassword(16);
    m_encPasswordEdit->setText(pwd);
    m_encConfirmEdit->setText(pwd);
    m_statusLabel->setText(tr("Generated strong 16-character random password."));
}

void VaultPage::onPasswordChanged(const QString& pwd) {
    const int strength = VaultCore::evaluatePasswordStrength(pwd);
    QString desc;
    switch (strength) {
    case 0: desc = tr("Strength: Very Weak"); break;
    case 1: desc = tr("Strength: Weak"); break;
    case 2: desc = tr("Strength: Medium"); break;
    case 3: desc = tr("Strength: Strong"); break;
    case 4: desc = tr("Strength: Very Strong (Optimal)"); break;
    }
    m_pwdStrengthLabel->setText(desc);
    updateEncryptControls();
}

void VaultPage::updateEncryptControls() {
    const bool hasFile = !m_sourceFilePath.isEmpty() && QFile::exists(m_sourceFilePath);
    const bool pwdNotEmpty = !m_encPasswordEdit->text().isEmpty();
    const bool pwdMatch = m_encPasswordEdit->text() == m_encConfirmEdit->text();
    const bool destNotEmpty = !m_destRpxEdit->text().trimmed().isEmpty();

    m_encryptBtn->setEnabled(hasFile && pwdNotEmpty && pwdMatch && destNotEmpty);
}

void VaultPage::runEncrypt() {
    if (!m_encryptBtn->isEnabled()) return;

    m_statusLabel->setText(tr("Encrypting and packing container..."));
    QApplication::processEvents();

    const auto res = VaultCore::encryptFile(m_sourceFilePath, m_destRpxEdit->text().trimmed(),
                                           m_encPasswordEdit->text(), PBKDF2_ITERATIONS_V2);

    if (res.success) {
        m_statusLabel->setText(tr("Encrypted successfully in %1 ms | Output: %2 (%3)")
                                   .arg(res.elapsedMs)
                                   .arg(res.outputPath)
                                   .arg(formatBytes(res.processedBytes)));
    } else {
        m_statusLabel->setText(tr("Encryption failed: %1").arg(res.errorMessage));
    }
}

void VaultPage::chooseRpxFile() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Encrypted Container (.rpx)"), QString(),
        tr("RePix Container (*.rpx);;All Files (*.*)"));
    if (!file.isEmpty()) {
        loadDecryptRpx(file);
    }
}

void VaultPage::loadDecryptRpx(const QString& path) {
    m_rpxFilePath = path;
    QFileInfo fi(path);
    m_rpxFileLabel->setText(fi.fileName());
    m_rpxInfoLabel->setText(tr("Container: %1 | Size: %2").arg(path, formatBytes(fi.size())));

    // Inspect header
    m_inspectedHeader = VaultCore::inspectFile(path);
    if (m_inspectedHeader.valid) {
        m_containerInfoCard->setText(
            tr("• Version: RPX V%1 %2\n"
               "• Original Filename: %3\n"
               "• Plaintext Size: %4\n"
               "• Encryption Algorithm: AES-256-GCM (128-bit Authentication Tag)\n"
               "• Key Derivation: PBKDF2-HMAC-SHA256 (%5 iterations)")
                .arg(m_inspectedHeader.version)
                .arg(m_inspectedHeader.version == 2 ? tr("(AAD Full Integrity Authenticated)") : tr("(Legacy V1)"))
                .arg(m_inspectedHeader.originalFilename)
                .arg(formatBytes(m_inspectedHeader.plainLength))
                .arg(m_inspectedHeader.iterations));

        // Default extraction folder to same directory as .rpx
        m_decOutputDirEdit->setText(fi.dir().absolutePath());
    } else {
        m_containerInfoCard->setText(tr("Failed to inspect header: %1").arg(m_inspectedHeader.errorMessage));
    }

    updateDecryptControls();
}

void VaultPage::chooseDecOutputDir() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Extraction Destination Folder"), m_decOutputDirEdit->text());
    if (!dir.isEmpty()) {
        m_decOutputDirEdit->setText(dir);
        updateDecryptControls();
    }
}

void VaultPage::updateDecryptControls() {
    const bool hasFile = !m_rpxFilePath.isEmpty() && m_inspectedHeader.valid;
    const bool pwdNotEmpty = !m_decPasswordEdit->text().isEmpty();
    const bool directoryExists = QFileInfo(m_decOutputDirEdit->text().trimmed()).isDir();

    m_decryptBtn->setEnabled(hasFile && pwdNotEmpty && directoryExists);
}

void VaultPage::runDecrypt() {
    if (!m_decryptBtn->isEnabled()) return;

    m_statusLabel->setText(tr("Authenticating credentials and decrypting payload..."));
    QApplication::processEvents();

    const auto res = VaultCore::decryptFile(m_rpxFilePath, m_decOutputDirEdit->text().trimmed(),
                                           m_decPasswordEdit->text());

    if (res.success) {
        m_statusLabel->setText(tr("Decrypted successfully in %1 ms | Extracted: %2 (%3)")
                                   .arg(res.elapsedMs)
                                   .arg(res.outputPath)
                                   .arg(formatBytes(res.processedBytes)));
    } else {
        m_statusLabel->setText(tr("Decryption failed: %1").arg(res.errorMessage));
    }
}

void VaultPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void VaultPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    const QString path = urls.first().toLocalFile();
    if (path.isEmpty()) return;

    if (path.endsWith(".rpx", Qt::CaseInsensitive)) {
        m_tabWidget->setCurrentIndex(1);
        loadDecryptRpx(path);
    } else {
        m_tabWidget->setCurrentIndex(0);
        loadEncryptSource(path);
    }
}

} // namespace vault
