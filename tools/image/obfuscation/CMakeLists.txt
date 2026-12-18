toolbox_add_tool(
    LOGIC ObfuscationLogic
    LOGIC_SOURCES ObfuscationTypes.h ImageObfuscator.h ImageObfuscator.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolObfuscation
    UI_SOURCES ObfuscationPage.h ObfuscationPage.cpp
    UI_LIBS ImageCommon Qt6::Concurrent
)
