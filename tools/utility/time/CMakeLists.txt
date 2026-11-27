find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(TimeLogic STATIC
    TimeTypes.h
    TimeCalculator.h
    TimeCalculator.cpp
)
target_include_directories(TimeLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(TimeLogic PUBLIC Qt6::Core)

add_library(ToolTime STATIC
    TimePage.h
    TimePage.cpp
)
target_include_directories(ToolTime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolTime PUBLIC
    TimeLogic
    ToolboxUI
    Qt6::Widgets
)
