#pragma once
#include "tool/ToolPage.h"
#include "DelimiterTypes.h"
#include <QList>

class ElaPlainTextEdit;
class ElaPushButton;
class ElaCheckBox;
class QLabel;
class QScrollArea;
class QTableWidget;
class QTabWidget;

namespace delimiter_tool {

class DelimiterPage : public ToolPage {
    Q_OBJECT
public:
    explicit DelimiterPage(QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onAnalyze();
    void onAutoClose();
    void onLoadSample();
    void onCopyText();
    void onClearText();
    void onIssueSelected();

private:
    void retranslateUi();
    void refreshThemeColors();

    QLabel* m_title = nullptr;
    QLabel* m_description = nullptr;
    QLabel* m_statusBanner = nullptr;
    QScrollArea* m_scroll = nullptr;

    ElaCheckBox* m_chkCodeBrackets = nullptr;
    ElaCheckBox* m_chkAngleBrackets = nullptr;
    ElaCheckBox* m_chkQuotes = nullptr;
    ElaCheckBox* m_chkChinese = nullptr;
    ElaCheckBox* m_chkIgnoreEscaped = nullptr;

    ElaPushButton* m_autoCloseBtn = nullptr;
    ElaPushButton* m_loadSampleBtn = nullptr;
    ElaPushButton* m_copyBtn = nullptr;
    ElaPushButton* m_clearBtn = nullptr;

    ElaPlainTextEdit* m_editor = nullptr;

    QTabWidget* m_tabWidget = nullptr;
    QTableWidget* m_issuesTable = nullptr;
    QTableWidget* m_statsTable = nullptr;

    DelimiterCheckResult m_lastResult;
    int m_sampleIdx = 0;
};

} // namespace delimiter_tool
