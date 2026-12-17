#include "CasePage.h"
#include "CaseConverter.h"
#include "UiTheme.h"
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QClipboard>
#include <QGuiApplication>
#include <QEvent>
#include <QFrame>
#include <QResizeEvent>
#include <QTimer>

namespace case_converter {

CasePage::CasePage(QWidget* parent) : ToolPage(parent)
{
    setObjectName("casePage");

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
    m_inputLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    m_statsLabel = ui::label({}, 9, ui::Tone::Secondary, this);
    m_previewSectionTitle = ui::label({}, 12, ui::Tone::Primary, this);

    layout->addWidget(m_title);
    layout->addWidget(m_description);
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputLayout = new QVBoxLayout(inputCard);
    inputLayout->setContentsMargins(14, 12, 14, 12);
    inputLayout->setSpacing(8);
    layout->addWidget(inputCard);

    m_input = new ElaPlainTextEdit(inputCard);
    m_input->setObjectName("caseInputText");
    m_input->setMinimumHeight(88);
    m_input->setMaximumHeight(148);
    m_input->setFont(QFont("Consolas", 10));
    auto makeButton = [inputCard](const char* name) {
        auto* btn = new ElaPushButton(inputCard);
        btn->setObjectName(name);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    m_btnUpper = makeButton("btnUpper");
    m_btnLower = makeButton("btnLower");
    m_btnToggle = makeButton("btnToggle");
    m_btnTitle = makeButton("btnTitle");
    m_btnSentence = makeButton("btnSentence");
    m_btnPaste = makeButton("btnPaste");
    m_btnClear = makeButton("btnClear");

    auto* inputHeader = new QHBoxLayout;
    inputHeader->addWidget(m_inputLabel, 1);
    inputHeader->addWidget(m_btnPaste);
    inputHeader->addWidget(m_btnClear);
    inputLayout->addLayout(inputHeader);
    inputLayout->addWidget(m_input);

    auto* actionLayout = new ElaFlowLayout(0, 8, 6);
    actionLayout->setIsAnimation(false);
    for (auto* button : {m_btnUpper, m_btnLower, m_btnToggle, m_btnTitle, m_btnSentence})
        actionLayout->addWidget(button);
    inputLayout->addLayout(actionLayout);

    layout->addWidget(m_statsLabel);
    layout->addWidget(m_previewSectionTitle);

    // Format cards grid layout
    m_previewGrid = new QGridLayout;
    m_previewGrid->setObjectName("casePreviewGrid");
    m_previewGrid->setSpacing(10);

    auto addCard = [this, content](CaseMode mode, const char* titleKey) {
        FormatCard card{.mode = mode, .titleKey = titleKey};
        auto* cardContainer = new QFrame(content);
        card.container = cardContainer;
        ui::styleCard(cardContainer);
        auto* cardLayout = new QVBoxLayout(cardContainer);
        cardLayout->setContentsMargins(12, 8, 12, 10);
        cardLayout->setSpacing(6);

        card.label = ui::label({}, 10, ui::Tone::Primary, cardContainer);
        card.edit = new ElaPlainTextEdit(cardContainer);
        card.edit->setObjectName(QStringLiteral("casePreview%1").arg(m_cards.size()));
        card.edit->setReadOnly(true);
        card.edit->setFont(QFont("Consolas", 10));
        card.edit->setMinimumHeight(62);
        card.edit->setMaximumHeight(86);
        card.edit->setTabChangesFocus(true);

        card.copyBtn = new ElaPushButton(cardContainer);
        card.copyBtn->setCursor(Qt::PointingHandCursor);

        connect(card.copyBtn, &ElaPushButton::clicked, this, [edit = card.edit, button = card.copyBtn] {
            QGuiApplication::clipboard()->setText(edit->toPlainText());
            button->setText(tr("Copied"));
            QTimer::singleShot(1200, button, [button] { button->setText(tr("Copy")); });
        });
        auto* header = new QHBoxLayout;
        header->addWidget(card.label, 1);
        header->addWidget(card.copyBtn);
        cardLayout->addLayout(header);
        cardLayout->addWidget(card.edit);

        m_cards.append(card);
    };

    addCard(CaseMode::Uppercase, QT_TRANSLATE_NOOP("case_converter::CasePage", "Uppercase"));
    addCard(CaseMode::Lowercase, QT_TRANSLATE_NOOP("case_converter::CasePage", "Lowercase"));
    addCard(CaseMode::ToggleCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "Toggle case"));
    addCard(CaseMode::TitleCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "Title case"));
    addCard(CaseMode::SentenceCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "Sentence case"));
    addCard(CaseMode::ConstantCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "CONSTANT_CASE"));
    addCard(CaseMode::CamelCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "camelCase"));
    addCard(CaseMode::PascalCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "PascalCase"));
    addCard(CaseMode::SnakeCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "snake_case"));
    addCard(CaseMode::KebabCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "kebab-case"));
    addCard(CaseMode::DotCase, QT_TRANSLATE_NOOP("case_converter::CasePage", "dot.case"));

    layout->addLayout(m_previewGrid);
    updatePreviewColumns(width());
    layout->addStretch();

    m_debounceTimer = new QTimer(this);
    m_debounceTimer->setSingleShot(true);
    m_debounceTimer->setInterval(80);
    connect(m_debounceTimer, &QTimer::timeout, this, [this] {
        updatePreviews();
        updateStats();
    });

    // Signal connections
    connect(m_input, &ElaPlainTextEdit::textChanged, this, &CasePage::onInputChanged);

    connect(m_btnUpper, &ElaPushButton::clicked, this, [this]() { onConvertInPlace(CaseMode::Uppercase); });
    connect(m_btnLower, &ElaPushButton::clicked, this, [this]() { onConvertInPlace(CaseMode::Lowercase); });
    connect(m_btnToggle, &ElaPushButton::clicked, this, [this]() { onConvertInPlace(CaseMode::ToggleCase); });
    connect(m_btnTitle, &ElaPushButton::clicked, this, [this]() { onConvertInPlace(CaseMode::TitleCase); });
    connect(m_btnSentence, &ElaPushButton::clicked, this, [this]() { onConvertInPlace(CaseMode::SentenceCase); });

    connect(m_btnPaste, &ElaPushButton::clicked, this, &CasePage::onPaste);
    connect(m_btnClear, &ElaPushButton::clicked, this, &CasePage::onClear);

    retranslateUi();
    updatePreviews();
}

void CasePage::resizeEvent(QResizeEvent* event)
{
    ToolPage::resizeEvent(event);
    updatePreviewColumns(event->size().width());
}

void CasePage::updatePreviewColumns(int width)
{
    const int columns = width >= 900 ? 3 : width >= 580 ? 2 : 1;
    if (!m_previewGrid || m_previewColumns == columns) return;
    for (int column = 0; column < m_previewColumns; ++column) m_previewGrid->setColumnStretch(column, 0);
    m_previewColumns = columns;
    for (int index = 0; index < m_cards.size(); ++index) {
        auto* card = m_cards[index].container;
        m_previewGrid->removeWidget(card);
        m_previewGrid->addWidget(card, index / columns, index % columns);
    }
    for (int column = 0; column < columns; ++column) m_previewGrid->setColumnStretch(column, 1);
}

void CasePage::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ToolPage::changeEvent(event);
}

void CasePage::retranslateUi()
{
    m_title->setText(tr("Case Converter"));
    m_description->setText(tr("Change letter case or copy a code naming style."));
    m_inputLabel->setText(tr("Input"));
    m_previewSectionTitle->setText(tr("Previews"));

    m_btnUpper->setText(tr("Uppercase"));
    m_btnLower->setText(tr("Lowercase"));
    m_btnToggle->setText(tr("Toggle case"));
    m_btnTitle->setText(tr("Title case"));
    m_btnSentence->setText(tr("Sentence case"));
    m_btnPaste->setText(tr("Paste"));
    m_btnClear->setText(tr("Clear"));

    for (auto& card : m_cards) {
        const QString name = tr(card.titleKey);
        card.label->setText(name);
        card.edit->setAccessibleName(name);
        card.copyBtn->setText(tr("Copy"));
        card.copyBtn->setAccessibleName(tr("Copy %1").arg(name));
    }
    updateStats();
}

void CasePage::onInputChanged()
{
    if (m_input && m_input->hasFocus()) {
        m_debounceTimer->start();
    } else {
        m_debounceTimer->stop();
        updatePreviews();
        updateStats();
    }
}

void CasePage::onConvertInPlace(CaseMode mode)
{
    QString current = m_input->toPlainText();
    if (current.isEmpty()) return;

    QString converted = CaseConverter::convert(current, mode);
    m_input->setPlainText(converted);
    if (m_debounceTimer->isActive()) {
        m_debounceTimer->stop();
        updatePreviews();
        updateStats();
    }
}

void CasePage::onPaste()
{
    QString text = QGuiApplication::clipboard()->text();
    if (!text.isEmpty()) {
        m_input->setPlainText(text);
        if (m_debounceTimer->isActive()) {
            m_debounceTimer->stop();
            updatePreviews();
            updateStats();
        }
    }
}

void CasePage::onClear()
{
    m_input->clear();
    if (m_debounceTimer->isActive()) {
        m_debounceTimer->stop();
        updatePreviews();
        updateStats();
    }
}

void CasePage::updatePreviews()
{
    const QString text = m_input->toPlainText();
    for (auto& card : m_cards) {
        const auto result = text.isEmpty() ? QString() : CaseConverter::convert(text, card.mode);
        card.edit->setPlainText(result);
        card.copyBtn->setEnabled(!result.isEmpty());
    }
}

void CasePage::updateStats()
{
    QString text = m_input ? m_input->toPlainText() : QString();
    CaseStats stats = CaseConverter::analyze(text);

    m_statsLabel->setText(tr("Characters %1 · Without spaces %2 · Words %3 · Upper %4 · Lower %5 · Digits %6 · Lines %7")
        .arg(stats.charCount)
        .arg(stats.charWithoutSpaces)
        .arg(stats.wordCount)
        .arg(stats.uppercaseCount)
        .arg(stats.lowercaseCount)
        .arg(stats.digitCount)
        .arg(stats.lineCount));
}

} // namespace case_converter
