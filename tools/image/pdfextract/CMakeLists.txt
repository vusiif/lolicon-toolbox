find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)
find_package(unofficial-libmupdf CONFIG REQUIRED)

add_library(PdfExtractLogic STATIC
    PdfExtractorTypes.h
    PdfImageExtractor.h
    PdfImageExtractor.cpp
)
target_include_directories(PdfExtractLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PdfExtractLogic PUBLIC
    Qt6::Core
    Qt6::Gui
    unofficial::libmupdf::libmupdf
)

add_library(ToolPdfExtract STATIC
    PdfImageExtractorPage.h
    PdfImageExtractorPage.cpp
)
target_include_directories(ToolPdfExtract PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolPdfExtract PUBLIC
    PdfExtractLogic
    ToolboxUI
    Qt6::Widgets
    Qt6::Concurrent
)
