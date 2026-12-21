#pragma once
#include <QApplication>
#include <memory>
class AppSettings;
class MainWindow;
class ToolRegistry;
namespace theme { class ThemeManager; }
class Application : public QApplication
{
    Q_OBJECT
public:
    Application(int& argc, char** argv, const QString& settingsPath = {}, bool headless = false);
    ~Application() override;
    MainWindow* window() const { return m_window.get(); }
    ToolRegistry* tools() const { return m_tools.get(); }
    AppSettings* settings() const { return m_settings.get(); }
    theme::ThemeManager* themeManager() const { return m_themeManager.get(); }
private:
    std::unique_ptr<AppSettings> m_settings;
    std::unique_ptr<theme::ThemeManager> m_themeManager;
    std::unique_ptr<ToolRegistry> m_tools;
    std::unique_ptr<MainWindow> m_window;
};
