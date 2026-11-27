find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(VaultLogic STATIC
    VaultTypes.h
    VaultCore.h
    VaultCore.cpp
)
target_include_directories(VaultLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(VaultLogic PUBLIC Qt6::Core)
if(WIN32)
    target_link_libraries(VaultLogic PRIVATE bcrypt)
endif()

add_library(ToolVault STATIC
    VaultPage.h
    VaultPage.cpp
)
target_include_directories(ToolVault PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolVault PUBLIC
    VaultLogic
    ToolboxUI
    Qt6::Widgets
)
