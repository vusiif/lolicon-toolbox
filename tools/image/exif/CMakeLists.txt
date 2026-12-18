toolbox_add_tool(
    LOGIC ExifLogic
    LOGIC_SOURCES ExifTypes.h ExifEngine.h ExifEngine.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolExif
    UI_SOURCES ExifPage.h ExifPage.cpp
    UI_LIBS ImageCommon
)
