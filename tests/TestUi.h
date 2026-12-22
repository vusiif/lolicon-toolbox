#pragma once

#include <QDir>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QWidget>

namespace testui {
// Avoid polluting the working directory during CTest; opt in via TOOLBOX_UI_SHOT_DIR.
inline bool saveUiShot(QWidget* widget, const char* fileName)
{
    if (!widget) return false;
    const QPixmap shot = widget->grab();
    if (shot.isNull()) return false;
    const QString shotDir = qEnvironmentVariable("TOOLBOX_UI_SHOT_DIR");
    if (shotDir.isEmpty()) return true;
    QDir dir(shotDir);
    return dir.mkpath(QStringLiteral(".")) && shot.save(dir.filePath(QString::fromLatin1(fileName)));
}
}  // namespace testui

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
    void lossyVoteColours();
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
    void shellGeometryAndOverflowGate();
    void commandPaletteAndChromeI18nWorkflow();
    void windowWorkflow();
};
