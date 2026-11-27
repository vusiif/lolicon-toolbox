find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(CaseLogic STATIC
    CaseTypes.h
    CaseConverter.h
    CaseConverter.cpp
)
target_include_directories(CaseLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(CaseLogic PUBLIC Qt6::Core)

add_library(ToolCaseConverter STATIC
    CasePage.h
    CasePage.cpp
)
target_include_directories(ToolCaseConverter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolCaseConverter PUBLIC
    CaseLogic
    ToolboxUI
    Qt6::Widgets
)
