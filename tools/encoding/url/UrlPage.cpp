#include "UrlPage.h"
#include "UrlCodec.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>

namespace urlcodec {

UrlPage::UrlPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("urlPage");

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
    m_title = ui::label(tr("URL Percent-Encoding & Malformed Escape Repair"), 18, ui::Tone::Primary, content);
    m_hint = ui::label(tr("Decode/Encode URLs, eliminate double or nested %25 escapes, recover GBK/UTF-8 percent-encoded text, and parse query parameters."),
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
    inputCardLayout->addWidget(inputHeader);

    m_inputEdit = new ElaPlainTextEdit(inputCard);
    m_inputEdit->setFont(QFont("Consolas", 10));
    m_inputEdit->setMinimumHeight(80);
    m_inputEdit->setMaximumHeight(120);
    m_inputEdit->setPlaceholderText(tr("Paste URL or encoded text here (e.g. %25E4%25BD%25A0 or %C4%E3%BA%C3)..."));
    inputCardLayout->addWidget(m_inputEdit);

    // Actions Row
    auto* actionsRow = new QHBoxLayout;
    actionsRow->setSpacing(10);

    m_decodeBtn = new ElaPushButton(tr("🔓 Standard Decode"), inputCard);
    m_recursiveBtn = new ElaPushButton(tr("⚡ Deep Unescape (Auto Fix %25)"), inputCard);
    ui::primaryButton(m_recursiveBtn);

    m_encodeBtn = new ElaPushButton(tr("🔒 Encode"), inputCard);
    m_clearBtn = new ElaPushButton(tr("Clear"), inputCard);

    actionsRow->addWidget(m_recursiveBtn);
    actionsRow->addWidget(m_decodeBtn);
    actionsRow->addWidget(m_encodeBtn);
    actionsRow->addWidget(m_clearBtn);
    actionsRow->addStretch();
    inputCardLayout->addLayout(actionsRow);

    // Presets Row
    auto* presetRow = new QHBoxLayout;
    presetRow->setSpacing(8);

    auto* pLabel = ui::label(tr("Samples:"), 9, ui::Tone::Secondary, inputCard);
    presetRow->addWidget(pLabel);

    m_preset1Btn = new ElaPushButton(tr("Double Encoded (%25E4...)"), inputCard);
    m_preset2Btn = new ElaPushButton(tr("GBK Encoded (%C4%E3...)"), inputCard);
    m_preset3Btn = new ElaPushButton(tr("Full URL with Query"), inputCard);

    for (auto* btn : {m_preset1Btn, m_preset2Btn, m_preset3Btn}) {
        presetRow->addWidget(btn);
    }
    presetRow->addStretch();
    inputCardLayout->addLayout(presetRow);

    contentLayout->addWidget(inputCard);

    // Output Result Card
    auto* outputCard = new QFrame(content);
    ui::styleCard(outputCard);
    auto* outputCardLayout = new QVBoxLayout(outputCard);
    outputCardLayout->setContentsMargins(16, 14, 16, 14);
    outputCardLayout->setSpacing(10);

    auto* outHeaderRow = new QHBoxLayout;
    auto* outTitle = ui::label(tr("Decoded / Processed Output:"), 11, ui::Tone::Primary, outputCard);
    m_depthLabel = ui::label(tr("Depth: 0"), 9, ui::Tone::Secondary, outputCard);
    m_copyDecodedBtn = new ElaPushButton(tr("Copy Output"), outputCard);

    outHeaderRow->addWidget(outTitle);
    outHeaderRow->addSpacing(12);
    outHeaderRow->addWidget(m_depthLabel);
    outHeaderRow->addStretch();
    outHeaderRow->addWidget(m_copyDecodedBtn);
    outputCardLayout->addLayout(outHeaderRow);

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

    auto* csTitle = ui::label(tr("Charset Mismatch Recovery Candidates (字符集还原比对):"), 11, ui::Tone::Primary, charsetCard);
    charsetCardLayout->addWidget(csTitle);

    auto* csGrid = new QGridLayout;
    csGrid->setHorizontalSpacing(14);
    csGrid->setVerticalSpacing(8);

    auto* utf8Title = ui::label(tr("UTF-8:"), 10, ui::Tone::Secondary, charsetCard);
    m_utf8Label = new QLabel("-", charsetCard);
    m_utf8Label->setFont(QFont("Consolas", 10));
    m_utf8Label->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* gbkTitle = ui::label(tr("GBK / GB18030:"), 10, ui::Tone::Secondary, charsetCard);
    m_gbkLabel = new QLabel("-", charsetCard);
    m_gbkLabel->setFont(QFont("Consolas", 10));
    m_gbkLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* big5Title = ui::label(tr("Big5 (繁体):"), 10, ui::Tone::Secondary, charsetCard);
    m_big5Label = new QLabel("-", charsetCard);
    m_big5Label->setFont(QFont("Consolas", 10));
    m_big5Label->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* sjisTitle = ui::label(tr("Shift-JIS (日文):"), 10, ui::Tone::Secondary, charsetCard);
    m_shiftJisLabel = new QLabel("-", charsetCard);
    m_shiftJisLabel->setFont(QFont("Consolas", 10));
    m_shiftJisLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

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

    auto* paramHeaderRow = new QHBoxLayout;
    auto* paramTitle = ui::label(tr("URL Query Parameters Breakdown (参数表格):"), 11, ui::Tone::Primary, paramCard);
    auto* copyParamBtn = new ElaPushButton(tr("Copy Parameters (JSON)"), paramCard);

    paramHeaderRow->addWidget(paramTitle);
    paramHeaderRow->addStretch();
    paramHeaderRow->addWidget(copyParamBtn);
    paramCardLayout->addLayout(paramHeaderRow);

    m_paramTable = new QTableWidget(paramCard);
    ui::styleTableWidget(m_paramTable);
    m_paramTable->setColumnCount(2);
    m_paramTable->setHorizontalHeaderLabels({tr("Key (键)"), tr("Value (值)")});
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

    connect(m_preset1Btn, &ElaPushButton::clicked, this, [this] {
        onPresetClicked("https://example.com/search?q=%25E4%25BD%25A0%25E5%25A5%25BD%2520%25E4%25B8%2596%25E7%2595%258C");
    });
    connect(m_preset2Btn, &ElaPushButton::clicked, this, [this] {
        onPresetClicked("%C4%E3%BA%C3%CA%C0%BD%E7"); // "你好世界" in GBK
    });
    connect(m_preset3Btn, &ElaPushButton::clicked, this, [this] {
        onPresetClicked("https://api.site.com/v1/user?id=1024&name=%E6%9D%8E%E9%9B%B7&token=xyz998&action=%252Fhome");
    });

    connect(m_copyDecodedBtn, &ElaPushButton::clicked, this, &UrlPage::onCopyDecodedClicked);
    connect(copyParamBtn, &ElaPushButton::clicked, this, &UrlPage::onCopyParamClicked);

    // Initial run
    onPresetClicked("https://example.com/search?q=%25E4%25BD%25A0%25E5%25A5%25BD%2520%25E4%25B8%2596%25E7%2595%258C");
}

void UrlPage::onPresetClicked(const QString& sample) {
    m_inputEdit->setPlainText(sample);
    onRecursiveDecodeClicked();
}

void UrlPage::onRecursiveDecodeClicked() {
    const QString text = m_inputEdit->toPlainText();
    runAnalysis(text);
    m_outputEdit->setPlainText(m_lastResult.decodedResult);
}

void UrlPage::onDecodeClicked() {
    const QString text = m_inputEdit->toPlainText();
    const QString res = UrlCodec::decode(text);
    m_outputEdit->setPlainText(res);
    m_depthLabel->setText(tr("Standard 1-pass decode"));
}

void UrlPage::onEncodeClicked() {
    const QString text = m_inputEdit->toPlainText();
    const QString res = UrlCodec::encode(text, true);
    m_outputEdit->setPlainText(res);
    m_depthLabel->setText(tr("Percent Encoded"));
}

void UrlPage::onClearClicked() {
    m_inputEdit->clear();
    m_outputEdit->clear();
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
    QStringList jsonPairs;
    for (const auto& qp : m_lastResult.queryParams) {
        jsonPairs << QString("  \"%1\": \"%2\"").arg(qp.key, qp.value);
    }
    const QString json = QString("{\n%1\n}").arg(jsonPairs.join(",\n"));
    QApplication::clipboard()->setText(json);
}

void UrlPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    ToolPage::changeEvent(event);
}

void UrlPage::retranslate() {
    m_title->setText(tr("URL Percent-Encoding & Malformed Escape Repair"));
    m_hint->setText(tr("Decode/Encode URLs, eliminate double or nested %25 escapes, recover GBK/UTF-8 percent-encoded text, and parse query parameters."));
    m_decodeBtn->setText(tr("🔓 Standard Decode"));
    m_recursiveBtn->setText(tr("⚡ Deep Unescape (Auto Fix %25)"));
    m_encodeBtn->setText(tr("🔒 Encode"));
    m_clearBtn->setText(tr("Clear"));
    m_copyDecodedBtn->setText(tr("Copy Output"));
    m_preset1Btn->setText(tr("Double Encoded (%25E4...)"));
    m_preset2Btn->setText(tr("GBK Encoded (%C4%E3...)"));
    m_preset3Btn->setText(tr("Full URL with Query"));
}

} // namespace urlcodec
