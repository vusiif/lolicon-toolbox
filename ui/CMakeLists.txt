add_library(ToolboxUI STATIC
    UiTheme.h UiTheme.cpp
    CommandPalette.h CommandPalette.cpp
    ShellChrome.h ShellChrome.cpp
    ThemePreviewWidget.h ThemePreviewWidget.cpp
    ThemeChoiceCard.h ThemeChoiceCard.cpp
    LazyToolPage.h LazyToolPage.cpp
    HomeToolCard.h HomeToolCard.cpp
    HomeHeaderChrome.h HomeHeaderChrome.cpp
    HomePage.h HomePage.cpp
    SettingsApiTab.h SettingsApiTab.cpp
    SettingsNavigationTab.h SettingsNavigationTab.cpp
    SettingsPage.h SettingsPage.cpp
    fun_progress/FunProgressTypes.h
    fun_progress/FunProgressHelpers.h
    fun_progress/FunProgressCatalog.h fun_progress/FunProgressCatalog.cpp
    fun_progress/FunProgressBar.h fun_progress/FunProgressBar.cpp
    fun_progress/FunRenderersBase.cpp
    fun_progress/FunRenderersPhysics.cpp
    fun_progress/FunRenderersFourthWall.cpp
    fun_progress/FunRenderersMeta.cpp
)
target_include_directories(ToolboxUI PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolboxUI PUBLIC ToolboxCore)
