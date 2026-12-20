add_library(ToolboxCoreUtils INTERFACE)
target_include_directories(ToolboxCoreUtils INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

add_library(ToolboxZhWordLm STATIC
    text/ZhWordLm.h text/ZhWordLm.cpp
)
target_include_directories(ToolboxZhWordLm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolboxZhWordLm PUBLIC Qt6::Core)
# Shared Chinese word frequency model derived from the jieba dictionary (MIT).
qt_add_resources(ToolboxZhWordLm charlm PREFIX "/charlm" BASE "${PROJECT_SOURCE_DIR}/resources/charlm"
    FILES "${PROJECT_SOURCE_DIR}/resources/charlm/zh_wordlm.bin"
    OPTIONS --compress 9 --threshold 0)

add_library(ToolboxCore STATIC
    navigation/NavigationGroup.h navigation/NavigationItem.h
    navigation/NavigationManager.h navigation/NavigationManager.cpp
    tool/ToolPage.h tool/ToolPage.cpp
    tool/ToolDescriptor.h tool/ToolRegistry.h tool/ToolRegistry.cpp
    services/AppSettings.h services/AppSettings.cpp
    ai/AiService.h ai/AiService.cpp
)
target_include_directories(ToolboxCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolboxCore PUBLIC ToolboxCoreUtils Qt6::Core Qt6::Widgets Qt6::Network Ela::WidgetTools)
if(WIN32)
    target_link_libraries(ToolboxCore PRIVATE Crypt32)
endif()
