#pragma once
#include "tool/ToolPage.h"
#include "CaseTypes.h"
#include <QList>

class ElaPlainTextEdit;
class ElaPushButton;
class ElaLineEdit;
class QLabel;

namespace case_converter {

struct FormatCard {
    CaseMode mode;
    QString titleKey;
    QLabel* label = nullptr;
    ElaLineEdit* edit = nullptr;
    ElaPushButton* copyBtn = nullptr;
};

class CasePage : public ToolPage {
    Q_OBJECT
public:
    explicit CasePage(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onInputChanged();
    void onConvertInPlace(CaseMode mode);
    void onClear();
    void onPaste();

private:
    void retranslateUi();
    void updatePreviews();
    void updateStats();

    QLabel* m_title = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_inputLabel = nullptr;
    QLabel* m_statsLabel = nullptr;
    QLabel* m_previewSectionTitle = nullptr;

    ElaPlainTextEdit* m_input = nullptr;

    // Quick primary action buttons
    ElaPushButton* m_btnUpper = nullptr;
    ElaPushButton* m_btnLower = nullptr;
    ElaPushButton* m_btnToggle = nullptr;

    // Secondary action buttons
    ElaPushButton* m_btnTitle = nullptr;
    ElaPushButton* m_btnSentence = nullptr;
    ElaPushButton* m_btnClear = nullptr;
    ElaPushButton* m_btnPaste = nullptr;

    // Preview cards
    QList<FormatCard> m_cards;
};

} // namespace case_converter
