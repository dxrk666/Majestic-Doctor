cmake_minimum_required(VERSION 3.20)

project(MajesticDoctor
    VERSION 1.0.0
    DESCRIPTION "Autonomous read-only diagnostics utility for GTA V Legacy and Majestic RP"
    LANGUAGES CXX
)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Majestic Doctor targets Windows x64 with MSVC.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Majestic Doctor requires an x64 target architecture.")
endif()

# Enforce static CRT (/MT in Release, /MTd in Debug) across all targets
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MAJESTIC_DOCTOR_BUILD_TESTS "Build unit tests for Majestic Doctor core" ON)
option(MAJESTIC_DOCTOR_ENABLE_ANALYZE "Enable MSVC /analyze static analysis on project targets" OFF)

# Fetch Dear ImGui (pinned stable release)
include(FetchContent)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.9b
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(imgui)

# Third-party Dear ImGui static library (built with /MT, /guard:cf, /GS, /sdl, without /analyze noise)
add_library(imgui_lib STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp"
)
target_include_directories(imgui_lib PUBLIC
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
)
target_compile_definitions(imgui_lib PUBLIC
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    IMGUI_DISABLE_DEMO_WINDOWS
)
target_compile_options(imgui_lib PRIVATE
    /W0
    /GS
    /sdl
    /guard:cf
    /utf-8
    /EHsc
)

# Common hardening options for our own C++20 targets
set(MAJESTIC_COMPILE_OPTIONS
    /W4
    /GS
    /sdl
    /guard:cf
    /utf-8
    /EHsc
    /permissive-
    /Zc:__cplusplus
)

if(MAJESTIC_DOCTOR_ENABLE_ANALYZE)
    list(APPEND MAJESTIC_COMPILE_OPTIONS /analyze /analyze:external- /external:anglebrackets /external:W0)
endif()

set(MAJESTIC_LINK_OPTIONS
    /GUARD:CF
    /DYNAMICBASE
    /HIGHENTROPYVA
    /NXCOMPAT
    /CETCOMPAT
    /Brepro
    /DEPENDENTLOADFLAG:0x800
    /INCREMENTAL:NO
)

# Pure C++20 diagnostic core library (ZERO ImGui / D3D11 dependencies)
add_library(majestic_doctor_core STATIC
    src/core/text_utils.cpp
    src/core/json_parser.cpp
    src/core/xml_parser.cpp
    src/core/path_discovery.cpp
    src/core/path_integrity_checker.cpp
    src/core/mods_checker.cpp
    src/core/settings_checker.cpp
    src/core/logs_checker.cpp
    src/core/system_checker.cpp
    src/core/report_sanitizer.cpp
    src/core/report_formatter.cpp
    src/core/diagnostic_engine.cpp
)
target_include_directories(majestic_doctor_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_definitions(majestic_doctor_core PUBLIC
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    MAJESTIC_DOCTOR_VERSION="${PROJECT_VERSION}"
)
target_compile_options(majestic_doctor_core PRIVATE ${MAJESTIC_COMPILE_OPTIONS})
target_link_libraries(majestic_doctor_core PUBLIC
    dxgi
    shell32
    ole32
    advapi32
    version
)

# Self-contained Win32 + D3D11 + Dear ImGui application
add_executable(Majestic_Doctor WIN32
    src/app/main.cpp
    src/app/theme.cpp
    src/app/win_dialogs.cpp
    src/app/doctor_ui.cpp
    src/app/app.rc
)
target_include_directories(Majestic_Doctor PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_include_directories(Majestic_Doctor SYSTEM PRIVATE
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
)
target_compile_options(Majestic_Doctor PRIVATE ${MAJESTIC_COMPILE_OPTIONS})
target_link_options(Majestic_Doctor PRIVATE ${MAJESTIC_LINK_OPTIONS} /MANIFEST:NO)
target_link_libraries(Majestic_Doctor PRIVATE
    majestic_doctor_core
    imgui_lib
    d3d11
    dxgi
    dwmapi
    shell32
    ole32
    user32
    gdi32
)

# Ensure manifest is embedded cleanly alongside VS manifest tool
set_target_properties(Majestic_Doctor PROPERTIES
    OUTPUT_NAME "Majestic_Doctor"
)

if(MAJESTIC_DOCTOR_BUILD_TESTS)
    enable_testing()
    add_executable(test_doctor_core
        tests/test_doctor_core.cpp
    )
    target_compile_options(test_doctor_core PRIVATE ${MAJESTIC_COMPILE_OPTIONS})
    target_link_options(test_doctor_core PRIVATE ${MAJESTIC_LINK_OPTIONS})
    target_link_libraries(test_doctor_core PRIVATE
        majestic_doctor_core
    )
    add_test(NAME test_doctor_core COMMAND test_doctor_core)
endif()
