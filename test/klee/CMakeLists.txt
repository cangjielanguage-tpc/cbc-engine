# KLEE-based compilation and cache: *.cpp -> *.bc

cmake_minimum_required(VERSION 3.20)
project(cbc_klee_core LANGUAGES C CXX)

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

set(CBC_KLEE_HOME "" CACHE PATH "KLEE bundle root")
if(NOT CBC_KLEE_HOME)
  message(FATAL_ERROR "CBC_KLEE_HOME is empty")
endif()

# Compatibility: every check must be supported both by klee clang and libkleeUBSan runtime
# Intentionally absent:
#   unsigned-integer-overflow  -- not UB
#   implicit-conversion        -- not UB
#   float-divide-by-zero       -- not UB
#   vptr                       -- no-rtti
#   alignment-assumption       -- we do not use __builtin_assume_aligned/align_value
#   object-size                -- no effect at -O0
set(SANITIZE_CHECKS
  signed-integer-overflow
  integer-divide-by-zero
  shift
  float-cast-overflow
  array-bounds
  alignment
  null
  pointer-overflow
  bool
  enum
  unreachable
  return
  vla-bound
  builtin
  nonnull-attribute
  returns-nonnull-attribute
  nullability
  function)
list(JOIN SANITIZE_CHECKS "," SANITIZE_CHECKS_CSV)

set(TARGET_TRIPLE x86_64-unknown-linux-gnu)

set(KLEE_FLAGS_COMMON
  -O0
  -g
  -UNDEBUG
  -mf16c
  --target=${TARGET_TRIPLE}
  -I${ROOT}/src
  -I${ROOT}/test/klee/headers
  -I${ROOT}/test/klee/virtualization
  -fsanitize=${SANITIZE_CHECKS_CSV}
  -fno-sanitize-recover=all)

set(KLEE_CPP_FLAGS ${KLEE_FLAGS_COMMON}
  -std=c++17
  -Wno-c++20-extensions
  -fno-exceptions
  -fno-rtti
  -fno-threadsafe-statics
  -Dthread_local=static
  -DCBC_ENGINE_LOG_LEVEL=5
  -DCBC_ENGINE_ENABLE_ISA_FORMATTING=1
  -nostdinc++
  -isystem ${CBC_KLEE_HOME}/libcxx/include/c++/v1
  -isystem ${CBC_KLEE_HOME}/libcxx/include/${TARGET_TRIPLE}/c++/v1)

file(GLOB_RECURSE core_sources RELATIVE "${ROOT}" "${ROOT}/src/*.cpp")
# KLEE cannot model this sources (yet)
list(FILTER core_sources EXCLUDE REGEX "^src/runtimesupport/")

file(GLOB mock_sources RELATIVE "${ROOT}" "${ROOT}/test/mock/*.cpp")

set(sources ${mock_sources} ${core_sources})

file(GLOB_RECURSE test_sources RELATIVE "${ROOT}" "${ROOT}/test/symbolic/*.cpp")
file(GLOB virtualization_sources RELATIVE "${ROOT}" "${ROOT}/test/klee/virtualization/*.c")
file(GLOB negative_test_sources RELATIVE "${ROOT}" "${ROOT}/test/klee/negative-tests/*.cpp")

set(bc_dir "${CMAKE_BINARY_DIR}/bc")

# One .bc and .d per source
function(bc_compile bc_var compiler flags source_suffix bc_dir rel)
  string(REGEX REPLACE "${source_suffix}$" ".bc" bc_rel "${rel}")
  set(bc "${bc_dir}/${bc_rel}")
  add_custom_command(OUTPUT "${bc}"
    COMMAND "${compiler}" ${flags} -MD -MF "${bc}.d"
            -emit-llvm -c "${ROOT}/${rel}" -o "${bc}"
    DEPFILE "${bc}.d"
    DEPENDS "${ROOT}/${rel}"
    VERBATIM)
  set(${bc_var} "${bc}" PARENT_SCOPE)
endfunction()

set(closure_objects "")
foreach(rel IN LISTS sources)
  bc_compile(bc "${CMAKE_CXX_COMPILER}" "${KLEE_CPP_FLAGS}" "\\.cpp" "${bc_dir}" "${rel}")
  list(APPEND closure_objects "${bc}")
endforeach()

foreach(rel IN LISTS virtualization_sources)
  bc_compile(bc "${CMAKE_C_COMPILER}" "${KLEE_FLAGS_COMMON}" "\\.c" "${bc_dir}" "${rel}")
  list(APPEND closure_objects "${bc}")
endforeach()

# KLEE entry point: linked into every module (the ordinary build gets main from gtest_main)
bc_compile(bc "${CMAKE_CXX_COMPILER}" "${KLEE_CPP_FLAGS}" "\\.cpp" "${bc_dir}"
           "test/klee/virtualization/klee_main.cpp")

list(APPEND closure_objects "${bc}")

# Create self-contained .bc module for each independent test
# Prune it (KLEE fails to load debug info, works slow on large bitcode bundles)
# CMake invalidates the module whenever any input .bc changes
set(module_objects "")
foreach(rel IN LISTS test_sources negative_test_sources)
  bc_compile(raw "${CMAKE_CXX_COMPILER}" "${KLEE_CPP_FLAGS}" "\\.cpp" "${bc_dir}" "${rel}")
  string(REGEX REPLACE "\\.cpp$" ".bc" bc_rel "${rel}")
  set(module "${bc_dir}/module/${bc_rel}")
  add_custom_command(OUTPUT "${module}"
    COMMAND "${CBC_KLEE_HOME}/llvm/bin/llvm-link" "${raw}" ${closure_objects} -o "${module}.unpruned"
    COMMAND "${CBC_KLEE_HOME}/llvm/bin/opt" -strip-debug -passes=internalize,globaldce
            -internalize-public-api-list=main,ioctl "${module}.unpruned" -o "${module}"
    DEPENDS "${raw}" ${closure_objects}
    VERBATIM)
  list(APPEND module_objects "${module}")
endforeach()

# Preprocessed test sources (clang -E): comments stripped, SUITE_INPUT inlined
set(pp_objects "")
foreach(rel IN LISTS test_sources)
  string(REGEX REPLACE "\\.cpp$" ".ii" pp_rel "${rel}")
  set(pp "${bc_dir}/pp/${pp_rel}")
  add_custom_command(OUTPUT "${pp}"
    COMMAND "${CMAKE_CXX_COMPILER}" ${KLEE_CPP_FLAGS} -E -MD -MF "${pp}.d"
            -o "${pp}" "${ROOT}/${rel}"
    DEPFILE "${pp}.d"
    DEPENDS "${ROOT}/${rel}"
    VERBATIM)
  list(APPEND pp_objects "${pp}")
endforeach()

add_custom_target(core_bc ALL DEPENDS ${closure_objects} ${module_objects} ${pp_objects})
