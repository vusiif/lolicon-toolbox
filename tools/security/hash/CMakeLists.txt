find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_library(HashLogic STATIC
    HashTypes.h
    HashCalculator.h
    HashCalculator.cpp
)
target_include_directories(HashLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(HashLogic PUBLIC Qt6::Core)

add_library(ToolHash STATIC
    HashPage.h
    HashPage.cpp
)
target_include_directories(ToolHash PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolHash PUBLIC
    HashLogic
    ToolboxUI
    Qt6::Widgets
    Qt6::Concurrent
)
