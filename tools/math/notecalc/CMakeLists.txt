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
        NoteCalcStore.h
        NoteCalcStore.cpp
    UI ToolNoteCalc
    UI_SOURCES
        NoteCalcHighlighter.h
        NoteCalcHighlighter.cpp
        NoteCalcEditor.h
        NoteCalcEditor.cpp
        NoteCalcPage.h
        NoteCalcPage.cpp
)
