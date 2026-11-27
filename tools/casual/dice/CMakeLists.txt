find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(DiceLogic STATIC
    DiceTypes.h
    DiceRoller.h
    DiceRoller.cpp
)
target_include_directories(DiceLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(DiceLogic PUBLIC Qt6::Core)

add_library(ToolDice STATIC
    DiceDisplayWidget.h
    DiceDisplayWidget.cpp
    DicePage.h
    DicePage.cpp
)
target_include_directories(ToolDice PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolDice PUBLIC
    DiceLogic
    ToolboxUI
    Qt6::Widgets
)
