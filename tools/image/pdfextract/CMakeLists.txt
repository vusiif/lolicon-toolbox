find_package(unofficial-libmupdf CONFIG REQUIRED)
toolbox_add_tool(
    LOGIC PdfExtractLogic
    LOGIC_SOURCES PdfExtractorTypes.h PdfImageExtractor.h PdfImageExtractor.cpp
    LOGIC_LIBS Qt6::Gui unofficial::libmupdf::libmupdf
    UI ToolPdfExtract
    UI_SOURCES PdfImageExtractorPage.h PdfImageExtractorPage.cpp
    UI_LIBS Qt6::Concurrent
)
