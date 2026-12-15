add_library(stamp_parsing INTERFACE)

target_include_directories(stamp_parsing INTERFACE
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
	$<INSTALL_INTERFACE:include>
)
