#pragma once

#include "theme/ThemeManifest.h"
#include "tool/ToolPage.h"

#include <QList>
#include <QString>

class AppSettings;
class ElaComboBox;
class ElaLineEdit;
class ElaPushButton;
class ElaScrollArea;
class QColor;
class QGridLayout;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QSpinBox;
class QStackedWidget;
class QTimer;
class QToolButton;

namespace theme {
class ThemeManager;
}

namespace ui {
class ThemePreviewWidget;
}

namespace theme_studio {

class ThemeStudioPage : public ToolPage {
    Q_OBJECT

public:
    explicit ThemeStudioPage(QWidget* parent = nullptr,
                             theme::ThemeManager* themeManager = nullptr,
                             AppSettings* settings = nullptr);
    ~ThemeStudioPage() override;

    theme::ThemeManifest currentDraft() const { return m_draft; }
    void loadDraft(const theme::ThemeManifest& manifest);
    bool saveCurrentTheme(QString* error = nullptr);
    bool exportCurrentThemeToPath(const QString& destinationPath, QString* error = nullptr);
    void applyContrastFix();
    bool isTryOnActive() const { return m_tryOnActive; }

protected:
    void hideEvent(QHideEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct TokenRow {
        QString key;
        const char* labelSource = nullptr;
        QLabel* label = nullptr;
        QToolButton* swatch = nullptr;
        ElaLineEdit* hexEdit = nullptr;
        QWidget* cellWidget = nullptr;
    };

    QWidget* buildIdentityTab();
    QWidget* buildColorsTab();
    QWidget* buildQssTab();

    void populateTemplateCombo();
    void loadTemplateById(const QString& templateId);
    void selectTab(int index);
    void applyStudioTabStyles();
    void updateResponsiveGrids(int viewportWidth);
    void syncUiFromDraft();
    void syncTokenEditorsFromDraft();
    void syncAccentListFromDraft();
    void scheduleAuditRefresh();
    void updatePreviewsAndAudits();
    void updateTryOnPreview();
    void stopTryOnPreview();
    void refreshSwatches();
    void setTokenColor(const QString& key, const QColor& color);
    void retranslate();
    void setStatus(const QString& text, bool isError = false, bool isSuccess = false);

    theme::ThemeManager* m_themeManager = nullptr;
    AppSettings* m_settings = nullptr;
    theme::ThemeManifest m_draft;
    bool m_editingDarkPalette = false;
    bool m_tryOnActive = false;
    bool m_syncing = false;
    bool m_singleColumnLayout = false;
    int m_currentTab = 0;

    ElaScrollArea* m_scroll = nullptr;
    QTimer* m_refreshTimer = nullptr;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    ElaComboBox* m_templateCombo = nullptr;
    ElaPushButton* m_loadTemplateBtn = nullptr;
    ElaPushButton* m_tryOnBtn = nullptr;
    ElaPushButton* m_saveBtn = nullptr;
    ElaPushButton* m_exportBtn = nullptr;
    QLabel* m_statusLabel = nullptr;

    QGridLayout* m_previewGrid = nullptr;
    ui::ThemePreviewWidget* m_previewLight = nullptr;
    ui::ThemePreviewWidget* m_previewDark = nullptr;
    QLabel* m_contrastTitle = nullptr;
    QLabel* m_contrastSummary = nullptr;
    ElaPushButton* m_fixContrastBtn = nullptr;

    ElaPushButton* m_tabIdentityBtn = nullptr;
    ElaPushButton* m_tabColorsBtn = nullptr;
    ElaPushButton* m_tabQssBtn = nullptr;
    QStackedWidget* m_tabs = nullptr;

    // Tab 1: Identity & Layout
    QLabel* m_idLabel = nullptr;
    ElaLineEdit* m_idEdit = nullptr;
    QLabel* m_nameEnLabel = nullptr;
    ElaLineEdit* m_nameEnEdit = nullptr;
    QLabel* m_nameZhCnLabel = nullptr;
    ElaLineEdit* m_nameZhCnEdit = nullptr;
    QLabel* m_nameZhTwLabel = nullptr;
    ElaLineEdit* m_nameZhTwEdit = nullptr;
    QLabel* m_descEnLabel = nullptr;
    ElaLineEdit* m_descEnEdit = nullptr;
    QLabel* m_authorLabel = nullptr;
    ElaLineEdit* m_authorEdit = nullptr;
    QLabel* m_versionLabel = nullptr;
    ElaLineEdit* m_versionEdit = nullptr;

    QLabel* m_shellLabel = nullptr;
    ElaComboBox* m_shellCombo = nullptr;
    QLabel* m_homeLayoutLabel = nullptr;
    ElaComboBox* m_homeLayoutCombo = nullptr;
    QLabel* m_sidebarWidthLabel = nullptr;
    QSpinBox* m_sidebarWidthSpin = nullptr;
    QLabel* m_densityLabel = nullptr;
    ElaComboBox* m_densityCombo = nullptr;
    QLabel* m_typographyLabel = nullptr;
    ElaComboBox* m_typographyCombo = nullptr;
    QLabel* m_buttonStyleLabel = nullptr;
    ElaComboBox* m_buttonStyleCombo = nullptr;
    QLabel* m_radiusSmLabel = nullptr;
    QSpinBox* m_radiusSmSpin = nullptr;
    QLabel* m_radiusMdLabel = nullptr;
    QSpinBox* m_radiusMdSpin = nullptr;
    QLabel* m_radiusLgLabel = nullptr;
    QSpinBox* m_radiusLgSpin = nullptr;
    QLabel* m_borderWidthLabel = nullptr;
    QSpinBox* m_borderWidthSpin = nullptr;

    // Tab 2: Colors & Accents
    QLabel* m_generatorHeading = nullptr;
    QToolButton* m_brandSwatchBtn = nullptr;
    ElaLineEdit* m_brandHexEdit = nullptr;
    ElaComboBox* m_greyTempCombo = nullptr;
    ElaPushButton* m_generateBtn = nullptr;

    QLabel* m_tokensHeading = nullptr;
    ElaPushButton* m_editLightBtn = nullptr;
    ElaPushButton* m_editDarkBtn = nullptr;
    QGridLayout* m_tokenGrid = nullptr;
    QList<TokenRow> m_tokenRows;

    QLabel* m_accentsHeading = nullptr;
    QListWidget* m_accentList = nullptr;
    ElaLineEdit* m_accentNameEdit = nullptr;
    ElaLineEdit* m_accentLightEdit = nullptr;
    ElaLineEdit* m_accentDarkEdit = nullptr;
    ElaPushButton* m_addAccentBtn = nullptr;
    ElaPushButton* m_removeAccentBtn = nullptr;

    // Tab 3: Safe QSS & JSON
    QLabel* m_qssHeading = nullptr;
    QLabel* m_qssHint = nullptr;
    QPlainTextEdit* m_qssEdit = nullptr;
    QLabel* m_qssStatus = nullptr;
    QLabel* m_jsonHeading = nullptr;
    QPlainTextEdit* m_jsonPreview = nullptr;
};

}  // namespace theme_studio
