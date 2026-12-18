toolbox_add_tool(
    LOGIC TreeLogic
    LOGIC_SOURCES TreeTypes.h TreeEngine.h TreeEngine.cpp
    UI ToolTree
    UI_SOURCES TreePage.h TreePage.cpp
    UI_LIBS Qt6::Concurrent
)
