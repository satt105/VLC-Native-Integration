cmake_minimum_required(VERSION 3.28)

project(vlc-native-integration
    VERSION 1.0.0
    DESCRIPTION "Windows native integration for VLC media player"
    LANGUAGES CXX RC)

if(NOT MSVC)
    message(FATAL_ERROR "This plugin needs MSVC (or clang-cl): C++/WinRT does not build with MinGW.")
endif()

set(PLUGIN_SHORTNAME "winintegration" CACHE STRING "VLC module name; also the prefix of its settings")
set(_build_id "local")
if(DEFINED ENV{PLUGIN_BUILD_ID} AND NOT "$ENV{PLUGIN_BUILD_ID}" STREQUAL "")
    string(SUBSTRING "$ENV{PLUGIN_BUILD_ID}" 0 12 _build_id)
endif()
set(PLUGIN_BUILD_ID "${_build_id}" CACHE STRING "Build identifier shown in diagnostics")
option(VNI_SANITIZE "Build with AddressSanitizer" OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT: no Visual C++ redistributable to install.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

add_library(vni_options INTERFACE)
target_compile_options(vni_options INTERFACE
    /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /sdl /bigobj
    /external:anglebrackets /external:W0
    $<$<NOT:$<CONFIG:Debug>>:/Gy /Oi>)
target_compile_definitions(vni_options INTERFACE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE
    _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A000002)

if(VNI_SANITIZE)
    target_compile_options(vni_options INTERFACE /fsanitize=address)
    target_link_options(vni_options INTERFACE /INFERASANLIBS /INCREMENTAL:NO)
endif()

include(cmake/VlcSdk.cmake)

configure_file(src/plugin_info.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/plugin_info.h" @ONLY)

add_library(vni_core STATIC
    src/core/player_model.cpp
    src/core/taskbar_progress.cpp)
target_include_directories(vni_core PUBLIC src)
target_link_libraries(vni_core PUBLIC vni_options)

add_library(vni_windows STATIC
    src/windows/exception_message.cpp
    src/windows/host_icon.cpp
    src/windows/host_window.cpp
    src/windows/integration_host.cpp
    src/windows/player_window.cpp
    src/windows/smtc_sink.cpp
    src/windows/taskbar_sink.cpp
    src/windows/ui_language.cpp
    src/windows/video_thumbnail.cpp)
target_include_directories(vni_windows PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(vni_windows PUBLIC vni_core PRIVATE windowsapp shcore shlwapi ole32 user32 windowscodecs)

foreach(gen IN ITEMS 3 4)
    add_library(vni_vlc${gen} OBJECT src/vlc/vlc${gen}_plugin.cpp)
    target_link_libraries(vni_vlc${gen} PRIVATE vni_windows vlc::sdk${gen})
endforeach()

set(PLUGIN_TARGET_NAME "lib${PLUGIN_SHORTNAME}_plugin")

add_library(plugin SHARED
    src/vlc/delayload.cpp
    src/plugin.rc
    $<TARGET_OBJECTS:vni_vlc3>
    $<TARGET_OBJECTS:vni_vlc4>)
set_target_properties(plugin PROPERTIES OUTPUT_NAME "${PLUGIN_TARGET_NAME}" PREFIX "")
target_include_directories(plugin PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(plugin PRIVATE vni_windows vlc::libs delayimp version)
target_link_options(plugin PRIVATE
    /DELAYLOAD:libvlccore.dll /DELAYLOAD:libvlc.dll
    $<$<NOT:$<CONFIG:Debug>>:/OPT:REF /OPT:ICF /INCREMENTAL:NO>
    $<$<STREQUAL:${CMAKE_CXX_COMPILER_ARCHITECTURE_ID},X86>:/SAFESEH>)

install(TARGETS plugin RUNTIME DESTINATION plugins/misc)
install(FILES $<TARGET_PDB_FILE:plugin> DESTINATION plugins/misc OPTIONAL)
