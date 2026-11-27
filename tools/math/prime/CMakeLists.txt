find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(PrimeLogic STATIC
    PrimeTypes.h
    PrimeMath.h
    PrimeMath.cpp
)
target_include_directories(PrimeLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PrimeLogic PUBLIC Qt6::Core)

add_library(ToolPrime STATIC
    PrimePage.h
    PrimePage.cpp
)
target_include_directories(ToolPrime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolPrime PUBLIC
    PrimeLogic
    ToolboxUI
    Qt6::Widgets
)
