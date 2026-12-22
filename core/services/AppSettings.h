#pragma once
#include <QJsonObject>
#include <QObject>
#include <QTranslator>
#include <QStringList>
#include <memory>
#include <ElaWidgetToolsDef.h>
#include "ai/AiService.h"
class QSettings;

class AppSettings : public QObject
{
    Q_OBJECT
public:
    explicit AppSettings(const QString& iniPath = {}, QObject* parent = nullptr);
    ~AppSettings() override;
    ElaThemeType::ThemeMode themeMode() const;
    void setThemeMode(ElaThemeType::ThemeMode mode);
    bool followsSystemTheme() const;
    QString themePreference() const;
    bool setThemePreference(const QString& preference);
    QString locale() const { return m_locale; }
    QString localePreference() const;
    static QString localeForUiLanguages(const QStringList& languages);
    bool setLocale(const QString& preference);
    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& geometry);
    QString lastPage() const;
    void setLastPage(const QString& id);
    QStringList recentTools() const;
    void recordRecentTool(const QString& id);
    static constexpr int MaxPinnedTools = 32;
    QStringList pinnedTools() const;
    bool isToolPinned(const QString& id) const;
    void setToolPinned(const QString& id, bool pinned);
    void toggleToolPinned(const QString& id);
    bool navigationExpanded() const;
    void setNavigationExpanded(bool expanded);
    bool workbenchSidebarVisible() const;
    void setWorkbenchSidebarVisible(bool visible);
    bool railDrawerExpanded() const;
    void setRailDrawerExpanded(bool expanded);
    QString activeThemeId() const;
    void setActiveThemeId(const QString& id);
    QString activeAccentId() const;
    void setActiveAccentId(const QString& accentId);
    QString progressBarStyle() const;
    void setProgressBarStyle(const QString& styleId);
    QString settingsDirectory() const;
    QString themesDirectory() const;
    static constexpr qint64 MaxNavigationBytes = 512 * 1024;
    QJsonObject navigationConfigJson() const;
    bool hasNavigationConfig() const;
    bool setNavigationConfigJson(const QJsonObject& json);
    void clearNavigationConfig();
    void sync();
    ai::Configuration aiConfiguration() const;
    bool setAiConfiguration(const ai::Configuration& config);
    void recordAiOutputUsage(const ai::Configuration& config, int tokens);
    QList<int> aiOutputUsage(const ai::Configuration& config) const;
    // Audio API used by Voice Designer; stored separately from the text AI API.
    ai::Configuration voiceConfiguration() const;
    bool setVoiceConfiguration(const ai::Configuration& config);
    bool hasVoiceConfiguration() const;
    static QString defaultVoiceBaseUrl();
    static QString defaultVoiceModel();
    QString textStylePreset() const;
    void setTextStylePreset(const QString& preset);
    bool eventFilter(QObject* watched, QEvent* event) override;
signals:
    void themeChanged(ElaThemeType::ThemeMode mode);
    void themePreferenceChanged();
    void activeThemeChanged();
    void progressBarStyleChanged();
    void navigationConfigChanged();
    void localeChanged();
    void recentToolsChanged();
    void pinnedToolsChanged();
    void aiConfigurationChanged();
    void voiceConfigurationChanged();
private:
    bool storeConfiguration(const QString& group, const ai::Configuration& config);
    bool applyLocale(const QString& locale);
    void refreshSystemLocale();
    void refreshSystemTheme();
    std::unique_ptr<QSettings> m_store;
    std::unique_ptr<QTranslator> m_qtTranslator;
    std::unique_ptr<QTranslator> m_translator;
    QString m_locale = "en";
    ElaThemeType::ThemeMode m_themeMode = ElaThemeType::Light;
    QString m_settingsDir;
};
