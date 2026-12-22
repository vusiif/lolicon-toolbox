#include "AppSettings.h"
#include <QApplication>
#include <QLibraryInfo>
#include <QSettings>
#include <QStyleHints>
#include <QLocale>
#include <QEvent>
#include <QTimer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include "theme/ThemeManifest.h"
#ifdef Q_OS_WIN
#include <windows.h>
#include <dpapi.h>
#endif

namespace {
ElaThemeType::ThemeMode systemTheme()
{
    const auto* hints = QGuiApplication::styleHints();
    const auto scheme = hints ? hints->colorScheme() : Qt::ColorScheme::Unknown;
    if (scheme == Qt::ColorScheme::Dark) return ElaThemeType::Dark;
    if (scheme == Qt::ColorScheme::Light) return ElaThemeType::Light;
#ifdef Q_OS_WIN
    const QSettings personalization("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", QSettings::NativeFormat);
    return personalization.value("AppsUseLightTheme", 1).toInt() == 0 ? ElaThemeType::Dark : ElaThemeType::Light;
#else
    return ElaThemeType::Light;
#endif
}
}
AppSettings::AppSettings(const QString& path, QObject* parent) : QObject(parent)
{
    m_store = path.isEmpty() ? std::make_unique<QSettings>("Toolbox", "Toolbox")
        : std::make_unique<QSettings>(path, QSettings::IniFormat);
    m_settingsDir = path.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        : QFileInfo(path).absolutePath();
    m_themeMode = followsSystemTheme() ? systemTheme()
        : m_store->value("Appearance/theme").toString() == "light" ? ElaThemeType::Light : ElaThemeType::Dark;
    const auto preference = localePreference();
    applyLocale(preference == "system" ? localeForUiLanguages(QLocale::system().uiLanguages()) : preference);
    if (auto* hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, &AppSettings::refreshSystemTheme);
    }
    if (qApp) qApp->installEventFilter(this);
}
AppSettings::~AppSettings() {
    if (qApp && m_translator) qApp->removeTranslator(m_translator.get());
    if (qApp && m_qtTranslator) qApp->removeTranslator(m_qtTranslator.get());
}
QString AppSettings::textStylePreset() const {
    const auto value = m_store->value("TextStyle/preset", "medium").toString();
    return value == "light" || value == "heavy" ? value : "medium";
}
void AppSettings::setTextStylePreset(const QString& preset) {
    if (preset != "light" && preset != "medium" && preset != "heavy") return;
    m_store->setValue("TextStyle/style", "mars_classic"); m_store->setValue("TextStyle/preset", preset); m_store->remove("TextStyle/advanced");
}
ElaThemeType::ThemeMode AppSettings::themeMode() const { return m_themeMode; }
bool AppSettings::followsSystemTheme() const
{
    const auto choice = m_store->value("Appearance/theme").toString();
    return choice != "light" && choice != "dark";
}
QString AppSettings::themePreference() const
{
    const auto choice = m_store->value("Appearance/theme").toString();
    return choice == "light" || choice == "dark" ? choice : QStringLiteral("system");
}
bool AppSettings::setThemePreference(const QString& preference)
{
    if (preference != "system" && preference != "light" && preference != "dark") return false;
    const auto previous = themePreference();
    ElaThemeType::ThemeMode nextMode = m_themeMode;
    if (preference == "system") {
        m_store->remove("Appearance/theme");
        nextMode = systemTheme();
    } else {
        m_store->setValue("Appearance/theme", preference);
        nextMode = preference == "light" ? ElaThemeType::Light : ElaThemeType::Dark;
    }
    if (previous != preference) emit themePreferenceChanged();
    if (m_themeMode != nextMode) {
        m_themeMode = nextMode;
        emit themeChanged(m_themeMode);
    }
    return true;
}
void AppSettings::setThemeMode(const ElaThemeType::ThemeMode mode)
{
    if (mode != ElaThemeType::Light && mode != ElaThemeType::Dark) return;
    const QString value = mode == ElaThemeType::Light ? QStringLiteral("light") : QStringLiteral("dark");
    const bool preferenceChanged = themePreference() != value;
    m_store->setValue("Appearance/theme", value);
    if (preferenceChanged) emit themePreferenceChanged();
    if (m_themeMode == mode) return;
    m_themeMode = mode;
    emit themeChanged(mode);
}
QString AppSettings::localePreference() const
{
    const auto choice = m_store->value("Appearance/locale", "system").toString();
    return choice == "en" || choice == "zh_CN" || choice == "zh_TW" ? choice : "system";
}
QString AppSettings::localeForUiLanguages(const QStringList& languages)
{
    for (const auto& tag : languages) {
        const QLocale locale(tag);
        if (locale.language() == QLocale::Chinese)
            return locale.script() == QLocale::TraditionalHanScript ? "zh_TW" : "zh_CN";
        if (locale.language() == QLocale::English) return "en";
    }
    return "en";
}
bool AppSettings::setLocale(const QString& preference)
{
    if (preference != "system" && preference != "en" && preference != "zh_CN" && preference != "zh_TW") return false;
    if (const auto locale = preference == "system" ? localeForUiLanguages(QLocale::system().uiLanguages()) : preference;
        !applyLocale(locale)) return false;
    m_store->setValue("Appearance/locale", preference);
    emit localeChanged();
    return true;
}
bool AppSettings::applyLocale(const QString& locale)
{
    if (locale == m_locale) return true;
    // Load before removing the active translation, preserving it on failure.
    auto candidate = std::make_unique<QTranslator>();
    if (const auto path = QString(":/i18n/%1.qm").arg(locale); locale != "en" && !candidate->load(path)) return false;
    std::unique_ptr<QTranslator> qtCandidate;
    if (locale != "en") {
        qtCandidate = std::make_unique<QTranslator>();
        const auto qtFile = QStringLiteral("qt_%1.qm").arg(locale);
        const auto appTranslations = QCoreApplication::applicationDirPath() + QStringLiteral("/translations");
        if (!qtCandidate->load(qtFile, appTranslations) &&
            !qtCandidate->load(qtFile, QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
            qtCandidate.reset();
        }
    }
    if (qApp && m_translator) qApp->removeTranslator(m_translator.get());
    if (qApp && m_qtTranslator) qApp->removeTranslator(m_qtTranslator.get());
    m_translator.reset();
    m_qtTranslator.reset();
    if (locale != "en") {
        if (qtCandidate) {
            m_qtTranslator = std::move(qtCandidate);
            if (qApp) qApp->installTranslator(m_qtTranslator.get());
        }
        m_translator = std::move(candidate);
        if (qApp) qApp->installTranslator(m_translator.get());
    }
    m_locale = locale;
    return true;
}
void AppSettings::refreshSystemLocale()
{
    if (localePreference() != "system") return;
    if (const auto locale = localeForUiLanguages(QLocale::system().uiLanguages()); locale != m_locale && applyLocale(locale))
        emit localeChanged();
}
void AppSettings::refreshSystemTheme()
{
    if (!followsSystemTheme()) return;
    const auto mode = systemTheme();
    if (mode == m_themeMode) return;
    m_themeMode = mode;
    emit themeChanged(mode);
}
bool AppSettings::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::LocaleChange)
        QTimer::singleShot(0, this, &AppSettings::refreshSystemLocale);
    else if (event->type() == QEvent::ThemeChange && watched == qApp)
        QTimer::singleShot(0, this, &AppSettings::refreshSystemTheme);
    return QObject::eventFilter(watched, event);
}
QByteArray AppSettings::windowGeometry() const { return m_store->value("Window/geometry").toByteArray(); }
void AppSettings::setWindowGeometry(const QByteArray& geometry) { m_store->setValue("Window/geometry", geometry); }
QString AppSettings::lastPage() const { return m_store->value("Window/page", "home").toString(); }
void AppSettings::setLastPage(const QString& id) { m_store->setValue("Window/page", id); }
namespace {
constexpr int MaxRecentTools = 6;
QStringList sanitizeToolIds(const QStringList& raw, const int limit = -1)
{
    QStringList out;
    for (const auto& entry : raw) {
        const auto id = entry.trimmed();
        if (id.isEmpty() || id == "home" || id == "settings" || out.contains(id)) continue;
        out.append(id);
        if (limit > 0 && out.size() >= limit) break;
    }
    return out;
}
}
QStringList AppSettings::recentTools() const
{
    return sanitizeToolIds(m_store->value("Window/recentTools").toStringList(), MaxRecentTools);
}
void AppSettings::recordRecentTool(const QString& id)
{
    const auto clean = id.trimmed();
    if (clean.isEmpty() || clean == "home" || clean == "settings") return;
    auto list = recentTools();
    if (!list.isEmpty() && list.first() == clean) return;
    list.removeAll(clean);
    list.prepend(clean);
    if (list.size() > MaxRecentTools) list.resize(MaxRecentTools);
    m_store->setValue("Window/recentTools", list);
    emit recentToolsChanged();
}
QStringList AppSettings::pinnedTools() const
{
    return sanitizeToolIds(m_store->value("Window/pinnedTools").toStringList(), MaxPinnedTools);
}
bool AppSettings::isToolPinned(const QString& id) const
{
    const auto clean = id.trimmed();
    return !clean.isEmpty() && pinnedTools().contains(clean);
}
void AppSettings::setToolPinned(const QString& id, const bool pinned)
{
    const auto clean = id.trimmed();
    if (clean.isEmpty() || clean == "home" || clean == "settings") return;
    auto list = pinnedTools();
    const bool already = list.contains(clean);
    if (pinned == already) return;
    if (pinned) {
        if (list.size() >= MaxPinnedTools) return;
        list.append(clean);
    } else {
        list.removeAll(clean);
    }
    m_store->setValue("Window/pinnedTools", list);
    emit pinnedToolsChanged();
}
void AppSettings::toggleToolPinned(const QString& id)
{
    setToolPinned(id, !isToolPinned(id));
}
bool AppSettings::navigationExpanded() const { return m_store->value("Window/navigationExpanded", true).toBool(); }
void AppSettings::setNavigationExpanded(const bool expanded) { m_store->setValue("Window/navigationExpanded", expanded); }
bool AppSettings::workbenchSidebarVisible() const { return m_store->value("Window/workbenchSidebarVisible", true).toBool(); }
void AppSettings::setWorkbenchSidebarVisible(const bool visible) { m_store->setValue("Window/workbenchSidebarVisible", visible); }
bool AppSettings::railDrawerExpanded() const { return m_store->value("Window/railDrawerExpanded", true).toBool(); }
void AppSettings::setRailDrawerExpanded(const bool expanded) { m_store->setValue("Window/railDrawerExpanded", expanded); }
QString AppSettings::activeThemeId() const
{
    const auto id = m_store->value("Appearance/uiTheme", QStringLiteral("classic")).toString().trimmed();
    return theme::ThemeManifest::isValidId(id) ? id : QStringLiteral("classic");
}
void AppSettings::setActiveThemeId(const QString& id)
{
    const auto trimmed = id.trimmed();
    const auto clean = theme::ThemeManifest::isValidId(trimmed) ? trimmed : QStringLiteral("classic");
    if (activeThemeId() == clean) return;
    m_store->setValue("Appearance/uiTheme", clean);
    emit activeThemeChanged();
}
QString AppSettings::activeAccentId() const
{
    return m_store->value("Appearance/uiAccent").toString().trimmed();
}
void AppSettings::setActiveAccentId(const QString& accentId)
{
    const auto clean = accentId.trimmed();
    if (activeAccentId() == clean) return;
    if (clean.isEmpty()) m_store->remove("Appearance/uiAccent");
    else m_store->setValue("Appearance/uiAccent", clean);
    emit activeThemeChanged();
}
QString AppSettings::progressBarStyle() const
{
    const auto id = m_store->value("Appearance/progressBarStyle", QStringLiteral("random")).toString().trimmed();
    return id.isEmpty() ? QStringLiteral("random") : id;
}
void AppSettings::setProgressBarStyle(const QString& styleId)
{
    const auto clean = styleId.trimmed().isEmpty() ? QStringLiteral("random") : styleId.trimmed();
    if (progressBarStyle() == clean) return;
    m_store->setValue("Appearance/progressBarStyle", clean);
    emit progressBarStyleChanged();
}
QString AppSettings::settingsDirectory() const
{
    return m_settingsDir;
}
QString AppSettings::themesDirectory() const
{
    return QDir(m_settingsDir).filePath(QStringLiteral("themes"));
}
QJsonObject AppSettings::navigationConfigJson() const
{
    if (!m_settingsDir.isEmpty()) {
        const QString navPath = QDir(m_settingsDir).filePath(QStringLiteral("navigation.json"));
        const QFileInfo info(navPath);
        if (info.exists()) {
            if (!info.isFile() || info.isSymLink() || info.size() > MaxNavigationBytes) {
                return {};
            }
            QFile file(navPath);
            if (!file.open(QIODevice::ReadOnly)) {
                return {};
            }
            const QByteArray bytes = file.read(MaxNavigationBytes + 1);
            file.close();
            if (bytes.size() > MaxNavigationBytes) {
                return {};
            }
            const auto doc = QJsonDocument::fromJson(bytes);
            return doc.isObject() ? doc.object() : QJsonObject{};
        }
    }
    const auto raw = m_store->value("Navigation/configJson").toByteArray();
    if (!raw.isEmpty() && raw.size() <= MaxNavigationBytes) {
        const auto doc = QJsonDocument::fromJson(raw);
        if (doc.isObject()) return doc.object();
    }
    return {};
}
bool AppSettings::hasNavigationConfig() const
{
    const QString navPath = !m_settingsDir.isEmpty()
        ? QDir(m_settingsDir).filePath(QStringLiteral("navigation.json"))
        : QString{};
    return (!navPath.isEmpty() && QFile::exists(navPath)) || m_store->contains("Navigation/configJson");
}
bool AppSettings::setNavigationConfigJson(const QJsonObject& json)
{
    const QByteArray bytes = QJsonDocument(json).toJson(QJsonDocument::Indented);
    if (bytes.size() > MaxNavigationBytes) {
        return false;
    }
    if (!m_settingsDir.isEmpty()) {
        if (!QDir().mkpath(m_settingsDir)) {
            return false;
        }
        const QString navPath = QDir(m_settingsDir).filePath(QStringLiteral("navigation.json"));
        QSaveFile save(navPath);
        if (!save.open(QIODevice::WriteOnly)) {
            return false;
        }
        if (save.write(bytes) != bytes.size()) {
            save.cancelWriting();
            return false;
        }
        if (!save.commit()) {
            return false;
        }
        // Keep navigation.json as the single source of truth once persisted.
        m_store->remove("Navigation/configJson");
    } else {
        m_store->setValue("Navigation/configJson", QJsonDocument(json).toJson(QJsonDocument::Compact));
    }
    emit navigationConfigChanged();
    return true;
}
void AppSettings::clearNavigationConfig()
{
    if (!m_settingsDir.isEmpty()) {
        QFile::remove(QDir(m_settingsDir).filePath(QStringLiteral("navigation.json")));
    }
    m_store->remove("Navigation/configJson");
    emit navigationConfigChanged();
}
void AppSettings::sync() { m_store->sync(); }
namespace {
QString unprotectKey(QByteArray encrypted) {
    QString key;
#ifdef Q_OS_WIN
    if (!encrypted.isEmpty()) {
        DATA_BLOB input{.cbData = static_cast<DWORD>(encrypted.size()), .pbData = reinterpret_cast<BYTE*>(encrypted.data())}, output{};
        if (CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)) {
            key = QString::fromUtf8(reinterpret_cast<char*>(output.pbData), output.cbData);
            SecureZeroMemory(output.pbData, output.cbData); LocalFree(output.pbData);
        }
    }
#endif
    return key;
}
// Empty key -> empty result. Returns false when a nonempty key cannot be protected.
bool protectKey(const QString& key, QByteArray& encrypted) {
    encrypted.clear();
    if (key.isEmpty()) return true;
#ifdef Q_OS_WIN
    auto bytes = key.toUtf8();
    DATA_BLOB input{.cbData = static_cast<DWORD>(bytes.size()), .pbData = reinterpret_cast<BYTE*>(bytes.data())}, output{};
    const auto success = CryptProtectData(&input, L"Toolbox API key", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output);
    SecureZeroMemory(bytes.data(), bytes.size());
    if (!success) return false;
    encrypted = QByteArray(reinterpret_cast<char*>(output.pbData), output.cbData);
    LocalFree(output.pbData);
    return true;
#else
    return false; // Never fall back to storing plaintext credentials.
#endif
}
}
namespace {
QString usageKey(const ai::Configuration& c) {
    auto url = QUrl(c.baseUrl.trimmed());
    auto path = url.path();
    while (path.endsWith('/')) path.chop(1);
    url.setPath(path);
    const auto modeKey = c.thinking ? ("thinking:" + c.reasoningEffort) : c.reasoningEffort;
    const auto identity = url.toString() + '\n' + c.model.trimmed() + '\n' + modeKey;
    return "AI/usage/" + QString::fromLatin1(QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex());
}
}
QList<int> AppSettings::aiOutputUsage(const ai::Configuration& c) const {
    const auto samples = QJsonDocument::fromJson(m_store->value(usageKey(c)).toByteArray()).array();
    QList<int> values;
    for (const auto& sample : samples) if (sample.isDouble() && sample.toDouble() >= 0) values.append(sample.toInt());
    return values;
}
void AppSettings::recordAiOutputUsage(const ai::Configuration& c, const int tokens) {
    if (tokens < 0) return;
    auto values = aiOutputUsage(c); values.append(tokens);
    while (values.size() > 20) values.removeFirst();
    QJsonArray samples;
    for (const int value : values) samples.append(value);
    m_store->setValue(usageKey(c), QJsonDocument(samples).toJson(QJsonDocument::Compact));
}
ai::Configuration AppSettings::aiConfiguration() const {
    ai::Configuration config;
    config.baseUrl = m_store->value("AI/baseUrl", "https://api.openai.com/v1").toString();
    config.model = m_store->value("AI/model").toString();
    config.apiKey = unprotectKey(m_store->value("AI/protectedKey").toByteArray());
    config.thinking = m_store->value("AI/thinking", false).toBool();
    config.reasoningEffort = m_store->value("AI/reasoningEffort", "low").toString();
    return config;
}
bool AppSettings::storeConfiguration(const QString& group, const ai::Configuration& config) {
    QByteArray encrypted;
    if (!protectKey(config.apiKey, encrypted)) return false;
    m_store->setValue(group + "/baseUrl", config.baseUrl.trimmed());
    m_store->setValue(group + "/model", config.model.trimmed());
    if (group == "AI") {
        m_store->setValue(group + "/thinking", config.thinking);
        m_store->setValue(group + "/reasoningEffort", config.reasoningEffort);
    }
    if (encrypted.isEmpty()) m_store->remove(group + "/protectedKey");
    else m_store->setValue(group + "/protectedKey", encrypted);
    m_store->sync();
    return m_store->status() == QSettings::NoError;
}
bool AppSettings::setAiConfiguration(const ai::Configuration& config) {
    if (!storeConfiguration("AI", config)) return false;
    emit aiConfigurationChanged();
    return true;
}
QString AppSettings::defaultVoiceBaseUrl() { return QStringLiteral("https://api.xiaomimimo.com/v1"); }
QString AppSettings::defaultVoiceModel() { return QStringLiteral("mimo-v2.5-tts-voicedesign"); }
bool AppSettings::hasVoiceConfiguration() const {
    return m_store->contains("Voice/baseUrl") || m_store->contains("Voice/protectedKey");
}
ai::Configuration AppSettings::voiceConfiguration() const {
    // Voice API credentials are strictly isolated from the text AI API.
    if (!hasVoiceConfiguration()) {
        ai::Configuration config;
        config.baseUrl = defaultVoiceBaseUrl();
        config.model = defaultVoiceModel();
        return config;
    }
    ai::Configuration config;
    config.baseUrl = m_store->value("Voice/baseUrl").toString();
    config.model = m_store->value("Voice/model", defaultVoiceModel()).toString();
    config.apiKey = unprotectKey(m_store->value("Voice/protectedKey").toByteArray());
    return config;
}
bool AppSettings::setVoiceConfiguration(const ai::Configuration& config) {
    if (!storeConfiguration("Voice", config)) return false;
    emit voiceConfigurationChanged();
    return true;
}
