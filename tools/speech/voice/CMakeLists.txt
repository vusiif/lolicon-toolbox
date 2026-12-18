find_package(Qt6 REQUIRED COMPONENTS Multimedia)
toolbox_add_tool(
    LOGIC VoiceDesignLogic
    LOGIC_SOURCES MiMoTtsService.h MiMoTtsService.cpp
    LOGIC_LIBS ToolboxCore Qt6::Network
    UI ToolVoiceDesigner
    UI_SOURCES VoiceDesignerPage.h VoiceDesignerPage.cpp
    UI_LIBS Qt6::Multimedia
)
