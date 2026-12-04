cmake_minimum_required(VERSION 3.20)

project(obs-dual-program VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

add_compile_definitions(
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
    _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
)

find_package(Qt6 COMPONENTS Core Widgets Gui Network REQUIRED)
set(QT_TARGET_LIBS Qt6::Core Qt6::Widgets Qt6::Gui Qt6::Network)

if(DEFINED ENV{OBS_SRC_DIR})
    set(OBS_SRC_DIR $ENV{OBS_SRC_DIR})
elseif(NOT DEFINED OBS_SRC_DIR)
    set(OBS_SRC_DIR "C:/obs-studio-src")
endif()

if(DEFINED ENV{OBS_BIN_DIR})
    set(OBS_BIN_DIR $ENV{OBS_BIN_DIR})
elseif(NOT DEFINED OBS_BIN_DIR)
    set(OBS_BIN_DIR "C:/obs-studio-bin/bin/64bit")
endif()

find_package(libobs QUIET)
find_package(obs-frontend-api QUIET)

set(PLUGIN_SOURCES
    src/plugin-main.cpp
    src/core/dual-program-manager.h
    src/core/dual-program-manager.cpp
    src/core/program-bus.h
    src/core/program-bus.cpp
    src/core/dsk-engine.h
    src/core/dsk-engine.cpp
    src/core/shared-pool.h
    src/core/shared-pool.cpp
    src/core/output-router.h
    src/core/output-router.cpp
    src/core/dual-bus-source.h
    src/core/dual-bus-source.cpp
    src/ulanzi/ulanzi-d200-hid.h
    src/ulanzi/ulanzi-d200-hid.cpp
    src/ulanzi/ulanzi-ws-bridge.h
    src/ulanzi/ulanzi-ws-bridge.cpp
    src/ulanzi/zip-mini.h
    src/ui/dual-program-dock.h
    src/ui/dual-program-dock.cpp
    src/ui/obs-display-widget.h
    src/ui/obs-display-widget.cpp
    src/ui/dsk-panel.h
    src/ui/dsk-panel.cpp
    src/ui/ulanzi-panel.h
    src/ui/ulanzi-panel.cpp
)

add_library(obs-dual-program MODULE ${PLUGIN_SOURCES})

target_include_directories(obs-dual-program PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ulanzi
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
)

if(TARGET OBS::libobs)
    target_link_libraries(obs-dual-program PRIVATE
        OBS::libobs
        OBS::obs-frontend-api
        ${QT_TARGET_LIBS}
    )
else()
    target_include_directories(obs-dual-program PRIVATE
        "${OBS_SRC_DIR}/libobs"
        "${OBS_SRC_DIR}/UI/obs-frontend-api"
    )

    if(WIN32)
        find_library(OBS_LIB NAMES obs obs.lib PATHS "${OBS_BIN_DIR}" "${OBS_SRC_DIR}/build/libobs/Release")
        find_library(OBS_FRONTEND_LIB NAMES obs-frontend-api obs-frontend-api.lib PATHS "${OBS_BIN_DIR}" "${OBS_SRC_DIR}/build/UI/obs-frontend-api/Release")

        target_link_libraries(obs-dual-program PRIVATE
            ${OBS_LIB}
            ${OBS_FRONTEND_LIB}
            ${QT_TARGET_LIBS}
        )
    endif()
endif()

if(WIN32)
    target_link_libraries(obs-dual-program PRIVATE
        hid
        setupapi
        ws2_32
        dxgi
    )
    set_target_properties(obs-dual-program PROPERTIES
        PREFIX ""
        SUFFIX ".dll"
    )
endif()
