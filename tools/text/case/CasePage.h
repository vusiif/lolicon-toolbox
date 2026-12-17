#pragma once
#include "tool/ToolPage.h"
#include "CaseTypes.h"
#include <QList>

class ElaPlainTextEdit;
class ElaPushButton;
class QGridLayout;
class QLabel;
class QTimer;

namespace case_converter {

struct FormatCard {
    CaseMode mode;
    const char* titleKey;
    QWidget* container = nullptr;
    QLabel* label = nullptr;
    ElaPlainTextEdit* edit = nullptr;
    ElaPushButton* copyBtn = nullptr;
};

class CasePage : public ToolPage {
    Q_OBJECT
public:
    explicit CasePage(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onInputChanged();
    void onConvertInPlace(CaseMode mode);
    void onClear();
    void onPaste();

private:
    void retranslateUi();
    void updatePreviews();
    void updatePreviewColumns(int width);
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
    QGridLayout* m_previewGrid = nullptr;
    int m_previewColumns = 0;
    QList<FormatCard> m_cards;
    QTimer* m_debounceTimer = nullptr;
};

} // namespace case_converter
