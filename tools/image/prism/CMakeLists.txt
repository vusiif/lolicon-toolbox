find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(PrismLogic STATIC
    PrismTypes.h
    PrismTank.h
    PrismTank.cpp
)
target_include_directories(PrismLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PrismLogic PUBLIC Qt6::Core Qt6::Gui)

add_library(ToolPrism STATIC
    PrismTankPage.h
    PrismTankPage.cpp
)
target_include_directories(ToolPrism PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolPrism PUBLIC
    PrismLogic
    ImageCommon
    ToolboxUI
    Qt6::Widgets
)
