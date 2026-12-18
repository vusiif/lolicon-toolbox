toolbox_add_tool(
    LOGIC RegexLogic
    LOGIC_SOURCES RegexTypes.h RegexEngine.h RegexEngine.cpp
    UI ToolRegex
    UI_SOURCES RegexPage.h RegexPage.cpp
    UI_LIBS Qt6::Concurrent
)
