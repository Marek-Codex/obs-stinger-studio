cmake_minimum_required(VERSION 3.24)
project(obs-stinger-studio VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

set(OBS_DEPS_DIR "${CMAKE_SOURCE_DIR}/.deps/obs" CACHE PATH "OBS 33 headers and import libs")
set(QT6_DEPS_DIR "${CMAKE_SOURCE_DIR}/.deps/qt6" CACHE PATH "OBS Qt6 6.11.1 directory")
set(RUST_STATIC_LIB "${CMAKE_SOURCE_DIR}/target/x86_64-pc-windows-msvc/release/obs_stinger_ffi.lib" CACHE FILEPATH "Rust staticlib")

# Qt6 (Core, Gui, Widgets only — zero Qt6Svg.dll!)
list(APPEND CMAKE_PREFIX_PATH "${QT6_DEPS_DIR}")
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
set(CMAKE_AUTOMOC ON)

add_library(obs-stinger-studio MODULE
    ui/StingerTransition.cpp
    ui/StingerRenderer.cpp
    ui/StingerPreview.cpp
    ui/StingerFonts.cpp
    ui/StudioWidgets.cpp
    ui/StingerStudioDialog.cpp
    ui/module_entry.cpp
)

target_include_directories(obs-stinger-studio PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/ui"
    "${OBS_DEPS_DIR}/include"
)

if(MSVC)
    target_compile_options(obs-stinger-studio PRIVATE /W3 /permissive- /utf-8 /EHsc)
    target_link_options(obs-stinger-studio PRIVATE
        /NODEFAULTLIB:LIBCMT
        /NODEFAULTLIB:LIBCMTD
    )
endif()

target_link_libraries(obs-stinger-studio PRIVATE
    "${RUST_STATIC_LIB}"
    "${OBS_DEPS_DIR}/lib/obs.lib"
    "${OBS_DEPS_DIR}/lib/obs-frontend-api.lib"
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    winmm
    winhttp
    ws2_32
    userenv
    bcrypt
    ntdll
    advapi32
    gdi32
    shell32
    synchronization
)

set_target_properties(obs-stinger-studio PROPERTIES
    OUTPUT_NAME "obs-stinger-studio"
    PREFIX ""
)

# Developer tool (not shipped): drives the real shader outside OBS. See tools/stinger_render.cpp.
add_executable(stinger_render EXCLUDE_FROM_ALL
    tools/stinger_render.cpp
    ui/StingerTransition.cpp
    ui/StingerRenderer.cpp
    ui/StingerPreview.cpp
    ui/StingerFonts.cpp
    ui/StudioWidgets.cpp
    ui/StingerStudioDialog.cpp
)
target_compile_definitions(stinger_render PRIVATE
    STINGER_EFFECT_PATH="${CMAKE_SOURCE_DIR}/data/effects/stinger_studio.effect")
get_target_property(STINGER_INCLUDES obs-stinger-studio INCLUDE_DIRECTORIES)
get_target_property(STINGER_LIBS obs-stinger-studio LINK_LIBRARIES)
target_include_directories(stinger_render PRIVATE ${STINGER_INCLUDES})
target_link_libraries(stinger_render PRIVATE ${STINGER_LIBS})
target_compile_options(stinger_render PRIVATE /W3 /permissive- /utf-8 /EHsc)
