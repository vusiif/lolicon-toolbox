toolbox_add_tool(
    LOGIC HashLogic
    LOGIC_SOURCES HashTypes.h HashCalculator.h HashCalculator.cpp
    UI ToolHash
    UI_SOURCES HashPage.h HashPage.cpp
    UI_LIBS Qt6::Concurrent
)
