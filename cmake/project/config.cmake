# Per-library identity and explicit file lists. Consumers select BUILD_SHARED_LIBS.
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

if(WIN32)
    list(APPEND lib_sources
        src/platform/win32/win32_display.cpp
        src/platform/win32/win32_window.cpp
    )
elseif(APPLE)
    list(APPEND lib_sources src/platform/macos/platform_macos.mm)
elseif(UNIX)
    list(APPEND lib_sources
        src/platform/linux/linux_dispatch.cpp
        src/platform/linux/wayland_loader.cpp
        src/platform/linux/wayland_backend.cpp
        src/platform/linux/xcb_loader.cpp
        src/platform/linux/xcb_backend.cpp
    )
else()
    message(FATAL_ERROR "Unsupported platform for lcf::win.")
endif()

set(lib_module_files modules/window.cppm)
set(lib_module_name lcf.window)
set(lib_test_header window/window.h)
