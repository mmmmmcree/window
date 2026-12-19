# Per-library identity. Leave lib_headers / lib_sources empty for automatic discovery.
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
list(FILTER lib_headers EXCLUDE REGEX "^include/${lib_name}/platform/")
set(lib_sources)
set(lib_source_exclude_regex "^src/platform/")
set(lib_module_files modules/window.cppm)
set(lib_module_name lcf.window)
set(lib_test_header window/Display.h)
set(lib_apple_languages OBJCXX)
