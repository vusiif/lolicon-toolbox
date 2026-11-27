find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(CircuitLogic STATIC
    CircuitTypes.h
    CircuitCalculator.h
    CircuitCalculator.cpp
)
target_include_directories(CircuitLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(CircuitLogic PUBLIC Qt6::Core)

add_library(ToolCircuit STATIC
    CircuitPage.h
    CircuitPage.cpp
)
target_include_directories(ToolCircuit PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolCircuit PUBLIC
    CircuitLogic
    ToolboxUI
    Qt6::Widgets
)
