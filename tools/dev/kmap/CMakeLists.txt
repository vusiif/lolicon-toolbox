toolbox_add_tool(
    LOGIC KMapLogic
    LOGIC_SOURCES KMapTypes.h KMapSolver.h KMapSolver.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolKMap
    UI_SOURCES KMapView.h KMapView.cpp KMapPage.h KMapPage.cpp
)
