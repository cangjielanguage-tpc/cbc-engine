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
    PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>" "$<INSTALL_INTERFACE:include>"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
  )
  add_library(CBC::encodings ALIAS encodings)
  install(TARGETS encodings EXPORT CbcEncodingsTargets ARCHIVE DESTINATION lib)
  install(FILES include/cbc.h DESTINATION include)
  install(EXPORT CbcEncodingsTargets NAMESPACE CBC:: DESTINATION lib/cmake/CbcEncodings)
else()
  message(STATUS "No encodings C sources found in src/; library target will be added when sources are available")
endif()

option(ENCODINGS_BUILD_TESTS "Build standalone expression tests" OFF)
if(ENCODINGS_BUILD_TESTS)
  enable_language(CXX)
  enable_testing()
  include(FetchContent)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  )
  FetchContent_MakeAvailable(googletest)
  add_subdirectory(test)
endif()
