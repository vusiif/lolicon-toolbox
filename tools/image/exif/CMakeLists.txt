find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(ExifLogic STATIC
    ExifTypes.h
    ExifEngine.h
    ExifEngine.cpp
)
target_include_directories(ExifLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ExifLogic PUBLIC Qt6::Core Qt6::Gui)

add_library(ToolExif STATIC
    ExifPage.h
    ExifPage.cpp
)
target_include_directories(ToolExif PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolExif PUBLIC
    ExifLogic
    ImageCommon
    ToolboxUI
    Qt6::Widgets
)
