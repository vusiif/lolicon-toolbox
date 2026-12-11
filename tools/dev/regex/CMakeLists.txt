find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_library(RegexLogic STATIC
    RegexTypes.h
    RegexEngine.h
    RegexEngine.cpp
)
target_include_directories(RegexLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(RegexLogic PUBLIC Qt6::Core)

add_library(ToolRegex STATIC
    RegexPage.h
    RegexPage.cpp
)
target_include_directories(ToolRegex PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolRegex PUBLIC
    RegexLogic
    ToolboxUI
    Qt6::Widgets
    Qt6::Concurrent
)
