find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_library(TreeLogic STATIC
    TreeTypes.h
    TreeEngine.h
    TreeEngine.cpp
)
target_include_directories(TreeLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(TreeLogic PUBLIC Qt6::Core)

add_library(ToolTree STATIC
    TreePage.h
    TreePage.cpp
)
target_include_directories(ToolTree PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolTree PUBLIC
    TreeLogic
    ToolboxUI
    Qt6::Widgets
    Qt6::Concurrent
)
