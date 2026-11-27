find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(RenameLogic STATIC
    RenameTypes.h
    RenameEngine.h
    RenameEngine.cpp
)
target_include_directories(RenameLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(RenameLogic PUBLIC Qt6::Core)

add_library(ToolRename STATIC
    RenamePage.h
    RenamePage.cpp
)
target_include_directories(ToolRename PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolRename PUBLIC
    RenameLogic
    ToolboxUI
    Qt6::Widgets
)
