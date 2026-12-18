toolbox_add_tool(
    LOGIC PrismLogic
    LOGIC_SOURCES PrismTypes.h PrismTank.h PrismTank.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolPrism
    UI_SOURCES PrismTankPage.h PrismTankPage.cpp
    UI_LIBS ImageCommon
)
