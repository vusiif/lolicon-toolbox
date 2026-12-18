toolbox_add_tool(
    LOGIC CharacterArtLogic
    LOGIC_SOURCES CharacterArt.h CharacterArt.cpp
    LOGIC_LIBS Qt6::Gui
    UI ToolCharacterArt
    UI_SOURCES CharacterArtPage.h CharacterArtPage.cpp
    UI_LIBS Qt6::Concurrent
)
set(maple_font "${PROJECT_SOURCE_DIR}/third_party/MapleMonoNL-NF-CN-unhinted/MapleMonoNL-NFMono-CN-Regular.ttf")
file(SHA256 "${maple_font}" maple_hash)
if(NOT maple_hash STREQUAL "f01646c491179bc0cc547d9d5e6e6dc3e3894bd0c13ac2bffaf6ae4acb04b0a1")
    message(FATAL_ERROR "Maple font changed: verify version, license and density calibration before updating the pinned SHA256")
endif()
qt_add_resources(CharacterArtLogic maple PREFIX "/characterart" BASE "${PROJECT_SOURCE_DIR}/third_party/MapleMonoNL-NF-CN-unhinted" FILES "${maple_font}" OPTIONS --compress 9 --threshold 0)
