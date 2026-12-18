find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(style_json "${PROJECT_SOURCE_DIR}/resources/styles/mars_classic.json")
set(style_fancy_json "${PROJECT_SOURCE_DIR}/resources/styles/unicode_fancy.json")
set(style_kaomoji_json "${PROJECT_SOURCE_DIR}/resources/styles/kaomoji_frame.json")
add_custom_target(CheckStyleJson ALL
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/Check-Style-Json.py" "${style_json}" "${style_fancy_json}" "${style_kaomoji_json}" "${PROJECT_SOURCE_DIR}/tests/data/style-demo.json"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/Merge-Martian-Dictionaries.py" --check
    VERBATIM)
toolbox_add_tool(
    LOGIC TextStyleLogic
    LOGIC_SOURCES TextStyleCommon.h TextStyleEngine.h TextStyleEngine.cpp StyleLoader.cpp TextStyleRestore.h TextStyleRestore.cpp
    UI ToolTextStyle
    UI_SOURCES TextStylePage.h TextStylePage.cpp
    UI_LIBS Qt6::Concurrent
)
add_dependencies(TextStyleLogic CheckStyleJson)
qt_add_resources(TextStyleLogic styles PREFIX "/styles" BASE "${PROJECT_SOURCE_DIR}/resources/styles" FILES "${style_json}" "${style_fancy_json}" "${style_kaomoji_json}")
