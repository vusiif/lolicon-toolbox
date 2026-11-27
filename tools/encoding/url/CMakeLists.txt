find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(UrlCodecLogic STATIC
    UrlTypes.h
    UrlCodec.h
    UrlCodec.cpp
)
target_include_directories(UrlCodecLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(UrlCodecLogic PUBLIC Qt6::Core)

add_library(ToolUrlCodec STATIC
    UrlPage.h
    UrlPage.cpp
)
target_include_directories(ToolUrlCodec PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolUrlCodec PUBLIC
    UrlCodecLogic
    ToolboxUI
    Qt6::Widgets
)
