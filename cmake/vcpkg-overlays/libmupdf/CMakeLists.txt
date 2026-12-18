cmake_minimum_required(VERSION 3.10)
project(libmupdf C)

find_package(freetype CONFIG REQUIRED)
find_package(JPEG REQUIRED)
find_package(OpenJPEG CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

find_path(JBIG2DEC_INCLUDE_DIR NAMES jbig2.h REQUIRED)
find_library(JBIG2DEC_LIBRARY NAMES jbig2decd jbig2dec NAMES_PER_DIR REQUIRED)

# Build only fitz core and PDF handler; omit XPS, SVG, HTML, reflow, CBZ, and all embedded fonts.
file(GLOB_RECURSE SOURCES
  "source/fitz/*.c"
  "source/pdf/*.c"
)

add_library(libmupdf ${SOURCES})
set_target_properties(libmupdf PROPERTIES PREFIX "")
target_include_directories(libmupdf
  PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${JBIG2DEC_INCLUDE_DIR}
)
target_compile_definitions(libmupdf
  INTERFACE
    $<$<BOOL:${BUILD_SHARED_LIBS}>:FZ_DLL_CLIENT>
  PRIVATE
    $<$<BOOL:${BUILD_SHARED_LIBS}>:FZ_DLL>
    # Exclude all embedded fonts (Base14, Noto, CJK, SIL, Symbol, Emoji, Historic)
    TOFU
    TOFU_NOTO
    TOFU_CJK
    TOFU_SIL
    TOFU_SYMBOL
    TOFU_EMOJI
    TOFU_HISTORIC
    TOFU_BASE14
    # Enable PDF and JPEG2000 image decoding only
    FZ_ENABLE_PDF=1
    FZ_ENABLE_JPX=1
    FZ_ENABLE_XPS=0
    FZ_ENABLE_SVG=0
    FZ_ENABLE_CBZ=0
    FZ_ENABLE_IMG=0
    FZ_ENABLE_HTML=0
    FZ_ENABLE_EPUB=0
    FZ_ENABLE_FB2=0
    FZ_ENABLE_MOBI=0
    FZ_ENABLE_TXT=0
    FZ_ENABLE_OFFICE=0
    FZ_ENABLE_MD=0
    FZ_ENABLE_HTML_ENGINE=0
    FZ_ENABLE_BARCODE=0
    FZ_ENABLE_BROTLI=0
    FZ_ENABLE_DOCX_OUTPUT=0
    FZ_ENABLE_HYPHEN=0
    FZ_ENABLE_ICC=0
    FZ_ENABLE_JS=0
    FZ_ENABLE_ODT_OUTPUT=0
    FZ_ENABLE_OCR_OUTPUT=0
    OCR_DISABLED
    MEMENTO_MUPDF_HACKS
    SHARE_JPEG
)
target_link_libraries(libmupdf
  PRIVATE
    freetype
    ${JBIG2DEC_LIBRARY}
    JPEG::JPEG
    openjp2
    ZLIB::ZLIB
    $<$<BOOL:${ANDROID}>:log>
)

install(DIRECTORY include/mupdf
  DESTINATION include
)
install(TARGETS libmupdf
  EXPORT unofficial-libmupdf-targets
  RUNTIME DESTINATION bin
  LIBRARY DESTINATION lib
  ARCHIVE DESTINATION lib
)
install(EXPORT unofficial-libmupdf-targets
  NAMESPACE unofficial::libmupdf::
  DESTINATION share/unofficial-libmupdf
)
configure_file(unofficial-libmupdf-config.cmake.in unofficial-libmupdf-config.cmake @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/unofficial-libmupdf-config.cmake"
  DESTINATION share/unofficial-libmupdf
)
