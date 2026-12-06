# Library-private compilation settings; keep OS headers strictly out of public headers.
if(WIN32)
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
    find_package(Threads REQUIRED)
    target_link_libraries(${lib_target} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endif()

target_compile_options(${lib_target} PRIVATE
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/W4;/utf-8>"
    "$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>:-Wall;-Wextra>"
)
