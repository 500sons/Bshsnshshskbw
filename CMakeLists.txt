cmake_minimum_required(VERSION 3.21)

project(AIEditor VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

if(NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR
        "Unable to find Geode SDK! "
        "Please define GEODE_SDK environment variable."
    )
endif()

set(GEODE_SDK "$ENV{GEODE_SDK}")

if(NOT EXISTS "${GEODE_SDK}/CMakeLists.txt")
    message(FATAL_ERROR
        "Invalid Geode SDK path: ${GEODE_SDK}"
    )
endif()

message(STATUS "Found Geode SDK: ${GEODE_SDK}")

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

if(NOT SOURCES)
    message(FATAL_ERROR "No source files found in src/")
endif()

add_library(${PROJECT_NAME} SHARED ${SOURCES})

add_subdirectory(
    "${GEODE_SDK}"
    "${CMAKE_CURRENT_BINARY_DIR}/geode"
)

setup_geode_mod(${PROJECT_NAME})
