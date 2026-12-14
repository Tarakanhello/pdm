add_library(spamp_parsing INTERFACE)

target_include_directories(spamp_parsing INTERFACE
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
	$<INSTALL_INTERFACE:include>
)
