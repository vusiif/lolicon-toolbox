toolbox_add_tool(
    LOGIC PhantomLogic
    LOGIC_SOURCES PhantomTypes.h PhantomTank.h PhantomTank.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolPhantom
    UI_SOURCES PhantomTankPage.h PhantomTankPage.cpp
    UI_LIBS ImageCommon
)
