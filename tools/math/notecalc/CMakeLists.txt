toolbox_add_tool(
    LOGIC NoteCalcLogic
    LOGIC_SOURCES
        NoteCalcTypes.h
        NoteCalcUnits.h
        NoteCalcUnits.cpp
        NoteCalcParser.h
        NoteCalcParser.cpp
        NoteCalcEngine.h
        NoteCalcEngine.cpp
        NoteCalcRates.h
        NoteCalcRates.cpp
        NoteCalcStore.h
        NoteCalcStore.cpp
    LOGIC_LIBS Qt6::Network
    UI ToolNoteCalc
    UI_SOURCES
        NoteCalcHighlighter.h
        NoteCalcHighlighter.cpp
        NoteCalcEditor.h
        NoteCalcEditor.cpp
        NoteCalcPage.h
        NoteCalcPage.cpp
)
