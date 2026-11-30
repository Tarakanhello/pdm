find_package(
    Qt6 REQUIRED COMPONENTS Widgets
)

qt_standard_project_setup()

qt_add_executable(
    pdm-gui
    main_window.h
    main.cpp
    main_window.cpp
)

target_link_libraries(pdm-gui PRIVATE
    Qt6::Widgets
)

set_target_properties(pdm-gui PROPERTIES
    WIN32_EXECUTABLE ON
)


