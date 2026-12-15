cmake_minimum_required(VERSION 3.16)
project(encodings LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

file(GLOB_RECURSE ENCODINGS_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")

if(ENCODINGS_SOURCES)
  add_library(encodings STATIC ${ENCODINGS_SOURCES})
  target_include_directories(encodings
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
  )
else()
  message(STATUS "No encodings C sources found in src/; library target will be added when sources are available")
endif()
