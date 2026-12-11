#include "ObfuscationPage.h"
#include "ImageObfuscator.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaDoubleSpinBox.h>
#include <ElaLineEdit.h>
#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaScrollArea.h>

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QVBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QtConcurrentRun>

namespace obfuscation {

namespace {
constexpr int WideWorkspaceWidth = 760;
constexpr qint64 MaxObfuscationInputPixels = 25'000'000;
constexpr qint64 SyncThresholdPixels = 65536;

QImage loadImageWithCap(const QString& path, QString* errorOut) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize declaredSize = reader.size();
    if (declaredSize.isValid() && declaredSize.width() > 0 && declaredSize.height() > 0) {
        if (static_cast<qint64>(declaredSize.width()) * declaredSize.height() > MaxObfuscationInputPixels) {
            if (errorOut) {
                *errorOut = QObject::tr("Image exceeds 25M pixel limit (%1x%2).")
                                .arg(declaredSize.width()).arg(declaredSize.height());
            }
            return {};
        }
    }
    QImage img = reader.read();
    if (img.isNull()) {
        if (errorOut) {
            *errorOut = reader.errorString();
        }
        return {};
    }
    if (static_cast<qint64>(img.width()) * img.height() > MaxObfuscationInputPixels) {
        if (errorOut) {
            *errorOut = QObject::tr("Image exceeds 25M pixel limit (%1x%2).")
                            .arg(img.width()).arg(img.height());
        }
        return {};
    }
    return img;
}
} // namespace

class ObfuscationPreviewCanvas : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(obfuscation::ObfuscationPreviewCanvas)

public:
    void retranslate() {
        setAccessibleDescription(tr("Obfuscated or restored image will be previewed here"));
        update();
    }

    explicit ObfuscationPreviewCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(240);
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
            p.setPen(QColor(195, 195, 205));
            p.drawText(r.adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                       accessibleDescription());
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

    m_scroll = new ElaScrollArea(this);
    m_scroll->setObjectName("obfuscationScroll");
    ui::styleToolScrollArea(m_scroll);
    outerLayout->addWidget(m_scroll);

    auto* content = new QWidget(m_scroll);
    m_scroll->setWidget(content);

    // Live theme adaptation without hardcoded backdrops
    content->setAutoFillBackground(false);
    m_scroll->viewport()->setAutoFillBackground(false);

    auto* mainLayout = new QVBoxLayout(content);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(14);

    // Header
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    mainLayout->addWidget(m_title);
    mainLayout->addWidget(m_hint);

    m_workspaceLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    m_workspaceLayout->setObjectName("obfuscationWorkspace");
    m_workspaceLayout->setSpacing(14);
    mainLayout->addLayout(m_workspaceLayout, 1);

    // Left Column: Source Image & Actions
    auto* leftCol = new QVBoxLayout;
    leftCol->setSpacing(14);
    m_workspaceLayout->addLayout(leftCol, 5);

    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(14, 14, 14, 14);
    inputCardLayout->setSpacing(12);

    m_sourceTitle = ui::label({}, 11, ui::Tone::Primary, inputCard);
    inputCardLayout->addWidget(m_sourceTitle);

    auto* btnRow = new ElaFlowLayout(0, 8, 6);
    btnRow->setIsAnimation(false);
    m_browseBtn = new ElaPushButton(inputCard);
    m_browseBtn->setObjectName("obfuscationBrowse");
    m_pasteBtn = new ElaPushButton(inputCard);
    m_pasteBtn->setObjectName("obfuscationPaste");
    btnRow->addWidget(m_browseBtn);
    btnRow->addWidget(m_pasteBtn);
    inputCardLayout->addLayout(btnRow);

    m_sourcePreview = new QLabel(inputCard);
    m_sourcePreview->setObjectName("obfuscationSourcePreview");
    m_sourcePreview->setFixedSize(160, 112);
    m_sourcePreview->setAlignment(Qt::AlignCenter);
    m_sourcePreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    inputCardLayout->addWidget(m_sourcePreview, 0, Qt::AlignCenter);
    m_sourcePreview->hide();

    m_sourceInfoLabel = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    m_sourceInfoLabel->setWordWrap(true);
    m_sourceInfoLabel->setTextFormat(Qt::PlainText);
    auto sourceInfoPolicy = m_sourceInfoLabel->sizePolicy();
    sourceInfoPolicy.setHorizontalPolicy(QSizePolicy::Ignored);
    m_sourceInfoLabel->setSizePolicy(sourceInfoPolicy);
    inputCardLayout->addWidget(m_sourceInfoLabel);
    leftCol->addWidget(inputCard);

    auto* settingsCard = new QFrame(content);
    ui::styleCard(settingsCard);
    auto* settingsLayout = new QVBoxLayout(settingsCard);
    settingsLayout->setContentsMargins(14, 14, 14, 14);
    settingsLayout->setSpacing(10);

    // Algorithm Selection
    m_algoLabel = ui::label({}, 11, ui::Tone::Primary, settingsCard);
    m_algoCombo = new ElaComboBox(settingsCard);
    m_algoCombo->setObjectName("obfuscationAlgorithm");
    m_algoLabel->setBuddy(m_algoCombo);
    for (const auto algorithm : {ScrambleAlgorithm::Tomato, ScrambleAlgorithm::Block, ScrambleAlgorithm::RowPixel,
                                 ScrambleAlgorithm::PerPixel, ScrambleAlgorithm::PicEncryptRow,
                                 ScrambleAlgorithm::PicEncryptRowColumn, ScrambleAlgorithm::LcgShuffle}) {
        m_algoCombo->addItem({}, static_cast<int>(algorithm));
    }
    settingsLayout->addWidget(m_algoLabel);
    settingsLayout->addWidget(m_algoCombo);

    m_algoDescLabel = ui::label({}, 9, ui::Tone::Secondary, settingsCard);
    m_algoDescLabel->setWordWrap(true);
    settingsLayout->addWidget(m_algoDescLabel);

    // Double Key Widget (for Tomato and PicEncrypt)
    m_doubleKeyWidget = new QWidget(settingsCard);
    auto* doubleKeyLayout = new QVBoxLayout(m_doubleKeyWidget);
    doubleKeyLayout->setContentsMargins(0, 0, 0, 0);
    doubleKeyLayout->setSpacing(8);
    m_keyLabel = ui::label(tr("Key:"), 9, ui::Tone::Secondary, m_doubleKeyWidget);
    doubleKeyLayout->addWidget(m_keyLabel);
    auto* numericActions = new QHBoxLayout;
    numericActions->setSpacing(8);
    m_doubleKeySpinBox = new ElaDoubleSpinBox(m_doubleKeyWidget);
    m_doubleKeySpinBox->setObjectName("obfuscationNumericKey");
    m_keyLabel->setBuddy(m_doubleKeySpinBox);
    m_doubleKeySpinBox->setRange(0.01, 100.0);
    m_doubleKeySpinBox->setValue(1.0);
    m_doubleKeySpinBox->setSingleStep(0.1);
    m_doubleKeySpinBox->setDecimals(4);
    // The widest value ("100.0000") plus the step arrows must fit, or the last digit is cut.
    m_doubleKeySpinBox->setMinimumWidth(m_doubleKeySpinBox->fontMetrics().horizontalAdvance("100.0000") + 96);
    m_resetDoubleKeyBtn = new ElaPushButton(tr("Default"), m_doubleKeyWidget);
    m_resetDoubleKeyBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    numericActions->addWidget(m_doubleKeySpinBox, 1);
    numericActions->addWidget(m_resetDoubleKeyBtn);
    doubleKeyLayout->addLayout(numericActions);
    settingsLayout->addWidget(m_doubleKeyWidget);

    // String Key Widget (for Block, Row, PerPixel, Lcg)
    m_stringKeyWidget = new QWidget(settingsCard);
    auto* stringKeyLayout = new QVBoxLayout(m_stringKeyWidget);
    stringKeyLayout->setContentsMargins(0, 0, 0, 0);
    stringKeyLayout->setSpacing(8);
    m_stringKeyLabel = ui::label({}, 9, ui::Tone::Secondary, m_stringKeyWidget);
    m_stringKeyEdit = new ElaLineEdit(m_stringKeyWidget);
    m_stringKeyEdit->setObjectName("obfuscationStringKey");
    m_stringKeyLabel->setBuddy(m_stringKeyEdit);
    m_stringKeyEdit->setText("0.666");
    m_randomKeyBtn = new ElaPushButton(tr("🎲 Random"), m_stringKeyWidget);
    m_resetStringKeyBtn = new ElaPushButton(tr("Default"), m_stringKeyWidget);
    stringKeyLayout->addWidget(m_stringKeyLabel);
    stringKeyLayout->addWidget(m_stringKeyEdit);
    auto* stringActions = new ElaFlowLayout(0, 8, 6);
    stringActions->setIsAnimation(false);
    stringActions->addWidget(m_randomKeyBtn);
    stringActions->addWidget(m_resetStringKeyBtn);
    stringKeyLayout->addLayout(stringActions);
    settingsLayout->addWidget(m_stringKeyWidget);
    m_stringKeyWidget->hide(); // Initially Tomato is selected

    // Actions Row
    auto* actionRow = new ElaFlowLayout(0, 8, 6);
    actionRow->setIsAnimation(false);
    m_obfuscateBtn = new ElaPushButton(settingsCard);
    m_obfuscateBtn->setObjectName("obfuscationRun");
    ui::primaryButton(m_obfuscateBtn);
    m_restoreBtn = new ElaPushButton(settingsCard);
    m_restoreBtn->setObjectName("obfuscationRestore");
    m_obfuscateBtn->setEnabled(false);
    m_restoreBtn->setEnabled(false);
    actionRow->addWidget(m_obfuscateBtn);
    actionRow->addWidget(m_restoreBtn);
    settingsLayout->addLayout(actionRow);

    leftCol->addWidget(settingsCard);
    leftCol->addStretch();

    // Right Column: Result Preview & Output
    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(14);
    m_workspaceLayout->addLayout(rightCol, 6);

    auto* resultCard = new QFrame(content);
    ui::styleCard(resultCard);
    auto* resultCardLayout = new QVBoxLayout(resultCard);
    resultCardLayout->setContentsMargins(14, 14, 14, 14);
    resultCardLayout->setSpacing(12);

    m_resultTitle = ui::label({}, 11, ui::Tone::Primary, resultCard);
    m_resultTitle->setWordWrap(true);
    resultCardLayout->addWidget(m_resultTitle);

    auto* exportRow = new ElaFlowLayout(0, 8, 6);
    exportRow->setIsAnimation(false);
    m_saveBtn = new ElaPushButton(resultCard);
    m_saveBtn->setObjectName("obfuscationSave");
    ui::primaryButton(m_saveBtn);
    m_copyBtn = new ElaPushButton(resultCard);
    m_copyBtn->setObjectName("obfuscationCopy");
    m_saveBtn->setEnabled(false);
    m_copyBtn->setEnabled(false);
    exportRow->addWidget(m_saveBtn);
    exportRow->addWidget(m_copyBtn);
    resultCardLayout->addLayout(exportRow);

    m_previewCanvas = new ObfuscationPreviewCanvas(resultCard);
    m_previewCanvas->setObjectName("obfuscationResultCanvas");
    resultCardLayout->addWidget(m_previewCanvas, 1);

    m_statusLabel = ui::label(tr("Ready."), 9, ui::Tone::Secondary, resultCard);
    m_statusLabel->setObjectName("obfuscationStatus");
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setTextFormat(Qt::PlainText);
    auto statusPolicy = m_statusLabel->sizePolicy();
    statusPolicy.setHorizontalPolicy(QSizePolicy::Ignored);
    m_statusLabel->setSizePolicy(statusPolicy);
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

    m_processWatcher = new QFutureWatcher<ObfuscationResult>(this);
    connect(m_processWatcher, &QFutureWatcher<ObfuscationResult>::finished, this, [this] {
        if (m_pendingRevision != m_processRevision) {
            return;
        }
        applyObfuscationResult(m_processWatcher->result(), m_pendingIsRestore);
    });

    retranslate();
}

ObfuscationPage::~ObfuscationPage() {
    if (m_processWatcher && m_processWatcher->isRunning()) {
        m_processWatcher->waitForFinished();
    }
}

void ObfuscationPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        const double key = m_doubleKeySpinBox->value();
        retranslate();
        m_doubleKeySpinBox->setValue(key);
    }
}

void ObfuscationPage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    if (m_workspaceLayout) {
        m_workspaceLayout->setDirection(event->size().width() >= WideWorkspaceWidth
            ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    }
}

void ObfuscationPage::retranslate() {
    m_previewCanvas->retranslate();
    m_title->setText(tr("Image Obfuscation"));
    m_hint->setText(tr("Scramble an image or restore it with the matching method and key."));

    m_sourceTitle->setText(tr("Input Image"));
    m_resultTitle->setText(tr("Processed Result Preview"));
    m_algoLabel->setText(tr("Algorithm:"));
    m_stringKeyLabel->setText(tr("Password / Key:"));
    m_algoCombo->setItemText(0, tr("🍅 Cherry Tomato (Gilbert Curve)"));
    m_algoCombo->setItemText(1, tr("🧱 Block Scramble (32x32 Grid)"));
    m_algoCombo->setItemText(2, tr("〰️ Row Pixel Scramble (Stripes)"));
    m_algoCombo->setItemText(3, tr("❄️ Per-Pixel Scramble (2D Noise)"));
    m_algoCombo->setItemText(4, tr("🌀 PicEncrypt Row Chaos (Logistic)"));
    m_algoCombo->setItemText(5, tr("🌪️ PicEncrypt Row+Col Dual Chaos"));
    m_algoCombo->setItemText(6, tr("⚡ LCG Zero-Copy In-Place Shuffle"));
    if (m_sourceImg.isNull()) {
        m_sourceInfoLabel->setText(tr("Drop or select an image to scramble or restore"));
    }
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
    QString err;
    QImage img = loadImageWithCap(path, &err);
    if (!img.isNull()) {
        setImage(img, QFileInfo(path).fileName());
    } else if (!err.isEmpty() && m_statusLabel) {
        m_statusLabel->setText(tr("Failed to load image: %1").arg(err));
    }
}

void ObfuscationPage::setImage(const QImage& img, const QString& sourceInfo) {
    ++m_processRevision;
    m_sourceImg = img;
    m_sourcePreview->setPixmap(QPixmap::fromImage(
        img.scaled(m_sourcePreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    m_sourcePreview->show();

    const qint64 pixels = static_cast<qint64>(img.width()) * img.height();
    const QString dimStr = tr("%1x%2 px (%3 pixels)").arg(img.width()).arg(img.height()).arg(pixels);
    m_sourceInfoLabel->setText(sourceInfo.isEmpty() ? dimStr : QString("%1 - %2").arg(sourceInfo, dimStr));

    updateControlsState();
}

void ObfuscationPage::showResult(const QImage& image) {
    m_resultImg = image;
    m_previewCanvas->setImage(m_resultImg);
    m_saveBtn->setEnabled(true);
    m_copyBtn->setEnabled(true);
    if (m_workspaceLayout->direction() == QBoxLayout::TopToBottom) {
        m_scroll->ensureWidgetVisible(m_previewCanvas, 0, 12);
    }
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
    startProcessing(false);
}

void ObfuscationPage::runRestore() {
    startProcessing(true);
}

void ObfuscationPage::startProcessing(bool restore) {
    if (m_sourceImg.isNull()) return;

    const quint64 rev = ++m_processRevision;
    const auto options = currentOptions();
    m_statusLabel->setText(restore ? tr("Restoring image...") : tr("Scrambling image..."));

    const QImage srcCopy = m_sourceImg;
    const qint64 pixels = static_cast<qint64>(srcCopy.width()) * srcCopy.height();
    if (pixels <= SyncThresholdPixels || !m_processWatcher) {
        const auto res = restore
            ? ImageObfuscator::deobfuscate(srcCopy, options)
            : ImageObfuscator::obfuscate(srcCopy, options);
        applyObfuscationResult(res, restore);
        return;
    }

    m_pendingRevision = rev;
    m_pendingIsRestore = restore;
    m_processWatcher->setFuture(QtConcurrent::run([srcCopy, options, restore]() {
        return restore
            ? ImageObfuscator::deobfuscate(srcCopy, options)
            : ImageObfuscator::obfuscate(srcCopy, options);
    }));
}

void ObfuscationPage::applyObfuscationResult(const ObfuscationResult& res, bool restore) {
    if (res.success) {
        showResult(res.resultImage);
        if (!restore) {
            m_statusLabel->setText(tr("Scrambled in %1 ms | Size: %2x%3 px | Rating: %4% | Entropy: %5 bits | Corr: %6")
                                       .arg(res.elapsedMs)
                                       .arg(m_resultImg.width())
                                       .arg(m_resultImg.height())
                                       .arg(QString::number(res.metrics.scrambleScore, 'f', 1))
                                       .arg(QString::number(res.metrics.entropy, 'f', 2))
                                       .arg(QString::number(res.metrics.correlation, 'f', 3)));
        } else {
            m_statusLabel->setText(tr("Restored in %1 ms | Size: %2x%3 px | Restored Entropy: %4 bits | Corr: %5")
                                       .arg(res.elapsedMs)
                                       .arg(m_resultImg.width())
                                       .arg(m_resultImg.height())
                                       .arg(QString::number(res.metrics.entropy, 'f', 2))
                                       .arg(QString::number(res.metrics.correlation, 'f', 3)));
        }
    } else {
        m_statusLabel->setText(restore
            ? tr("Restoration failed: %1").arg(res.errorMessage)
            : tr("Scramble failed: %1").arg(res.errorMessage));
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
