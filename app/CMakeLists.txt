get_property(toolbox_tool_targets GLOBAL PROPERTY TOOLBOX_TOOL_TARGETS)

add_library(ToolboxShell STATIC MainWindow.h MainWindow.cpp)
target_link_libraries(ToolboxShell PUBLIC ToolboxUI)
target_include_directories(ToolboxShell PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(ToolboxAppLib STATIC Application.h Application.cpp)
target_include_directories(ToolboxAppLib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolboxAppLib PUBLIC ToolboxShell ${toolbox_tool_targets})
# The project() version is the single source; the app and the package both read it.
target_compile_definitions(ToolboxAppLib PRIVATE TOOLBOX_VERSION="${PROJECT_VERSION}")

add_executable(Toolbox WIN32 main.cpp)
target_link_libraries(Toolbox PRIVATE ToolboxAppLib)
