#include "ObfuscationPage.h"
#include "ImageObfuscator.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaDoubleSpinBox.h>
#include <ElaLineEdit.h>
#include <ElaComboBox.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QRandomGenerator>

namespace obfuscation {

class ObfuscationPreviewCanvas : public QWidget {
public:
    explicit ObfuscationPreviewCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumSize(320, 280);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setImage(const QImage& img) {
        m_image = img;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRect r = rect();
        p.fillRect(r, QColor(32, 32, 38));

        // Checkerboard
        const int sz = 12;
        for (int y = 0; y < r.height(); y += sz) {
            for (int x = 0; x < r.width(); x += sz) {
                const bool odd = ((x / sz) + (y / sz)) % 2 == 1;
                p.fillRect(x, y, sz, sz, odd ? QColor(42, 42, 50) : QColor(36, 36, 42));
            }
        }

        if (!m_image.isNull()) {
            const QSize scaledSize = m_image.size().scaled(r.size() - QSize(16, 16), Qt::KeepAspectRatio);
            const int px = (r.width() - scaledSize.width()) / 2;
            const int py = (r.height() - scaledSize.height()) / 2;
            const QRect imgRect(px, py, scaledSize.width(), scaledSize.height());
            p.drawImage(imgRect, m_image);
        } else {
            p.setPen(QColor(160, 160, 160, 180));
            p.drawText(r, Qt::AlignCenter, tr("Obfuscated or restored image will be previewed here"));
        }

        p.setPen(QColor(128, 128, 128, 60));
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }

private:
    QImage m_image;
};

ObfuscationPage::ObfuscationPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("obfuscationPage");
    setAcceptDrops(true);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setWidgetResizable(true);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);

    // Live theme adaptation without hardcoded backdrops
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

    // Split Row
    auto* splitRow = new QHBoxLayout;
    splitRow->setSpacing(20);
    mainLayout->addLayout(splitRow, 1);

    // Left Column: Source Image & Actions
    auto* leftCol = new QVBoxLayout;
    leftCol->setSpacing(14);
    splitRow->addLayout(leftCol, 5);

    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(14, 14, 14, 14);
    inputCardLayout->setSpacing(12);

    auto* cardTitle = ui::label(tr("Input Image"), 11, ui::Tone::Primary, inputCard);
    inputCardLayout->addWidget(cardTitle);

    m_sourcePreview = new QLabel(inputCard);
    m_sourcePreview->setFixedSize(180, 130);
    m_sourcePreview->setAlignment(Qt::AlignCenter);
    m_sourcePreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    inputCardLayout->addWidget(m_sourcePreview, 0, Qt::AlignCenter);

    m_sourceInfoLabel = ui::label(tr("Drop or select an image to scramble or restore"), 9, ui::Tone::Secondary, inputCard);
    m_sourceInfoLabel->setAlignment(Qt::AlignCenter);
    inputCardLayout->addWidget(m_sourceInfoLabel);

    auto* btnRow = new QHBoxLayout;
    btnRow->setSpacing(8);
    m_browseBtn = new ElaPushButton(inputCard);
    m_pasteBtn = new ElaPushButton(inputCard);
    btnRow->addWidget(m_browseBtn);
    btnRow->addWidget(m_pasteBtn);
    inputCardLayout->addLayout(btnRow);

    // Algorithm Selection
    auto* algoRow = new QHBoxLayout;
    algoRow->setSpacing(8);
    m_algoLabel = ui::label(tr("Algorithm:"), 9, ui::Tone::Secondary, inputCard);
    m_algoCombo = new ElaComboBox(inputCard);
    m_algoCombo->addItem(tr("🍅 Cherry Tomato (Gilbert Curve)"), static_cast<int>(ScrambleAlgorithm::Tomato));
    m_algoCombo->addItem(tr("🧱 Block Scramble (32x32 Grid)"), static_cast<int>(ScrambleAlgorithm::Block));
    m_algoCombo->addItem(tr("〰️ Row Pixel Scramble (Stripes)"), static_cast<int>(ScrambleAlgorithm::RowPixel));
    m_algoCombo->addItem(tr("❄️ Per-Pixel Scramble (2D Noise)"), static_cast<int>(ScrambleAlgorithm::PerPixel));
    m_algoCombo->addItem(tr("🌀 PicEncrypt Row Chaos (Logistic)"), static_cast<int>(ScrambleAlgorithm::PicEncryptRow));
    m_algoCombo->addItem(tr("🌪️ PicEncrypt Row+Col Dual Chaos"), static_cast<int>(ScrambleAlgorithm::PicEncryptRowColumn));
    m_algoCombo->addItem(tr("⚡ LCG Zero-Copy In-Place Shuffle"), static_cast<int>(ScrambleAlgorithm::LcgShuffle));
    algoRow->addWidget(m_algoLabel);
    algoRow->addWidget(m_algoCombo, 1);
    inputCardLayout->addLayout(algoRow);

    m_algoDescLabel = ui::label({}, 8, ui::Tone::Secondary, inputCard);
    m_algoDescLabel->setWordWrap(true);
    inputCardLayout->addWidget(m_algoDescLabel);

    // Double Key Widget (for Tomato and PicEncrypt)
    m_doubleKeyWidget = new QWidget(inputCard);
    auto* doubleKeyLayout = new QHBoxLayout(m_doubleKeyWidget);
    doubleKeyLayout->setContentsMargins(0, 0, 0, 0);
    doubleKeyLayout->setSpacing(8);
    m_keyLabel = ui::label(tr("Key:"), 9, ui::Tone::Secondary, m_doubleKeyWidget);
    m_doubleKeySpinBox = new ElaDoubleSpinBox(m_doubleKeyWidget);
    m_doubleKeySpinBox->setRange(0.01, 100.0);
    m_doubleKeySpinBox->setValue(1.0);
    m_doubleKeySpinBox->setSingleStep(0.1);
    m_doubleKeySpinBox->setDecimals(4);
    m_resetDoubleKeyBtn = new ElaPushButton(tr("Default"), m_doubleKeyWidget);
    doubleKeyLayout->addWidget(m_keyLabel);
    doubleKeyLayout->addWidget(m_doubleKeySpinBox, 1);
    doubleKeyLayout->addWidget(m_resetDoubleKeyBtn);
    inputCardLayout->addWidget(m_doubleKeyWidget);

    // String Key Widget (for Block, Row, PerPixel, Lcg)
    m_stringKeyWidget = new QWidget(inputCard);
    auto* stringKeyLayout = new QHBoxLayout(m_stringKeyWidget);
    stringKeyLayout->setContentsMargins(0, 0, 0, 0);
    stringKeyLayout->setSpacing(8);
    auto* strLabel = ui::label(tr("Password / Key:"), 9, ui::Tone::Secondary, m_stringKeyWidget);
    m_stringKeyEdit = new ElaLineEdit(m_stringKeyWidget);
    m_stringKeyEdit->setText("0.666");
    m_randomKeyBtn = new ElaPushButton(tr("🎲 Random"), m_stringKeyWidget);
    m_resetStringKeyBtn = new ElaPushButton(tr("Default"), m_stringKeyWidget);
    stringKeyLayout->addWidget(strLabel);
    stringKeyLayout->addWidget(m_stringKeyEdit, 1);
    stringKeyLayout->addWidget(m_randomKeyBtn);
    stringKeyLayout->addWidget(m_resetStringKeyBtn);
    inputCardLayout->addWidget(m_stringKeyWidget);
    m_stringKeyWidget->hide(); // Initially Tomato is selected

    // Actions Row
    auto* actionRow = new QHBoxLayout;
    actionRow->setSpacing(10);
    m_obfuscateBtn = new ElaPushButton(inputCard);
    m_restoreBtn = new ElaPushButton(inputCard);
    m_obfuscateBtn->setEnabled(false);
    m_restoreBtn->setEnabled(false);
    actionRow->addWidget(m_obfuscateBtn);
    actionRow->addWidget(m_restoreBtn);
    inputCardLayout->addLayout(actionRow);

    leftCol->addWidget(inputCard);
    leftCol->addStretch();

    // Right Column: Result Preview & Output
    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(14);
    splitRow->addLayout(rightCol, 6);

    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultCardLayout = new QVBoxLayout(resultCard);
    resultCardLayout->setContentsMargins(14, 14, 14, 14);
    resultCardLayout->setSpacing(12);

    auto* resultTitle = ui::label(tr("Processed Result Preview"), 11, ui::Tone::Primary, resultCard);
    resultCardLayout->addWidget(resultTitle);

    m_previewCanvas = new ObfuscationPreviewCanvas(resultCard);
    resultCardLayout->addWidget(m_previewCanvas, 1);

    auto* exportRow = new QHBoxLayout;
    exportRow->setSpacing(8);
    m_saveBtn = new ElaPushButton(resultCard);
    m_copyBtn = new ElaPushButton(resultCard);
    m_saveBtn->setEnabled(false);
    m_copyBtn->setEnabled(false);
    exportRow->addWidget(m_saveBtn);
    exportRow->addWidget(m_copyBtn);
    resultCardLayout->addLayout(exportRow);

    m_statusLabel = ui::label(tr("Ready."), 9, ui::Tone::Secondary, resultCard);
    m_statusLabel->setWordWrap(true);
    resultCardLayout->addWidget(m_statusLabel);

    rightCol->addWidget(resultCard, 1);

    // Signal connections
    connect(m_browseBtn, &ElaPushButton::clicked, this, &ObfuscationPage::chooseImage);
    connect(m_pasteBtn, &ElaPushButton::clicked, this, &ObfuscationPage::pasteFromClipboard);
    connect(m_algoCombo, QOverload<int>::of(&ElaComboBox::currentIndexChanged), this, &ObfuscationPage::onAlgorithmChanged);
    connect(m_resetDoubleKeyBtn, &ElaPushButton::clicked, this, &ObfuscationPage::resetKey);
    connect(m_resetStringKeyBtn, &ElaPushButton::clicked, this, &ObfuscationPage::resetKey);
    connect(m_randomKeyBtn, &ElaPushButton::clicked, this, &ObfuscationPage::generateRandomKey);
    connect(m_obfuscateBtn, &ElaPushButton::clicked, this, &ObfuscationPage::runObfuscate);
    connect(m_restoreBtn, &ElaPushButton::clicked, this, &ObfuscationPage::runRestore);
    connect(m_saveBtn, &ElaPushButton::clicked, this, &ObfuscationPage::saveResultImage);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &ObfuscationPage::copyToClipboard);

    retranslate();
    onAlgorithmChanged(0);
}

void ObfuscationPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
}

void ObfuscationPage::retranslate() {
    m_title->setText(tr("Image Obfuscation & Scrambler Studio"));
    m_hint->setText(tr("Lossless image scrambling and restoration compatible with RePix, PicEncrypt, and community Gilbert-curve standards."));

    m_browseBtn->setText(tr("Choose Image..."));
    m_pasteBtn->setText(tr("Paste Clipboard"));
    m_resetDoubleKeyBtn->setText(tr("Default"));
    m_resetStringKeyBtn->setText(tr("Default"));
    m_randomKeyBtn->setText(tr("🎲 Random"));
    m_obfuscateBtn->setText(tr("🍅 Obfuscate (Scramble)"));
    m_restoreBtn->setText(tr("🔓 Restore (De-obfuscate)"));
    m_saveBtn->setText(tr("Save Lossless PNG..."));
    m_copyBtn->setText(tr("Copy to Clipboard"));

    onAlgorithmChanged(m_algoCombo->currentIndex());
}

void ObfuscationPage::onAlgorithmChanged(int index) {
    const auto algo = static_cast<ScrambleAlgorithm>(m_algoCombo->itemData(index).toInt());
    const bool isDouble = (algo == ScrambleAlgorithm::Tomato ||
                           algo == ScrambleAlgorithm::PicEncryptRow ||
                           algo == ScrambleAlgorithm::PicEncryptRowColumn);

    m_doubleKeyWidget->setVisible(isDouble);
    m_stringKeyWidget->setVisible(!isDouble);

    if (algo == ScrambleAlgorithm::Tomato) {
        m_keyLabel->setText(tr("Multiplier:"));
        m_doubleKeySpinBox->setRange(0.0001, 100.0);
        m_doubleKeySpinBox->setSingleStep(0.1);
        m_doubleKeySpinBox->setValue(1.0);
        m_algoDescLabel->setText(tr("Hilbert/Gilbert space-filling curve pixel permutation. 100% compatible with community Cherry Tomato standard."));
    } else if (algo == ScrambleAlgorithm::PicEncryptRow) {
        m_keyLabel->setText(tr("Logistic Key (0~1):"));
        m_doubleKeySpinBox->setRange(0.0001, 0.9999);
        m_doubleKeySpinBox->setSingleStep(0.01);
        m_doubleKeySpinBox->setValue(0.666);
        m_algoDescLabel->setText(tr("1D Logistic chaos map row permutation. Compatible with Android PicEncrypt row encryption."));
    } else if (algo == ScrambleAlgorithm::PicEncryptRowColumn) {
        m_keyLabel->setText(tr("Logistic Key (0~1):"));
        m_doubleKeySpinBox->setRange(0.0001, 0.9999);
        m_doubleKeySpinBox->setSingleStep(0.01);
        m_doubleKeySpinBox->setValue(0.666);
        m_algoDescLabel->setText(tr("Dual cascade Logistic chaos map (Row then Column). High diffusion and avalanche effect."));
    } else if (algo == ScrambleAlgorithm::Block) {
        m_algoDescLabel->setText(tr("Partitions image into 32x32 blocks and permutes block positions using MD5-derived Fisher-Yates shuffle."));
    } else if (algo == ScrambleAlgorithm::RowPixel) {
        m_algoDescLabel->setText(tr("Permutes horizontal pixels per row based on MD5 shuffle sequence, producing distinct stripe distortion."));
    } else if (algo == ScrambleAlgorithm::PerPixel) {
        m_algoDescLabel->setText(tr("2D cross permutation per pixel using MD5 shuffle, producing fine-grained snowflake noise."));
    } else if (algo == ScrambleAlgorithm::LcgShuffle) {
        m_algoDescLabel->setText(tr("Linear Congruential Generator (LCG) zero-copy in-place Fisher-Yates shuffle. Blazing fast for multi-megapixel images."));
    }
}

void ObfuscationPage::chooseImage() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Image"), QString(),
        tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (!file.isEmpty()) {
        loadImage(file);
    }
}

void ObfuscationPage::pasteFromClipboard() {
    const auto* clipboard = QApplication::clipboard();
    const QImage img = clipboard->image();
    if (!img.isNull()) {
        setImage(img, tr("From Clipboard"));
    } else {
        m_statusLabel->setText(tr("No image found in clipboard."));
    }
}

void ObfuscationPage::loadImage(const QString& path) {
    QImage img(path);
    if (!img.isNull()) {
        setImage(img, QFileInfo(path).fileName());
    }
}

void ObfuscationPage::setImage(const QImage& img, const QString& sourceInfo) {
    m_sourceImg = img;
    m_sourcePreview->setPixmap(QPixmap::fromImage(
        img.scaled(m_sourcePreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));

    const QString dimStr = tr("%1x%2 px (%3 pixels)").arg(img.width()).arg(img.height()).arg(img.width() * img.height());
    m_sourceInfoLabel->setText(sourceInfo.isEmpty() ? dimStr : QString("%1 - %2").arg(sourceInfo, dimStr));

    updateControlsState();
}

void ObfuscationPage::resetKey() {
    const auto algo = static_cast<ScrambleAlgorithm>(m_algoCombo->currentData().toInt());
    if (algo == ScrambleAlgorithm::Tomato) {
        m_doubleKeySpinBox->setValue(1.0);
    } else if (algo == ScrambleAlgorithm::PicEncryptRow || algo == ScrambleAlgorithm::PicEncryptRowColumn) {
        m_doubleKeySpinBox->setValue(0.666);
    } else {
        m_stringKeyEdit->setText("0.666");
    }
}

void ObfuscationPage::generateRandomKey() {
    const QString chars = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnpqrstuvwxyz23456789";
    QString key;
    key.reserve(8);
    for (int i = 0; i < 8; ++i) {
        int idx = QRandomGenerator::global()->bounded(chars.length());
        key.append(chars.at(idx));
    }
    m_stringKeyEdit->setText(key);
}

void ObfuscationPage::updateControlsState() {
    const bool hasImage = !m_sourceImg.isNull();
    m_obfuscateBtn->setEnabled(hasImage);
    m_restoreBtn->setEnabled(hasImage);
}

ScrambleOptions ObfuscationPage::currentOptions() const {
    ScrambleOptions opt;
    opt.algorithm = static_cast<ScrambleAlgorithm>(m_algoCombo->currentData().toInt());
    opt.doubleKey = m_doubleKeySpinBox->value();
    opt.stringKey = m_stringKeyEdit->text().trimmed();
    if (opt.stringKey.isEmpty()) {
        opt.stringKey = "0.666";
    }
    opt.blockCount = 32;
    return opt;
}

void ObfuscationPage::runObfuscate() {
    if (m_sourceImg.isNull()) return;

    const auto options = currentOptions();
    m_statusLabel->setText(tr("Scrambling image..."));

    const auto res = ImageObfuscator::obfuscate(m_sourceImg, options);
    if (res.success) {
        m_resultImg = res.resultImage;
        m_previewCanvas->setImage(m_resultImg);
        m_saveBtn->setEnabled(true);
        m_copyBtn->setEnabled(true);
        m_statusLabel->setText(tr("Scrambled in %1 ms | Size: %2x%3 px | Rating: %4% | Entropy: %5 bits | Corr: %6")
                                   .arg(res.elapsedMs)
                                   .arg(m_resultImg.width())
                                   .arg(m_resultImg.height())
                                   .arg(QString::number(res.metrics.scrambleScore, 'f', 1))
                                   .arg(QString::number(res.metrics.entropy, 'f', 2))
                                   .arg(QString::number(res.metrics.correlation, 'f', 3)));
    } else {
        m_statusLabel->setText(tr("Scramble failed: %1").arg(res.errorMessage));
    }
}

void ObfuscationPage::runRestore() {
    if (m_sourceImg.isNull()) return;

    const auto options = currentOptions();
    m_statusLabel->setText(tr("Restoring image..."));

    const auto res = ImageObfuscator::deobfuscate(m_sourceImg, options);
    if (res.success) {
        m_resultImg = res.resultImage;
        m_previewCanvas->setImage(m_resultImg);
        m_saveBtn->setEnabled(true);
        m_copyBtn->setEnabled(true);
        m_statusLabel->setText(tr("Restored in %1 ms | Size: %2x%3 px | Restored Entropy: %4 bits | Corr: %5")
                                   .arg(res.elapsedMs)
                                   .arg(m_resultImg.width())
                                   .arg(m_resultImg.height())
                                   .arg(QString::number(res.metrics.entropy, 'f', 2))
                                   .arg(QString::number(res.metrics.correlation, 'f', 3)));
    } else {
        m_statusLabel->setText(tr("Restoration failed: %1").arg(res.errorMessage));
    }
}

void ObfuscationPage::saveResultImage() {
    if (m_resultImg.isNull()) return;

    const QString dest = QFileDialog::getSaveFileName(
        this, tr("Save Lossless PNG"), "obfuscated.png",
        tr("PNG Images (*.png)"), nullptr, QFileDialog::DontConfirmOverwrite);

    if (dest.isEmpty()) return;

    QFileInfo fi(dest);
    if (fi.exists()) {
        m_statusLabel->setText(tr("File already exists. Aborted to avoid accidental overwrite: %1").arg(dest));
        return;
    }

    if (m_resultImg.save(dest, "PNG")) {
        m_statusLabel->setText(tr("Saved successfully to: %1").arg(dest));
    } else {
        m_statusLabel->setText(tr("Failed to save image."));
    }
}

void ObfuscationPage::copyToClipboard() {
    if (m_resultImg.isNull()) return;
    QApplication::clipboard()->setImage(m_resultImg);
    m_statusLabel->setText(tr("Result image copied to clipboard!"));
}

void ObfuscationPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void ObfuscationPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    const QString localPath = urls.first().toLocalFile();
    if (!localPath.isEmpty()) {
        loadImage(localPath);
    }
}

} // namespace obfuscation
