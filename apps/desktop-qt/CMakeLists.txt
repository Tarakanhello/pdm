find_package(
    Qt6 REQUIRED COMPONENTS Widgets
)

qt_standard_project_setup()

qt_add_executable(desktop-qt
    rename_window.h
    main.cpp
    rename_window.cpp
)

target_link_libraries(desktop-qt PRIVATE
    Qt6::Widgets
    composition
    shared
    utilities
)

set_target_properties(desktop-qt PROPERTIES
    WIN32_EXECUTABLE ON
)


