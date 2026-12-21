toolbox_add_tool(
    LOGIC RenameLogic
    LOGIC_SOURCES RenameTypes.h RenameEngine.h RenameEngine.cpp
    UI ToolRename
    UI_SOURCES RenamePage.h RenamePage.cpp
    UI_LIBS Qt6::Concurrent
)
