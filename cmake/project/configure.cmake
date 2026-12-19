# Library-private platform sources and compilation settings; keep OS headers strictly out of public headers.
block(PROPAGATE lib_package_dependencies)
    if(WIN32)
        set(_platform_dir win32)
        file(GLOB_RECURSE _platform_sources CONFIGURE_DEPENDS
            RELATIVE "${lib_root}"
            "${lib_root}/src/platform/win32/*.cpp")
        target_sources(${lib_target} PRIVATE ${_platform_sources})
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
        set(_platform_dir macos)
        file(GLOB_RECURSE _platform_sources CONFIGURE_DEPENDS
            RELATIVE "${lib_root}"
            "${lib_root}/src/platform/macos/*.cpp"
            "${lib_root}/src/platform/macos/*.mm")
        target_sources(${lib_target} PRIVATE ${_platform_sources})
        find_package(Threads REQUIRED)
        target_link_libraries(${lib_target} PRIVATE
            Threads::Threads
            "-framework Cocoa"
            "-framework QuartzCore"
            "-framework CoreGraphics"
        )
        string(APPEND lib_package_dependencies "find_dependency(Threads)\n")
        target_compile_options(${lib_target} PRIVATE
            "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc;-Wall;-Wextra>"
        )
        set_target_properties(${lib_target} PROPERTIES
            OBJCXX_STANDARD ${lib_cxx_standard}
            OBJCXX_STANDARD_REQUIRED ON
            OBJCXX_EXTENSIONS OFF
        )
    elseif(UNIX)
        set(_platform_dir linux)
        file(GLOB_RECURSE _platform_sources CONFIGURE_DEPENDS
            RELATIVE "${lib_root}"
            "${lib_root}/src/platform/linux/*.cpp")
        target_sources(${lib_target} PRIVATE ${_platform_sources})
        find_package(Threads REQUIRED)
        target_link_libraries(${lib_target} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
        string(APPEND lib_package_dependencies "find_dependency(Threads)\n")
    else()
        message(FATAL_ERROR "Unsupported platform for lcf::win.")
    endif()

    file(GLOB_RECURSE _platform_headers CONFIGURE_DEPENDS
        RELATIVE "${lib_root}"
        "${lib_root}/include/${lib_name}/platform/${_platform_dir}/*.h")
    target_sources(${lib_target} PUBLIC
        FILE_SET HEADERS BASE_DIRS include FILES ${_platform_headers})

    set(_generated_platform_headers)
    foreach(_platform_header IN ITEMS options.h WindowHandle.h)
        set(_generated_header "${CMAKE_CURRENT_BINARY_DIR}/include/${lib_name}/platform/${_platform_header}")
        configure_file(
            "${lib_root}/cmake/project/platform_forward.h.in"
            "${_generated_header}"
            @ONLY)
        list(APPEND _generated_platform_headers "${_generated_header}")
    endforeach()
    target_sources(${lib_target} PUBLIC
        FILE_SET HEADERS BASE_DIRS "${CMAKE_CURRENT_BINARY_DIR}/include" FILES ${_generated_platform_headers})
endblock()
