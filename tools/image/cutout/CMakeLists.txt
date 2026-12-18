toolbox_add_tool(
    LOGIC CutoutLogic
    LOGIC_SOURCES CutoutTypes.h CutoutEngine.h CutoutEngine.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolCutout
    UI_SOURCES CutoutPage.h CutoutPage.cpp
    UI_LIBS ImageCommon Qt6::Concurrent
)
