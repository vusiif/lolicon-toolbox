#pragma once

#include <QObject>

class TestUi : public QObject {
    Q_OBJECT

private slots:
    void systemDefaults();
    void settingsPersistence();
    void groupedNavigation();
    void loadsOnlyVisiblePages();
    void homePageWorkflow();
    void compactToolPages_data();
    void compactToolPages();
    void timeCalendarDisplay_data();
    void timeCalendarDisplay();
    void mojibakeWorkflow();
    void aiWorkflow();
    void lossyRecoveryWorkflow();
    void modelListingWorkflow();
    void fileRecoveryWorkflow();
    void batchFileRecoveryWorkflow();
    void filenameRecoveryWorkflow();
    void zipArchiveRecoveryWorkflow();
    void clipboardSourceWorkflow();
    void diagnosticReportWorkflow();
    void textStyleWorkflow();
    void textStyleVariantAndLiveConvert();
    void textStyleRestoreAiWorkflow();
    void voiceDesignerWorkflow();
    void characterArtWorkflow();
    void themeAndNavigationWorkflow();
    void multiShellAndHomeViewsWorkflow();
    void windowWorkflow();
};
