add_library(stamp_ocr STATIC
    stamp_text_box.h
    stamp_text_detector.h
    stamp_text_detector.cpp
    stamp_text_recognizer.h
    stamp_text_recognizer.cpp
    stamp_ocr_engine.h
    stamp_ocr_engine.cpp
)

target_include_directories(stamp_ocr PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(stamp_ocr
    PRIVATE
        rapidocr
        shared
)
