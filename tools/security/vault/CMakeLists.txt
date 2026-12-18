set(vault_private_libs)
if(WIN32)
    list(APPEND vault_private_libs bcrypt)
endif()
toolbox_add_tool(
    LOGIC VaultLogic
    LOGIC_SOURCES VaultTypes.h VaultCore.h VaultCore.cpp
    LOGIC_PRIVATE_LIBS ${vault_private_libs}
    UI ToolVault
    UI_SOURCES VaultPage.h VaultPage.cpp
)
