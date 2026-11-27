add_library(ToolboxShell STATIC MainWindow.h MainWindow.cpp)
target_link_libraries(ToolboxShell PUBLIC ToolboxUI)
target_include_directories(ToolboxShell PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
add_executable(Toolbox WIN32 main.cpp Application.h Application.cpp)
target_link_libraries(Toolbox PRIVATE ToolboxShell ToolBase64 ToolMojibake ToolTextStyle ToolCaseConverter ToolDelimiter ToolVoiceDesigner ToolCharacterArt ToolPdfExtract ToolCarrier ToolPhantom ToolPrism ToolObfuscation ToolCutout ToolExif ToolKMap ToolTree ToolRegex ToolDice ToolPrime ToolUrlCodec ToolHash ToolVault ToolTime ToolCircuit ToolPolynomial ToolMatrix ToolRename)
# The project() version is the single source; the app and the package both read it.
target_compile_definitions(Toolbox PRIVATE TOOLBOX_VERSION="${PROJECT_VERSION}")
