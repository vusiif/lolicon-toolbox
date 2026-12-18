toolbox_add_tool(
    UI ToolBase64
    UI_SOURCES Base64Codec.h Base64Codec.cpp Base64Page.h Base64Page.cpp
)
target_include_directories(ToolBase64 PRIVATE ${CMAKE_SOURCE_DIR}/third_party)
