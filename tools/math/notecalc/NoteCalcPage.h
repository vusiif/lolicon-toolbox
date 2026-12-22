#pragma once

#include "NoteCalcTypes.h"
#include "tool/ToolPage.h"

class AppSettings;
class ElaComboBox;
class ElaPushButton;
class QFrame;
class QLabel;
class QListWidget;
class QMenu;
class QResizeEvent;
class QTimer;

namespace notecalc {

class ExchangeRateFetcher;
class NoteCalcEditor;

class NoteCalcPage : public ToolPage {
    Q_OBJECT

public:
    explicit NoteCalcPage(QWidget* parent = nullptr, AppSettings* settings = nullptr);
    ~NoteCalcPage() override;

    void onDeactivated() override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void retranslate() override;

private:
    void buildUi();
    void applyTheme();
    void updateResponsiveLayout();
    void loadState();
    void scheduleSave();
    void flushSave();

    void refreshPadSelectors();
    void selectPadById(const QString& id);
    PadDocument* activePad();
    const PadDocument* activePad() const;

    void evaluateCurrentPad();
    void updateSummaryBar();
    void showStatusFeedback(const QString& message);

    void createNewPad(const QString& title = {}, const QString& content = {});
    void renameCurrentPad();
    void togglePinCurrentPad();
    void deleteCurrentPad();
    void insertTemplate(int index);
    void exportMarkdownComments();
    void exportMarkdownTable();
    void exportPlainText();
    void saveMarkdownFile();
    void refreshLiveRates();

    AppSettings* m_settings = nullptr;
    QString m_storePath;
    QString m_ratesCachePath;
    NotebookState m_state;
    ExchangeRateCache m_rateCache;
    ExchangeRateFetcher* m_rateFetcher = nullptr;
    DocumentResult m_lastResult;
    DocumentSummary m_activeSummary;
    bool m_dirty = false;
    bool m_updatingUi = false;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_hintLabel = nullptr;

    QFrame* m_toolbarCard = nullptr;
    ElaComboBox* m_padCombo = nullptr;
    ElaPushButton* m_newPadBtn = nullptr;
    ElaPushButton* m_renamePadBtn = nullptr;
    ElaPushButton* m_pinPadBtn = nullptr;
    ElaPushButton* m_deletePadBtn = nullptr;
    ElaPushButton* m_templateBtn = nullptr;
    QMenu* m_templateMenu = nullptr;
    ElaPushButton* m_percentModeBtn = nullptr;
    ElaComboBox* m_precisionCombo = nullptr;
    ElaPushButton* m_thousandsBtn = nullptr;
    ElaPushButton* m_refreshRatesBtn = nullptr;
    ElaPushButton* m_exportBtn = nullptr;
    QMenu* m_exportMenu = nullptr;
    QAction* m_exportMdCommentsAct = nullptr;
    QAction* m_exportMdTableAct = nullptr;
    QAction* m_exportPlainAct = nullptr;
    QAction* m_exportSaveFileAct = nullptr;

    QFrame* m_sidebarCard = nullptr;
    QLabel* m_sidebarTitle = nullptr;
    QListWidget* m_padList = nullptr;

    NoteCalcEditor* m_editor = nullptr;

    QFrame* m_summaryCard = nullptr;
    ElaPushButton* m_sumBtn = nullptr;
    ElaPushButton* m_avgBtn = nullptr;
    QLabel* m_countLabel = nullptr;
    QLabel* m_statusLabel = nullptr;

    QTimer* m_saveTimer = nullptr;
    QTimer* m_statusResetTimer = nullptr;
    QString m_transientStatus;
};

} // namespace notecalc
