#include "UrlPage.h"
#include "UrlCodec.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaComboBox.h>
#include <ElaPlainTextEdit.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>

namespace urlcodec {

UrlPage::UrlPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("urlPage");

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
    m_title = ui::label(tr("URL Codec"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("Encode, decode, or unwrap nested escapes. Inspect text encodings and query parameters."),
                       10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Input Card
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(16, 14, 16, 14);
    inputCardLayout->setSpacing(10);

    auto* inputHeader = ui::label(tr("Input URL or Percent-Encoded String:"), 10, ui::Tone::Primary, inputCard);
    inputHeader->setObjectName("urlInputHeader");
    inputCardLayout->addWidget(inputHeader);

    m_inputEdit = new ElaPlainTextEdit(inputCard);
    m_inputEdit->setObjectName("urlInput");
    m_inputEdit->setFont(QFont("Consolas", 10));
    m_inputEdit->setMinimumHeight(68);
    m_inputEdit->setMaximumHeight(100);
    m_inputEdit->setPlaceholderText(tr("Paste URL or encoded text here (e.g. %25E4%25BD%25A0 or %C4%E3%BA%C3)..."));
    inputCardLayout->addWidget(m_inputEdit);

    // Actions Row
    auto* actionsRow = new ElaFlowLayout(0, 8, 6);
    actionsRow->setIsAnimation(false);

    m_decodeBtn = new ElaPushButton(tr("Decode"), inputCard);
    m_recursiveBtn = new ElaPushButton(tr("Decode all layers"), inputCard);
    m_recursiveBtn->setObjectName("urlDeepDecode");
    ui::primaryButton(m_recursiveBtn);

    m_encodeBtn = new ElaPushButton(tr("Encode"), inputCard);
    m_clearBtn = new ElaPushButton(tr("Clear"), inputCard);

    actionsRow->addWidget(m_recursiveBtn);
    actionsRow->addWidget(m_decodeBtn);
    actionsRow->addWidget(m_encodeBtn);
    actionsRow->addWidget(m_clearBtn);
    inputCardLayout->addLayout(actionsRow);

    m_samples = new ElaComboBox(inputCard);
    m_samples->setObjectName("urlSamples");
    m_samples->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_samples->setMinimumContentsLength(12);
    m_samples->addItem(QString());
    m_samples->addItem(QString(), QStringLiteral("https://example.com/search?q=%25E4%25BD%25A0%25E5%25A5%25BD%2520%25E4%25B8%2596%25E7%2595%258C"));
    m_samples->addItem(QString(), QStringLiteral("%C4%E3%BA%C3%CA%C0%BD%E7"));
    m_samples->addItem(QString(), QStringLiteral("https://api.site.com/v1/user?id=1024&name=%E6%9D%8E%E9%9B%B7&token=xyz998&action=%252Fhome"));
    inputCardLayout->addWidget(m_samples);

    contentLayout->addWidget(inputCard);

    // Output Result Card
    auto* outputCard = new QFrame(content);
    ui::styleCard(outputCard);
    auto* outputCardLayout = new QVBoxLayout(outputCard);
    outputCardLayout->setContentsMargins(16, 14, 16, 14);
    outputCardLayout->setSpacing(10);

    auto* outHeaderRow = new ElaFlowLayout(0, 8, 6);
    outHeaderRow->setIsAnimation(false);
    auto* outTitle = ui::label(tr("Result"), 11, ui::Tone::Primary, outputCard);
    outTitle->setObjectName("urlOutTitle");
    m_depthLabel = ui::label(tr("Depth: 0"), 9, ui::Tone::Secondary, outputCard);
    m_copyDecodedBtn = new ElaPushButton(tr("Copy Output"), outputCard);

    outHeaderRow->addWidget(outTitle);
    outHeaderRow->addWidget(m_copyDecodedBtn);
    outputCardLayout->addLayout(outHeaderRow);
    outputCardLayout->addWidget(m_depthLabel);

    m_outputEdit = new ElaPlainTextEdit(outputCard);
    m_outputEdit->setFont(QFont("Consolas", 10));
    m_outputEdit->setReadOnly(true);
    m_outputEdit->setMinimumHeight(80);
    m_outputEdit->setMaximumHeight(130);
    outputCardLayout->addWidget(m_outputEdit);

    contentLayout->addWidget(outputCard);

    // Charset Recovery Card
    auto* charsetCard = new QFrame(content);
    ui::styleCard(charsetCard);
    auto* charsetCardLayout = new QVBoxLayout(charsetCard);
    charsetCardLayout->setContentsMargins(16, 14, 16, 14);
    charsetCardLayout->setSpacing(10);

    auto* csTitle = ui::label(tr("Text encodings"), 11, ui::Tone::Primary, charsetCard);
    csTitle->setObjectName("urlCsTitle");
    charsetCardLayout->addWidget(csTitle);

    auto* csGrid = new QGridLayout;
    csGrid->setHorizontalSpacing(14);
    csGrid->setVerticalSpacing(8);

    auto* utf8Title = ui::label(tr("UTF-8:"), 10, ui::Tone::Secondary, charsetCard);
    utf8Title->setObjectName("urlUtf8Title");
    m_utf8Label = new QLabel("-", charsetCard);
    m_utf8Label->setObjectName("urlUtf8Candidate");
    m_utf8Label->setFont(QFont("Consolas", 10));
    m_utf8Label->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* gbkTitle = ui::label(tr("GBK / GB18030:"), 10, ui::Tone::Secondary, charsetCard);
    gbkTitle->setObjectName("urlGbkTitle");
    m_gbkLabel = new QLabel("-", charsetCard);
    m_gbkLabel->setFont(QFont("Consolas", 10));
    m_gbkLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* big5Title = ui::label(tr("Big5:"), 10, ui::Tone::Secondary, charsetCard);
    big5Title->setObjectName("urlBig5Title");
    m_big5Label = new QLabel("-", charsetCard);
    m_big5Label->setFont(QFont("Consolas", 10));
    m_big5Label->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* sjisTitle = ui::label(tr("Shift-JIS:"), 10, ui::Tone::Secondary, charsetCard);
    sjisTitle->setObjectName("urlSjisTitle");
    m_shiftJisLabel = new QLabel("-", charsetCard);
    m_shiftJisLabel->setFont(QFont("Consolas", 10));
    m_shiftJisLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    for (auto* label : {m_utf8Label, m_gbkLabel, m_big5Label, m_shiftJisLabel}) {
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }
    csGrid->setColumnStretch(1, 1);

    csGrid->addWidget(utf8Title, 0, 0);
    csGrid->addWidget(m_utf8Label, 0, 1);
    csGrid->addWidget(gbkTitle, 1, 0);
    csGrid->addWidget(m_gbkLabel, 1, 1);
    csGrid->addWidget(big5Title, 2, 0);
    csGrid->addWidget(m_big5Label, 2, 1);
    csGrid->addWidget(sjisTitle, 3, 0);
    csGrid->addWidget(m_shiftJisLabel, 3, 1);

    charsetCardLayout->addLayout(csGrid);
    contentLayout->addWidget(charsetCard);

    // Query Parameters Table Card
    auto* paramCard = new QFrame(content);
    ui::styleCard(paramCard);
    auto* paramCardLayout = new QVBoxLayout(paramCard);
    paramCardLayout->setContentsMargins(16, 14, 16, 14);
    paramCardLayout->setSpacing(10);

    auto* paramHeaderRow = new ElaFlowLayout(0, 8, 6);
    paramHeaderRow->setIsAnimation(false);
    auto* paramTitle = ui::label(tr("Query parameters"), 11, ui::Tone::Primary, paramCard);
    paramTitle->setObjectName("urlParamTitle");
    auto* copyParamBtn = new ElaPushButton(tr("Copy Parameters (JSON)"), paramCard);
    copyParamBtn->setObjectName("urlCopyParamBtn");

    paramHeaderRow->addWidget(paramTitle);
    paramHeaderRow->addWidget(copyParamBtn);
    paramCardLayout->addLayout(paramHeaderRow);

    m_paramTable = new QTableWidget(paramCard);
    ui::styleTableWidget(m_paramTable);
    m_paramTable->setColumnCount(2);
    m_paramTable->setHorizontalHeaderLabels({tr("Key"), tr("Value")});
    m_paramTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_paramTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_paramTable->verticalHeader()->setVisible(false);
    m_paramTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_paramTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_paramTable->setMinimumHeight(110);
    m_paramTable->setMaximumHeight(180);

    paramCardLayout->addWidget(m_paramTable);
    contentLayout->addWidget(paramCard);

    // Connections
    connect(m_recursiveBtn, &ElaPushButton::clicked, this, &UrlPage::onRecursiveDecodeClicked);
    connect(m_decodeBtn, &ElaPushButton::clicked, this, &UrlPage::onDecodeClicked);
    connect(m_encodeBtn, &ElaPushButton::clicked, this, &UrlPage::onEncodeClicked);
    connect(m_clearBtn, &ElaPushButton::clicked, this, &UrlPage::onClearClicked);

    connect(m_samples, &QComboBox::activated, this, [this](int index) {
        if (const auto sample = m_samples->itemData(index); sample.isValid()) {
            onPresetClicked(sample.toString());
            m_samples->setCurrentIndex(0);
        }
    });

    connect(m_copyDecodedBtn, &ElaPushButton::clicked, this, &UrlPage::onCopyDecodedClicked);
    connect(copyParamBtn, &ElaPushButton::clicked, this, &UrlPage::onCopyParamClicked);

    // Initial run
    retranslate();
    onPresetClicked(m_samples->itemData(1).toString());
}

void UrlPage::onPresetClicked(const QString& sample) {
    m_inputEdit->setPlainText(sample);
    onRecursiveDecodeClicked();
}

void UrlPage::onRecursiveDecodeClicked() {
    const QString text = m_inputEdit->toPlainText();
    runAnalysis(text);
    m_depthLabel->setProperty("statusMode", QStringLiteral("recursive"));
    m_outputEdit->setPlainText(m_lastResult.decodedResult);
}

void UrlPage::onDecodeClicked() {
    const QString text = m_inputEdit->toPlainText();
    runAnalysis(text);
    const QString res = UrlCodec::decode(text);
    m_outputEdit->setPlainText(res);
    m_depthLabel->setProperty("statusMode", QStringLiteral("decode"));
    m_depthLabel->setText(tr("Standard 1-pass decode"));
}

void UrlPage::onEncodeClicked() {
    const QString text = m_inputEdit->toPlainText();
    runAnalysis(text);
    const QString res = UrlCodec::encode(text, true);
    m_outputEdit->setPlainText(res);
    m_depthLabel->setProperty("statusMode", QStringLiteral("encode"));
    m_depthLabel->setText(tr("Percent Encoded"));
}

void UrlPage::onClearClicked() {
    m_lastResult = {};
    m_inputEdit->clear();
    m_outputEdit->clear();
    m_depthLabel->setProperty("statusMode", QStringLiteral("empty"));
    m_depthLabel->setText(tr("Depth: 0"));
    m_utf8Label->setText("-");
    m_gbkLabel->setText("-");
    m_big5Label->setText("-");
    m_shiftJisLabel->setText("-");
    m_paramTable->setRowCount(0);
}

void UrlPage::runAnalysis(const QString& text) {
    m_lastResult = UrlCodec::analyze(text);

    m_depthLabel->setText(tr("Unescape Depth: %1 levels removed").arg(m_lastResult.unescapeDepth));

    m_utf8Label->setText(m_lastResult.utf8Decoded.isEmpty() ? "-" : m_lastResult.utf8Decoded);
    m_gbkLabel->setText(m_lastResult.gbkDecoded.isEmpty() ? "-" : m_lastResult.gbkDecoded);
    m_big5Label->setText(m_lastResult.big5Decoded.isEmpty() ? "-" : m_lastResult.big5Decoded);
    m_shiftJisLabel->setText(m_lastResult.shiftJisDecoded.isEmpty() ? "-" : m_lastResult.shiftJisDecoded);

    // Populate Query params
    m_paramTable->setRowCount(0);
    for (const auto& qp : m_lastResult.queryParams) {
        const int row = m_paramTable->rowCount();
        m_paramTable->insertRow(row);
        m_paramTable->setItem(row, 0, new QTableWidgetItem(qp.key));
        m_paramTable->setItem(row, 1, new QTableWidgetItem(qp.value));
    }
}

void UrlPage::onCopyDecodedClicked() {
    const QString text = m_outputEdit->toPlainText();
    if (!text.isEmpty()) {
        QApplication::clipboard()->setText(text);
    }
}

void UrlPage::onCopyParamClicked() {
    QJsonObject obj;
    for (const auto& qp : m_lastResult.queryParams) {
        if (!obj.contains(qp.key)) {
            obj.insert(qp.key, qp.value);
        } else {
            const QJsonValue existing = obj.value(qp.key);
            QJsonArray arr = existing.isArray() ? existing.toArray() : QJsonArray{existing};
            arr.append(qp.value);
            obj.insert(qp.key, arr);
        }
    }
    const QString json = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    QApplication::clipboard()->setText(json);
}

void UrlPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    ToolPage::changeEvent(event);
}

void UrlPage::retranslate() {
    m_title->setText(tr("URL Codec"));
    m_hint->setText(tr("Encode, decode, or unwrap nested escapes. Inspect text encodings and query parameters."));
    if (auto* l = findChild<QLabel*>("urlInputHeader")) {
        l->setText(tr("Input URL or Percent-Encoded String:"));
    }
    m_inputEdit->setPlaceholderText(tr("Paste URL or encoded text here (e.g. %25E4%25BD%25A0 or %C4%E3%BA%C3)..."));
    m_decodeBtn->setText(tr("Decode"));
    m_recursiveBtn->setText(tr("Decode all layers"));
    m_encodeBtn->setText(tr("Encode"));
    m_clearBtn->setText(tr("Clear"));
    if (auto* l = findChild<QLabel*>("urlOutTitle")) {
        l->setText(tr("Result"));
    }
    m_copyDecodedBtn->setText(tr("Copy Output"));
    const QString statusMode = m_depthLabel->property("statusMode").toString();
    if (statusMode == QLatin1String("decode")) {
        m_depthLabel->setText(tr("Standard 1-pass decode"));
    } else if (statusMode == QLatin1String("encode")) {
        m_depthLabel->setText(tr("Percent Encoded"));
    } else if (statusMode == QLatin1String("recursive")) {
        m_depthLabel->setText(tr("Unescape Depth: %1 levels removed").arg(m_lastResult.unescapeDepth));
    } else {
        m_depthLabel->setText(tr("Depth: 0"));
    }
    if (auto* l = findChild<QLabel*>("urlCsTitle")) {
        l->setText(tr("Text encodings"));
    }
    if (auto* l = findChild<QLabel*>("urlUtf8Title")) {
        l->setText(tr("UTF-8:"));
    }
    if (auto* l = findChild<QLabel*>("urlGbkTitle")) {
        l->setText(tr("GBK / GB18030:"));
    }
    if (auto* l = findChild<QLabel*>("urlBig5Title")) {
        l->setText(tr("Big5:"));
    }
    if (auto* l = findChild<QLabel*>("urlSjisTitle")) {
        l->setText(tr("Shift-JIS:"));
    }
    if (auto* l = findChild<QLabel*>("urlParamTitle")) {
        l->setText(tr("Query parameters"));
    }
    if (auto* btn = findChild<ElaPushButton*>("urlCopyParamBtn")) {
        btn->setText(tr("Copy Parameters (JSON)"));
    }
    m_paramTable->setHorizontalHeaderLabels({tr("Key"), tr("Value")});
    m_samples->setItemText(0, tr("Samples…"));
    m_samples->setAccessibleName(tr("Samples…"));
    m_samples->setItemText(1, tr("Double Encoded (%25E4...)"));
    m_samples->setItemText(2, tr("GBK Encoded (%C4%E3...)"));
    m_samples->setItemText(3, tr("Full URL with Query"));
}

} // namespace urlcodec
