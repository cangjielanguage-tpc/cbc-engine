cmake_minimum_required(VERSION 3.16)
project(cbc-engine CXX ASM)

find_package(Threads REQUIRED)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

execute_process(COMMAND ${CMAKE_COMMAND} -E create_symlink
    "${CMAKE_BINARY_DIR}/compile_commands.json"
    "${CMAKE_SOURCE_DIR}/compile_commands.json"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
)


set(CMAKE_CXX_STANDARD 17)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64|x64)$")
  string(APPEND CMAKE_CXX_FLAGS " -mf16c")
endif()

include(CheckCXXSourceCompiles)
include(CMakePushCheckState)
cmake_push_check_state()
list(APPEND CMAKE_REQUIRED_INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/src")
check_cxx_source_compiles("
    #include \"utils/float16.h\"
    static_assert(sizeof(_Float16) == 2);
    int main(int argc, char**) {
        volatile double source = argc;
        volatile _Float16 half = Utils::F64toF16(source);
        volatile _Float16 sum = static_cast<_Float16>(half + half);
        volatile float single = static_cast<float>(sum);
        volatile double wide = static_cast<double>(sum);
        return static_cast<int>(single + wide);
    }
" CPP_COMPILER_HAS_FLOAT16)
cmake_pop_check_state()
if(NOT CPP_COMPILER_HAS_FLOAT16)
  message(FATAL_ERROR "C++ compiler does not have support for _Float16 or it`s conversions")
endif()

include(CTest)

set(ADDITIONAL_COMPILER_WARNINGS
  -Werror
  -Warray-parameter
  -Wbool-operation
  -Wchar-subscripts
  -Wcomment
  -Wdelete-non-virtual-dtor
  -Wfor-loop-analysis
  -Wformat
  -Wframe-address
  -Wimplicit
  -Winfinite-recursion
  -Wint-in-bool-context
  -Wmisleading-indentation
  -Wmismatched-tags
  -Wmove
  -Wmultichar
  -Woverloaded-virtual
  -Wparentheses
  -Wrange-loop-construct
  -Wreorder
  -Wreturn-type
  -Wself-assign
  -Wself-move
  -Wsizeof-array-argument
  -Wsizeof-array-decay
  -Wstring-plus-int
  -Wswitch
  -Wswitch-bool
  -Wtautological-compare
  -Wtrigraphs
  -Wunknown-pragmas
  -Wunneeded-internal-declaration
  -Wunused-argument
  -Wunused-but-set-variable
  -Wunused-const-variable
  -Wunused-function
  -Wunused-label
  -Wunused-lambda-capture
  -Wunused-private-field
  -Wunused-value
  -Wuser-defined-warnings
  -Wvolatile-register-var
  -Wbind-to-temporary-copy
  -Wbit-int-extension
  -Wbitwise-conditional-parentheses
  -Wbitwise-instead-of-logical
  -Wbitwise-op-parentheses
  -Wc++11-extensions
  -Wc++11-long-long
  -Wc++14-attribute-extensions
  -Wc++14-binary-literal
  -Wc++17-attribute-extensions
  -Wc++17-extensions
  -Wc++20-attribute-extensions
  -Wc11-extensions
  -Wcast-of-sel-type
  -Wcomplex-component-init
  -Wcuda-compat
  -Wdangling-else
  -Wdeclaration-after-statement
  -Wdelete-abstract-non-virtual-dtor
  -Wdelete-non-abstract-non-virtual-dtor
  -Wdelimited-escape-sequence-extension
  -Wdeprecated-copy
  -Wdeprecated-copy-with-user-provided-copy
  -Wdollar-in-identifier-extension
  -Wdtor-name
  -Wduplicate-decl-specifier
  -Wembedded-directive
  -Wempty-init-stmt
  -Wempty-translation-unit
  -Wexpansion-to-defined
  -Wextern-c-compat
  -Wformat-extra-args
  -Wformat-insufficient-args
  -Wformat-invalid-specifier
  -Wformat-pedantic
  -Wformat-security
  -Wformat-y2k
  -Wformat-zero-length
  -Wfuse-ld-path
  -Wfuture-attribute-extensions
  -Wgcc-compat
  -Wgnu-anonymous-struct
  -Wgnu-auto-type
  -Wgnu-case-range
  -Wgnu-complex-integer
  -Wgnu-compound-literal-initializer
  -Wgnu-conditional-omitted-operand
  -Wgnu-designator
  -Wgnu-empty-struct
  -Wgnu-flexible-array-initializer
  -Wgnu-folding-constant
  -Wgnu-imaginary-constant
  -Wgnu-include-next
  -Wgnu-line-marker
  -Wgnu-null-pointer-arithmetic
  -Wgnu-pointer-arith
  -Wgnu-redeclared-enum
  -Wgnu-statement-expression
  -Wgnu-statement-expression-from-macro-expansion
  -Wgnu-union-cast
  -Wgnu-zero-line-directive
  -Wgnu-zero-variadic-macro-arguments
  -Wignored-qualifiers
  -Wignored-reference-qualifiers
  -Wimplicit-function-declaration
  -Wimplicit-int
  -Wimport-preprocessor-directive-pedantic
  -Winitializer-overrides
  -Winvalid-utf8
  -Wkeyword-macro
  -Wlanguage-extension-token
  -Wlogical-not-parentheses
  -Wlogical-op-parentheses
  -Wlong-long
  -Wmain
  -Wmain-return-type
  -Wmicrosoft-anon-tag
  -Wmicrosoft-charize
  -Wmicrosoft-comment-paste
  -Wmicrosoft-cpp-macro
  -Wmicrosoft-end-of-file
  -Wmicrosoft-enum-value
  -Wmicrosoft-exception-spec
  -Wmicrosoft-fixed-enum
  -Wmicrosoft-flexible-array
  -Wmicrosoft-redeclare-static
  -Wmissing-method-return-type
  -Wnonnull
  -Wnull-pointer-arithmetic
  -Wnull-pointer-subtraction
  -Wnullability-extension
  -Wobjc-designated-initializers
  -Wobjc-flexible-array
  -Wobjc-missing-super-calls
  -Woverlength-strings
  -Woverloaded-shift-op-parentheses
  -Wparentheses-equality
  -Wpessimizing-move
  -Wpointer-arith
  -Wpotentially-evaluated-expression
  -Wprivate-extern
  -Wredundant-move
  -Wreorder-ctor
  -Wreorder-init-list
  -Wretained-language-linkage
  -Wreturn-std-move
  -Wreturn-type-c-linkage
  -Wself-assign-field
  -Wself-assign-overloaded
  -Wsemicolon-before-method-body
  -Wshift-op-parentheses
  -Wstatic-in-inline
  -Wstatic-self-init
  -Wstrict-prototypes
  -Wstring-concatenation
  -Wtautological-bitwise-compare
  -Wtautological-constant-compare
  -Wtautological-constant-out-of-range-compare
  -Wtautological-objc-bool-compare
  -Wtautological-overlap-compare
  -Wtautological-pointer-compare
  -Wtautological-undefined-compare
  -Wtentative-definition-incomplete-type
  -Wundefined-internal-type
  -Wunevaluated-expression
  -Wuninitialized-const-reference
  -Wunused-but-set-parameter
  -Wunused-comparison
  -Wunused-property-ivar
  -Wunused-result
  -Wvariadic-macros
  -Wvla-extension
)

option(ENABLE_SANITIZERS "Enable asan+ubsan in unit-test builds" OFF)

if(ENABLE_SANITIZERS)
  add_compile_options(
    -fsanitize=undefined
    -fsanitize=implicit-integer-truncation
    # Thunk::function and interpreter adapters invoke hand-written asm trampolines
    # with a custom ABI (see src/interpreter/int_thunk.h), so the `function`
    # type-mismatch check produces false positives.
    -fno-sanitize=function
    -fsanitize=address,pointer-compare,pointer-subtract
    -fsanitize-address-use-after-scope
    -fno-omit-frame-pointer
  )
  add_link_options(-fsanitize=address -fsanitize=undefined)
endif()

option(ENABLE_COVERAGE "Enable clang source-based coverage instrumentation (llvm-cov)" OFF)

if(ENABLE_COVERAGE)
  add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
  add_link_options(-fprofile-instr-generate)
endif()

set(DEBUG_OPTIONS "-DCBC_ENGINE_IMMEDIATE_ASSERTION -DCBC_ENGINE_PRETTY_FUNC_NAME -DINT_SYMS")

if(APPLE)
  # -gz (compressed debug sections) is ELF-only and breaks Mach-O linking.
  set(CMAKE_CXX_FLAGS_DEBUG "-g ${DEBUG_OPTIONS}")
else()
  set(CMAKE_CXX_FLAGS_DEBUG "-g -gz ${DEBUG_OPTIONS}")
endif()
option(CBC_ENGINE_OPTIMIZE_SIZE "Compile Release C++ sources except the interpreter loop with -Os" OFF)
if(CBC_ENGINE_OPTIMIZE_SIZE)
  set(CMAKE_CXX_FLAGS_RELEASE "-Os -DNDEBUG")
else()
  set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
endif()
set_property(SOURCE src/interpreter/interpretation_loop.cpp APPEND PROPERTY
  COMPILE_OPTIONS "$<$<CONFIG:Release>:-O2>")

include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported)
if(ipo_supported)
  set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

if(CMAKE_EXECUTABLE_FORMAT STREQUAL "ELF")
  add_compile_options("$<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>>:-ffunction-sections;-fdata-sections>")
endif()

# cbc_lib is core part that is shared between unit tests and resulting cbcengine shared lib
# runtime specific sources are needed only for cbcengine
option(CBC_ENGINE_ENABLE_ISA_FORMATTING "Build ISA disassembly and runtime instruction formatting" ON)
file(GLOB_RECURSE COMMON_LIB_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
list(FILTER COMMON_LIB_SOURCES EXCLUDE REGEX "src/runtimesupport/.*")
list(FILTER COMMON_LIB_SOURCES EXCLUDE REGEX "src/arch_os/.*")
list(FILTER COMMON_LIB_SOURCES EXCLUDE REGEX "src/profiler(_atomic|_blocking|_double_buffer)?/profiler(_logger)?\\.cpp$")

set(CBC_PROFILER_IMPLEMENTATION "profiler" CACHE STRING "Profiler implementation")
set_property(CACHE CBC_PROFILER_IMPLEMENTATION PROPERTY STRINGS profiler double_buffer atomic blocking)

if(CBC_PROFILER_IMPLEMENTATION STREQUAL "profiler")
  list(APPEND COMMON_LIB_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/profiler/profiler.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/profiler/profiler_logger.cpp"
  )
elseif(CBC_PROFILER_IMPLEMENTATION STREQUAL "double_buffer")
  list(APPEND COMMON_LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/profiler_double_buffer/profiler.cpp")
  add_compile_definitions(CBC_PROFILER_DOUBLE_BUFFER)
elseif(CBC_PROFILER_IMPLEMENTATION STREQUAL "atomic")
  list(APPEND COMMON_LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/profiler_atomic/profiler.cpp")
  add_compile_definitions(CBC_PROFILER_ATOMIC)
elseif(CBC_PROFILER_IMPLEMENTATION STREQUAL "blocking")
  list(APPEND COMMON_LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/profiler_blocking/profiler.cpp")
  add_compile_definitions(CBC_PROFILER_BLOCKING)
else()
  message(FATAL_ERROR "Unknown CBC_PROFILER_IMPLEMENTATION: ${CBC_PROFILER_IMPLEMENTATION}")
endif()

add_subdirectory(src/arch_os/)

set(LIB_SOURCES ${COMMON_LIB_SOURCES})

set(CBC_ENGINE_LOG_LEVEL TRACE CACHE STRING "Maximum compiled engine log level")
set(cbc_log_levels OFF FATAL ERROR WARN INFO DEBUG TRACE)
set_property(CACHE CBC_ENGINE_LOG_LEVEL PROPERTY STRINGS ${cbc_log_levels})
list(FIND cbc_log_levels "${CBC_ENGINE_LOG_LEVEL}" cbc_log_level_number)
if(cbc_log_level_number EQUAL -1)
  message(FATAL_ERROR "CBC_ENGINE_LOG_LEVEL must be one of: ${cbc_log_levels}")
endif()

function(configure_cbc_core target enable_isa_formatting)
  add_library(${target} OBJECT ${LIB_SOURCES})

  set_target_properties(${target} PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    POSITION_INDEPENDENT_CODE ON)

  target_compile_options(${target} PRIVATE
    -fno-omit-frame-pointer
    -fno-stack-protector
    -fno-exceptions
    -fno-asynchronous-unwind-tables
    -fno-unwind-tables
  )

  if(COMPILER_WARNINGS)
    target_compile_options(${target} PRIVATE ${ADDITIONAL_COMPILER_WARNINGS})
  endif()

  if(NOT APPLE)
    target_compile_options(${target} PRIVATE -fno-plt)
  endif()

  target_include_directories(${target} PUBLIC "${PROJECT_SOURCE_DIR}/src")
  target_include_directories(${target} PRIVATE "${PLATFORM_DIR}")
  target_compile_definitions(${target} PUBLIC
    CBC_ENGINE_LOG_LEVEL=${cbc_log_level_number}
    $<$<BOOL:${enable_isa_formatting}>:CBC_ENGINE_ENABLE_ISA_FORMATTING=1>)

  if(UNIT_TEST_MODE)
    target_compile_definitions(${target} PRIVATE UNIT_TEST_MODE)
  endif()

  if(INT_SYMS)
    target_compile_options(${target} PRIVATE "-DINT_SYMS")
  endif()
endfunction()

configure_cbc_core(cbc_lib ${CBC_ENGINE_ENABLE_ISA_FORMATTING})

file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS "src/runtimesupport/*.cpp")

add_library(cbcengine_static STATIC ${PLATFORM_SOURCES} ${ENGINE_SOURCES})
set_target_properties(cbcengine_static PROPERTIES
  OUTPUT_NAME cbcengine
  POSITION_INDEPENDENT_CODE ON
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)
target_include_directories(cbcengine_static PUBLIC include third_party/mrt/include)
target_link_libraries(cbcengine_static PRIVATE cbc_lib ${CMAKE_DL_LIBS})

option(STATIC_HELPER "Resolve cbcengine helper symbols from the application" OFF)
if(STATIC_HELPER)
  if(NOT APPLE)
    message(FATAL_ERROR "STATIC_HELPER is supported only for Apple targets")
  endif()
  target_compile_definitions(cbcengine_static PRIVATE STATIC_HELPER)
endif()

set(cbcengine_archive "${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_STATIC_LIBRARY_PREFIX}cbcengine${CMAKE_STATIC_LIBRARY_SUFFIX}")
set_source_files_properties("${cbcengine_archive}" PROPERTIES GENERATED TRUE HEADER_FILE_ONLY TRUE)
add_library(cbcengine_shared SHARED "${cbcengine_archive}")
set_target_properties(cbcengine_shared PROPERTIES
  OUTPUT_NAME cbcengine
  LINKER_LANGUAGE CXX)
target_include_directories(cbcengine_shared PUBLIC include third_party/mrt/include)
if(APPLE)
  target_link_libraries(cbcengine_shared PRIVATE cbcengine_static)
  target_link_options(cbcengine_shared PRIVATE "LINKER:-force_load,$<TARGET_FILE:cbcengine_static>")
else()
  target_link_libraries(cbcengine_shared PRIVATE
    "-Wl,--whole-archive" cbcengine_static "-Wl,--no-whole-archive")
endif()

if(CMAKE_EXECUTABLE_FORMAT STREQUAL "ELF")
  set(export_map_path "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cbcengine.exports")
  set_property(TARGET cbcengine_shared APPEND PROPERTY LINK_DEPENDS "${export_map_path}")
  target_link_options(cbcengine_shared PRIVATE
    "LINKER:--version-script=${export_map_path}"
    "$<$<CONFIG:Release>:-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/libcbcengine.map>")
endif()

# TODO: Validate an iOS exported-symbol list matching the public engine API.

if(CBC_ENGINE_STRIP)
  target_compile_options(cbc_lib PRIVATE -g0)
  target_compile_options(cbcengine_static PRIVATE -g0)
  target_link_options(cbcengine_shared PRIVATE "LINKER:--strip-all")
endif()

if(ANDROID)
  target_link_options(cbcengine_shared PRIVATE
    "LINKER:-z,max-page-size=16384"
    "$<$<CONFIG:Release>:-Wl,--pack-dyn-relocs=android>")
endif()

if(CMAKE_EXECUTABLE_FORMAT STREQUAL "ELF")
  target_link_options(cbcengine_shared PRIVATE
    "-Wl,-z,noexecstack"
    "-Wl,-z,relro"
    "-Wl,-z,now"
    "$<$<CONFIG:Release>:LINKER:--gc-sections>"
  )
elseif(APPLE)
  target_link_options(cbcengine_shared PRIVATE "$<$<CONFIG:Release>:LINKER:-dead_strip>")
endif()

# rt_syms.cpp dlopens "@rpath/libcbcengine-helper.dylib"; libcbcengine.dylib
# needs its own rpath or dyld fails with "no LC_RPATH's found"
# (DYLD_FALLBACK_LIBRARY_PATH is not consulted for @rpath dlopens, and the
# hardened runtime strips DYLD_* env vars). The stdx extension dylibs are
# dlopened by bare name at interpreter init; on Linux a dlopen only consults
# the calling object's DT_RUNPATH, so libcbcengine carries the stdx path
# itself. The stdx path resolves in the packed toolchain
# (runtime/lib/<arch>_cjnative is four levels below the toolchain root) and
# is simply dead in the build tree. iOS builds use STATIC_HELPER and never
# dlopen the helper; the extra rpaths are harmless there.
if(APPLE)
  target_link_options(cbcengine_shared PRIVATE
    "-Wl,-rpath,@loader_path"
    "-Wl,-rpath,@loader_path/../../../../stdx/dynamic/stdx"
  )
else()
  target_link_options(cbcengine_shared PRIVATE
    "-Wl,-rpath,$ORIGIN"
    "-Wl,-rpath,$ORIGIN/../../../../stdx/dynamic/stdx"
  )
endif()

string(TOLOWER "${CMAKE_OSX_SYSROOT}" CBC_OSX_SYSROOT_LOWER)
if(CBC_ENGINE_ENABLE_ISA_FORMATTING AND NOT ANDROID
    AND NOT (CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND CBC_OSX_SYSROOT_LOWER MATCHES "iphone"))
  add_subdirectory(tools/dis)
endif()

if(BUILD_TESTING)
  if(CBC_ENGINE_ENABLE_ISA_FORMATTING)
    add_library(cbc_test_lib ALIAS cbc_lib)
  else()
    configure_cbc_core(cbc_test_lib ON)
  endif()
  add_subdirectory(test)
endif()
