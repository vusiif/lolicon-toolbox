find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(KMapLogic STATIC
    KMapTypes.h
    KMapSolver.h
    KMapSolver.cpp
)
target_include_directories(KMapLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(KMapLogic PUBLIC Qt6::Core Qt6::Gui)

add_library(ToolKMap STATIC
    KMapView.h
    KMapView.cpp
    KMapPage.h
    KMapPage.cpp
)
target_include_directories(ToolKMap PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolKMap PUBLIC
    KMapLogic
    ToolboxUI
    Qt6::Widgets
)
