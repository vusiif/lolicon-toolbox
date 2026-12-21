add_library(ToolboxUI STATIC
    UiTheme.h UiTheme.cpp
    CommandPalette.h CommandPalette.cpp
    ShellChrome.h ShellChrome.cpp
    ThemePreviewWidget.h ThemePreviewWidget.cpp
    LazyToolPage.h LazyToolPage.cpp
    HomePage.h HomePage.cpp
    SettingsPage.h SettingsPage.cpp
)
target_include_directories(ToolboxUI PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolboxUI PUBLIC ToolboxCore)
