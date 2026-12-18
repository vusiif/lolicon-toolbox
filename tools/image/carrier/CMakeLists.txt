toolbox_add_tool(
    LOGIC CarrierLogic
    LOGIC_SOURCES CarrierTypes.h ImageCarrier.h ImageCarrier.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolCarrier
    UI_SOURCES ImageCarrierPage.h ImageCarrierPage.cpp
    UI_LIBS ImageCommon
)
