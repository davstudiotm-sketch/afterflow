cmake_minimum_required(VERSION 3.29)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (APPLE)
    if ("${CMAKE_SYSTEM_NAME}" STREQUAL "iOS" OR IOS)
        set(CMAKE_OSX_ARCHITECTURES "arm64")
    else()
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
    endif()
endif()
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(Afterflow VERSION 4.0.2)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

add_library(${PROJECT_NAME} SHARED ${SOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

set_target_properties(${PROJECT_NAME} PROPERTIES CXX_SCAN_FOR_MODULES OFF)

if (CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(${PROJECT_NAME} PRIVATE /bigobj /Gy /utf-8)
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})

if (GEODE_VERSION VERSION_LESS 6.0.0)
    message(STATUS "Afterflow: building against the legacy Geode ${GEODE_VERSION} api")
    target_compile_definitions(${PROJECT_NAME} PRIVATE AFTERFLOW_LEGACY_GEODE=1)

    if (TARGET GeodeBindings)
        if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(GeodeBindings PRIVATE
                "SHELL:-Xclang -include -Xclang fmod.hpp")
        else()
            target_compile_options(GeodeBindings PRIVATE "/FI\"fmod.hpp\"")
        endif()
    endif()
endif()

if ("${CMAKE_SYSTEM_NAME}" STREQUAL "iOS" OR IOS)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND codesign --force --sign - "$<TARGET_FILE:${PROJECT_NAME}>"
        VERBATIM
    )
endif()
option(AFTERFLOW_PURGE_UNZIPPED "Clear Geode's extracted-mod cache after each build" ON)

if (AFTERFLOW_PURGE_UNZIPPED AND WIN32)
    set(AFTERFLOW_PURGE_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tools/purge-unzipped.ps1")
    if (EXISTS "${AFTERFLOW_PURGE_SCRIPT}")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                    -File "${AFTERFLOW_PURGE_SCRIPT}"
            COMMENT "Clearing Geode extracted-mod cache (after.dav)"
            VERBATIM
        )
    endif()
endif()
