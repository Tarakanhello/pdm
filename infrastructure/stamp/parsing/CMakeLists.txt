add_library(stamp_parsing STATIC
	stamp_form.h
	stamp_decimal_number_parser.h
	stamp_decimal_number_parser.cpp
)


target_include_directories(stamp_parsing PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(stamp_parsing
	PUBLIC
	        shared
		stamp_ocr
	PRIVATE
	        rapidocr
		stamp_utils
)
