add_library(stamp_utils STATIC
    stamp_text_utils.h
    stamp_text_utils.cpp
)

target_include_directories(stamp_utils PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
