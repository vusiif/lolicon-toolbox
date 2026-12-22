find_package(ZLIB REQUIRED)
add_library(MojibakeLogic STATIC EncodingConverter.h EncodingConverter.cpp
    MojibakeCandidate.h EscapeRecovery.h EscapeRecovery.cpp CandidateScorer.h CandidateScorer.cpp
    CandidateGenerator.h CandidateGenerator.cpp MojibakeAnalyzer.h MojibakeAnalyzer.cpp
    ByteEncodingAnalyzer.h ByteEncodingAnalyzer.cpp RecoveryOperation.h RecoveryOperation.cpp
    FilenameRecovery.h FilenameRecovery.cpp BatchFileRecovery.h BatchFileRecovery.cpp
    ZipArchiveRecovery.h ZipArchiveRecovery.cpp
    LossyGbkRecovery.h LossyGbkInternal.h LossyGbkRecovery.cpp LossyGbkUnits.cpp
    LossyRepairSession.h LossyRepairSession.cpp)
target_include_directories(MojibakeLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(MojibakeLogic PUBLIC ToolboxCoreUtils ToolboxZhWordLm Qt6::Core Qt6::Concurrent)
target_link_libraries(MojibakeLogic PRIVATE ZLIB::ZLIB)
add_library(ClipboardSourceLogic STATIC ClipboardSource.h ClipboardSource.cpp)
target_include_directories(ClipboardSourceLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ClipboardSourceLogic PUBLIC Qt6::Gui)
add_library(RecoveryReporting STATIC DiagnosticReport.h DiagnosticReport.cpp)
target_include_directories(RecoveryReporting PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(RecoveryReporting PUBLIC MojibakeLogic ClipboardSourceLogic)
toolbox_add_tool(
    UI ToolMojibake
    UI_SOURCES MojibakePage.h MojibakePage.cpp TextFileRecoveryPage.h TextFileRecoveryPage.cpp
        BatchFileRecoveryPage.h BatchFileRecoveryPage.cpp
        FilenameRecoveryPage.h FilenameRecoveryPage.cpp ZipArchiveRecoveryPage.h ZipArchiveRecoveryPage.cpp
        ClipboardSourcePage.h ClipboardSourcePage.cpp
        DiagnosticReportWidget.h DiagnosticReportWidget.cpp RecoveryWorkspace.h RecoveryWorkspace.cpp
        MojibakeAi.h MojibakeAi.cpp MojibakeAiPanel.h MojibakeAiPanel.cpp
    UI_LIBS RecoveryReporting Qt6::Concurrent
)
