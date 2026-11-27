find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(PolynomialLogic STATIC
    PolynomialTypes.h
    PolynomialSolver.h
    PolynomialSolver.cpp
)
target_include_directories(PolynomialLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PolynomialLogic PUBLIC Qt6::Core)

add_library(ToolPolynomial STATIC
    PolynomialPage.h
    PolynomialPage.cpp
)
target_include_directories(ToolPolynomial PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolPolynomial PUBLIC
    PolynomialLogic
    ToolboxUI
    Qt6::Widgets
)
