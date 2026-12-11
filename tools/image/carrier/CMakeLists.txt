find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(CarrierLogic STATIC
    CarrierTypes.h
    ImageCarrier.h
    ImageCarrier.cpp
)
target_include_directories(CarrierLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(CarrierLogic PUBLIC Qt6::Core Qt6::Gui)

add_library(ToolCarrier STATIC
    ImageCarrierPage.h
    ImageCarrierPage.cpp
)
target_include_directories(ToolCarrier PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolCarrier PUBLIC
    CarrierLogic
    ImageCommon
    ToolboxUI
    Qt6::Widgets
)
