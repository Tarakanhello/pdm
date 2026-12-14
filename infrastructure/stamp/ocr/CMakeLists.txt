add_library(stamp_ocr STATIC
    text_box.h
    text_detector.h
    text_detector.cpp
)

target_include_directories(stamp_ocr PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(stamp_ocr
    PRIVATE
        rapidocr
        shared
)
