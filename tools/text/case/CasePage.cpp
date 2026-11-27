#include "CasePage.h"
#include "CaseConverter.h"
#include "UiTheme.h"
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaScrollArea.h>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QClipboard>
#include <QGuiApplication>
#include <QEvent>
#include <QTimer>

namespace case_converter {

CasePage::CasePage(QWidget* parent) : ToolPage(parent)
{
    setObjectName("casePage");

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
    layout->setSpacing(14);

    m_title = ui::label({}, 18, ui::Tone::Primary, this);
    m_description = ui::label({}, 10, ui::Tone::Secondary, this);
    m_inputLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    m_statsLabel = ui::label({}, 9, ui::Tone::Secondary, this);
    m_previewSectionTitle = ui::label({}, 12, ui::Tone::Primary, this);

    layout->addWidget(m_title);
    layout->addWidget(m_description);
    layout->addSpacing(6);

    layout->addWidget(m_inputLabel);
    m_input = new ElaPlainTextEdit(this);
    m_input->setObjectName("caseInputText");
    m_input->setMinimumHeight(110);
    m_input->setFont(QFont("Consolas", 10));
    layout->addWidget(m_input);

    // Primary action button helper
    auto makeButton = [this](const char* name, bool primary) {
        auto* btn = new ElaPushButton(this);
        btn->setObjectName(name);
        btn->setMinimumWidth(90);
        btn->setCursor(Qt::PointingHandCursor);
        if (primary) {
            ui::primaryButton(btn);
        }
        return btn;
    };

    m_btnUpper = makeButton("btnUpper", true);
    m_btnLower = makeButton("btnLower", true);
    m_btnToggle = makeButton("btnToggle", true);

    m_btnTitle = makeButton("btnTitle", false);
    m_btnSentence = makeButton("btnSentence", false);
    m_btnPaste = makeButton("btnPaste", false);
    m_btnClear = makeButton("btnClear", false);

    auto* actionLayout = new QHBoxLayout;
    actionLayout->setSpacing(8);
    actionLayout->addWidget(m_btnUpper);
    actionLayout->addWidget(m_btnLower);
    actionLayout->addWidget(m_btnToggle);
    actionLayout->addWidget(m_btnTitle);
    actionLayout->addWidget(m_btnSentence);
    actionLayout->addStretch();
    actionLayout->addWidget(m_btnPaste);
    actionLayout->addWidget(m_btnClear);
    layout->addLayout(actionLayout);

    layout->addWidget(m_statsLabel);
    layout->addSpacing(8);

    layout->addWidget(m_previewSectionTitle);

    // Format cards grid layout
    auto* gridLayout = new QGridLayout;
    gridLayout->setSpacing(12);

    auto addCard = [this, gridLayout](int row, int col, CaseMode mode, const QString& titleKey) {
        FormatCard card;
        card.mode = mode;
        card.titleKey = titleKey;

        auto* cardContainer = new QWidget(this);
        auto* cardLayout = new QVBoxLayout(cardContainer);
        cardLayout->setContentsMargins(0, 0, 0, 0);
        cardLayout->setSpacing(4);

        card.label = ui::label(titleKey, 9, ui::Tone::Secondary, cardContainer);
        cardLayout->addWidget(card.label);

        auto* rowLayout = new QHBoxLayout;
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(6);

        card.edit = new ElaLineEdit(cardContainer);
        card.edit->setReadOnly(true);
        card.edit->setFont(QFont("Consolas", 10));
        rowLayout->addWidget(card.edit, 1);

        card.copyBtn = new ElaPushButton(cardContainer);
        card.copyBtn->setText(tr("复制"));
        card.copyBtn->setFixedWidth(64);
        card.copyBtn->setCursor(Qt::PointingHandCursor);

        connect(card.copyBtn, &ElaPushButton::clicked, this, [card]() {
            if (card.edit && !card.edit->text().isEmpty()) {
                QGuiApplication::clipboard()->setText(card.edit->text());
                card.copyBtn->setText(tr("已复制!"));
                QTimer::singleShot(1200, card.copyBtn, [btn = card.copyBtn]() {
                    if (btn) btn->setText(tr("复制"));
                });
            }
        });
        rowLayout->addWidget(card.copyBtn);
        cardLayout->addLayout(rowLayout);

        gridLayout->addWidget(cardContainer, row, col);
        m_cards.append(card);
    };

    // Row 0: 3 primary modes
    addCard(0, 0, CaseMode::Uppercase, "全部大写 (UPPERCASE)");
    addCard(0, 1, CaseMode::Lowercase, "全部小写 (lowercase)");
    addCard(0, 2, CaseMode::ToggleCase, "对应反转 (tOGGLE cASE)");

    // Row 1: Title and Sentence case
    addCard(1, 0, CaseMode::TitleCase, "词首大写 (Title Case)");
    addCard(1, 1, CaseMode::SentenceCase, "句首大写 (Sentence Case)");
    addCard(1, 2, CaseMode::ConstantCase, "常量大写 (CONSTANT_CASE)");

    // Row 2: Code Identifiers
    addCard(2, 0, CaseMode::CamelCase, "小驼峰 (camelCase)");
    addCard(2, 1, CaseMode::PascalCase, "大驼峰 (PascalCase)");
    addCard(2, 2, CaseMode::SnakeCase, "下划线 (snake_case)");

    // Row 3: Additional Naming
    addCard(3, 0, CaseMode::KebabCase, "中划线 (kebab-case)");
    addCard(3, 1, CaseMode::DotCase, "点号命名 (dot.case)");

    layout->addLayout(gridLayout);
    layout->addStretch();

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
    updateStats();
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
    m_title->setText(tr("大小写转换与代码命名转换"));
    m_description->setText(tr("提供全部大写、全部小写、对应反转三种核心切换，并支持词首大写、句首大写及多种代码命名风格（驼峰/下划线/中划线等）实时转换与一键复制。"));
    m_inputLabel->setText(tr("输入文本："));
    m_previewSectionTitle->setText(tr("格式实时预览与一键复制"));

    m_btnUpper->setText(tr("全部大写"));
    m_btnLower->setText(tr("全部小写"));
    m_btnToggle->setText(tr("对应反转"));
    m_btnTitle->setText(tr("词首大写"));
    m_btnSentence->setText(tr("句首大写"));
    m_btnPaste->setText(tr("粘贴"));
    m_btnClear->setText(tr("清空"));

    for (auto& card : m_cards) {
        if (card.label) {
            card.label->setText(tr(card.titleKey.toUtf8().constData()));
        }
    }
    updateStats();
}

void CasePage::onInputChanged()
{
    updatePreviews();
    updateStats();
}

void CasePage::onConvertInPlace(CaseMode mode)
{
    QString current = m_input->toPlainText();
    if (current.isEmpty()) return;

    QString converted = CaseConverter::convert(current, mode);
    m_input->setPlainText(converted);
}

void CasePage::onPaste()
{
    QString text = QGuiApplication::clipboard()->text();
    if (!text.isEmpty()) {
        m_input->setPlainText(text);
    }
}

void CasePage::onClear()
{
    m_input->clear();
}

void CasePage::updatePreviews()
{
    QString text = m_input->toPlainText();
    for (auto& card : m_cards) {
        if (card.edit) {
            if (text.isEmpty()) {
                card.edit->clear();
            } else {
                card.edit->setText(CaseConverter::convert(text, card.mode));
            }
        }
    }
}

void CasePage::updateStats()
{
    QString text = m_input ? m_input->toPlainText() : QString();
    CaseStats stats = CaseConverter::analyze(text);

    m_statsLabel->setText(tr("字符数: %1 | 无空格: %2 | 单词数: %3 | 大写字母: %4 | 小写字母: %5 | 数字: %6 | 行数: %7")
        .arg(stats.charCount)
        .arg(stats.charWithoutSpaces)
        .arg(stats.wordCount)
        .arg(stats.uppercaseCount)
        .arg(stats.lowercaseCount)
        .arg(stats.digitCount)
        .arg(stats.lineCount));
}

} // namespace case_converter
