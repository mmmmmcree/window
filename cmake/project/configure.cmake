# Library-private platform sources and compilation settings; keep OS headers strictly out of public headers.
if(WIN32)
    target_sources(${lib_target} PRIVATE
        src/platform/win32/win32_display.cpp
        src/platform/win32/win32_window.cpp
    )
    target_compile_definitions(${lib_target} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        UNICODE
        _UNICODE
    )
    target_link_libraries(${lib_target} PRIVATE
        user32
        gdi32
    )
elseif(APPLE)
    target_sources(${lib_target} PRIVATE
        src/platform/macos/platform_macos.mm
    )
    find_package(Threads REQUIRED)
    target_link_libraries(${lib_target} PRIVATE
        Threads::Threads
        "-framework Cocoa"
        "-framework QuartzCore"
        "-framework CoreGraphics"
    )
    target_compile_options(${lib_target} PRIVATE
        "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc;-Wall;-Wextra>"
    )
    set_target_properties(${lib_target} PROPERTIES
        OBJCXX_STANDARD ${lib_cxx_standard}
        OBJCXX_STANDARD_REQUIRED ON
        OBJCXX_EXTENSIONS OFF
    )
elseif(UNIX)
    target_sources(${lib_target} PRIVATE
        src/platform/linux/linux_dispatch.cpp
        src/platform/linux/wayland_loader.cpp
        src/platform/linux/wayland_backend.cpp
        src/platform/linux/xcb_loader.cpp
        src/platform/linux/xcb_backend.cpp
    )
    find_package(Threads REQUIRED)
    target_link_libraries(${lib_target} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
else()
    message(FATAL_ERROR "Unsupported platform for lcf::win.")
endif()

target_compile_options(${lib_target} PRIVATE
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/W4;/utf-8>"
    "$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>:-Wall;-Wextra>"
)
