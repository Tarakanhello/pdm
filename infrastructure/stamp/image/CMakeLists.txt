add_library(image STATIC
	image.h
	image.cpp
	stamp_image_preparer.h
	stamp_corner_detector.h
	stamp_corner_detector.cpp
	stamp_image_preparer.cpp
	mat_image_writer.h
	mat_image_writer.cpp)

target_include_directories(image PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(image
	PUBLIC
	        shared
	PRIVATE
	        stb
		stb_image_resize
		rapidocr
		utilities
)
