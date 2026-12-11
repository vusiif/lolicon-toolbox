find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_library(ObfuscationLogic STATIC
    ObfuscationTypes.h
    ImageObfuscator.h
    ImageObfuscator.cpp
)
target_include_directories(ObfuscationLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ObfuscationLogic PUBLIC Qt6::Core Qt6::Gui)

add_library(ToolObfuscation STATIC
    ObfuscationPage.h
    ObfuscationPage.cpp
)
target_include_directories(ToolObfuscation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolObfuscation PUBLIC
    ObfuscationLogic
    ImageCommon
    ToolboxUI
    Qt6::Widgets
    Qt6::Concurrent
)
