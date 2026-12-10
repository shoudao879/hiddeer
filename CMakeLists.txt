cmake_minimum_required(VERSION 3.20)

project(Hiddeer VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(Hiddeer WIN32
    src/main.cpp
    src/desktop_controller.cpp
    src/mouse_hook.cpp
    src/persistence.cpp
    src/tray_icon.cpp
)

target_include_directories(Hiddeer PRIVATE src)

target_compile_definitions(Hiddeer PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(Hiddeer PRIVATE
    user32
    gdi32
    shell32
    advapi32
)

if(MSVC)
    set_property(TARGET Hiddeer PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    string(REPLACE "/O2" "/O1" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
    target_compile_options(Hiddeer PRIVATE
        /W4
        /WX
        /permissive-
        /utf-8
        $<$<CONFIG:Release>:/GL>
    )
    target_link_options(Hiddeer PRIVATE
        $<$<CONFIG:Release>:/LTCG>
        $<$<CONFIG:Release>:/INCREMENTAL:NO>
        $<$<CONFIG:Release>:/OPT:REF>
        $<$<CONFIG:Release>:/OPT:ICF>
    )
endif()

enable_testing()

add_executable(hiddeer_tests
    tests/state_machine_test.cpp
)
target_include_directories(hiddeer_tests PRIVATE src)
target_compile_definitions(hiddeer_tests PRIVATE UNICODE _UNICODE)
if(MSVC)
    target_compile_options(hiddeer_tests PRIVATE /W4 /WX /permissive- /utf-8)
endif()
add_test(NAME state_machine_test COMMAND hiddeer_tests)
