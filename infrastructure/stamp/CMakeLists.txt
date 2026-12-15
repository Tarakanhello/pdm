add_library(stamp STATIC
	onnx_stamp_recognizer.h
	onnx_stamp_recognizer.cpp
)

add_subdirectory(image)
add_subdirectory(ocr)
add_subdirectory(parsing)
add_subdirectory(utils)

target_include_directories(stamp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(stamp
	PUBLIC
	        shared
	PRIVATE
	        stamp_image
		stamp_ocr
		stamp_parsing
		stamp_utils
		rapidocr
		utilities
)

