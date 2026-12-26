# ac1 - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(ac1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(generated/rexglue.cmake)

# Sources
set(AC1_SOURCES
    src/main.cpp
)

if(WIN32)
    add_executable(ac1 WIN32 ${AC1_SOURCES})
else()
    add_executable(ac1 ${AC1_SOURCES})
endif()

if(REXGLUE_PLATFORM_SWITCH)
    rexglue_setup_target(ac1 GPU_PLUGINS xenos)
else()
    rexglue_setup_target(ac1)
endif()

# Enable SSSE3 for the x86-64 host runtime.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    target_compile_options(rexcore PRIVATE -mssse3)
endif()

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    target_compile_options(rexaudio PRIVATE -mssse3)
endif()

# Nintendo Switch build
if(REXGLUE_PLATFORM_SWITCH)
    rexglue_switch_add_deko3d(ac1)

    set(AC1_NRO_ICON_ARGS "")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/branding/icon.jpg")
        set(AC1_NRO_ICON_ARGS
            ICON "${CMAKE_CURRENT_SOURCE_DIR}/branding/icon.jpg")
    endif()

    rexglue_switch_add_nro(ac1
        NAME "AC1-NX"
        AUTHOR "themperr0r"
        VERSION "0.1.1"
        ${AC1_NRO_ICON_ARGS})
endif()

if(REXGLUE_PLATFORM_SWITCH)
    target_sources(ac1 PRIVATE
        src/gpu/ac1_graphics_system.cpp
        src/gpu/ac1_command_processor.cpp
    )
endif()

if(REXGLUE_PLATFORM_SWITCH)
    target_sources(ac1 PRIVATE
        src/gpu/translator/ac1_translator.cpp
    )

    target_include_directories(ac1 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/xenos-translator
    )
endif()
