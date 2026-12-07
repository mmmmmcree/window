# Per-library identity and platform-independent file lists. Consumers select BUILD_SHARED_LIBS.
set(lib_name window)
set(lib_package LCFWindow)
set(lib_version 0.1.0)
set(lib_cxx_standard 23)
set(lib_header_only OFF)
set(lib_namespace "")
set(lib_option_prefix "")

file(GLOB_RECURSE lib_headers CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/${lib_name}/*.h")

set(lib_sources
    src/display.cpp
    src/error.cpp
    src/window.cpp
)

set(lib_module_files modules/window.cppm)
set(lib_module_name lcf.window)
set(lib_test_header window/window.h)
