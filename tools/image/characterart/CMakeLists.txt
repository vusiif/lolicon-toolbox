toolbox_add_tool(
    LOGIC CharacterArtLogic
    LOGIC_SOURCES CharacterArt.h CharacterArt.cpp ReadableLayout.h ReadableLayout.cpp
        DensityLexicon.h DensityLexicon.cpp OfflineWordArt.h OfflineWordArt.cpp
    LOGIC_LIBS ToolboxZhWordLm Qt6::Gui
    UI ToolCharacterArt
    UI_SOURCES CharacterArtPage.h CharacterArtPage.cpp CharacterArtAi.h CharacterArtAi.cpp
    UI_LIBS Qt6::Concurrent
)
set(sarasa_font "${PROJECT_SOURCE_DIR}/third_party/SarasaFixedSC/SarasaFixedSC-Regular.ttf")
file(SHA256 "${sarasa_font}" sarasa_hash)
if(NOT sarasa_hash STREQUAL "aea03aa8a3ae0054d8e7cb92af32e02be7d741fec54c1945463be47cc7d57b3f")
    message(FATAL_ERROR "Sarasa Fixed SC font changed: verify version, license and density calibration before updating the pinned SHA256")
endif()
qt_add_resources(CharacterArtLogic sarasa PREFIX "/characterart" BASE "${PROJECT_SOURCE_DIR}/third_party/SarasaFixedSC" FILES "${sarasa_font}" OPTIONS --compress 9 --threshold 0)
