find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(DelimiterLogic STATIC
    DelimiterTypes.h
    DelimiterEngine.h
    DelimiterEngine.cpp
)
target_include_directories(DelimiterLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(DelimiterLogic PUBLIC Qt6::Core)

add_library(ToolDelimiter STATIC
    DelimiterPage.h
    DelimiterPage.cpp
)
target_include_directories(ToolDelimiter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolDelimiter PUBLIC
    DelimiterLogic
    ToolboxUI
    Qt6::Widgets
)