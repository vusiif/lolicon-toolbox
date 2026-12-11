find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(PhantomLogic STATIC
    PhantomTypes.h
    PhantomTank.h
    PhantomTank.cpp
)
target_include_directories(PhantomLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PhantomLogic PUBLIC Qt6::Core Qt6::Gui)

add_library(ToolPhantom STATIC
    PhantomTankPage.h
    PhantomTankPage.cpp
)
target_include_directories(ToolPhantom PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolPhantom PUBLIC
    PhantomLogic
    ImageCommon
    ToolboxUI
    Qt6::Widgets
)
