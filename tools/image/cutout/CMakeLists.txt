find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_library(CutoutLogic STATIC
    CutoutTypes.h
    CutoutEngine.h
    CutoutEngine.cpp
)
target_include_directories(CutoutLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(CutoutLogic PUBLIC Qt6::Core Qt6::Gui)

add_library(ToolCutout STATIC
    CutoutPage.h
    CutoutPage.cpp
)
target_include_directories(ToolCutout PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolCutout PUBLIC
    CutoutLogic
    ImageCommon
    ToolboxUI
    Qt6::Widgets
    Qt6::Concurrent
)
