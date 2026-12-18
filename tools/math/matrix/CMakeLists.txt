toolbox_add_tool(
    LOGIC MatrixLogic
    LOGIC_SOURCES MatrixTypes.h MatrixMath.h MatrixMath.cpp
    LOGIC_LIBS PolynomialLogic
    UI ToolMatrix
    UI_SOURCES MatrixPage.h MatrixPage.cpp
    UI_LIBS Qt6::Concurrent
)
