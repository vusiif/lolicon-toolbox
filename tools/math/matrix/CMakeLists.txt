find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

add_library(MatrixLogic STATIC
    MatrixTypes.h
    MatrixMath.h
    MatrixMath.cpp
)
target_include_directories(MatrixLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(MatrixLogic PUBLIC
    PolynomialLogic
    Qt6::Core
)

add_library(ToolMatrix STATIC
    MatrixPage.h
    MatrixPage.cpp
)
target_include_directories(ToolMatrix PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolMatrix PUBLIC
    MatrixLogic
    ToolboxUI
    Qt6::Widgets
    Qt6::Concurrent
)
