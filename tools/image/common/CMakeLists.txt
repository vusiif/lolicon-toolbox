add_library(ImageCommon STATIC
    ImageIoHelpers.h
    ImageIoHelpers.cpp
)
target_include_directories(ImageCommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ImageCommon PUBLIC Qt6::Core Qt6::Gui)
