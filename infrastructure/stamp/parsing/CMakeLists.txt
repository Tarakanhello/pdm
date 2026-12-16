add_library(stamp_parsing INTERFACE
	stamp_form.h
)


target_include_directories(stamp_parsing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
