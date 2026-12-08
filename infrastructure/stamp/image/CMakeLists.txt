add_library(image STATIC
	image.h
	image.cpp)

target_include_directories(image PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(image
	PUBLIC
	        shared
	PRIVATE
	        stb
		stb_image_resize
		utilities
)
