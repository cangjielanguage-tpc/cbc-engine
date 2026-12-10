# KLEE symbolic executor as automatic test inputs generator

[KLEE](https://klee-se.org) is a powerful tool for automatic generation of inputs for existing parametric
unit tests ([tutorial](https://klee-se.org/tutorials/testing-function)).

It compiles the program into LLVM bytecode using a custom LLVM distribution, represents some inputs
as symbolic values ("input argument `x` is an arbitrary `uint64_t` value") and visits all possible
execution paths ("x positive", "x not equal y" ...). For every found execution path it saves "representative value"
as part of a `*.ktest` binary file ("x = 7, y = -4"). Using those values we can achieve near 100% coverage for a given "use case" (unit test)
which would automatically adapt to any codebase change ("new if-else branching appeared somewhere three level deeper than function-under-test").

In order to make development/testing easier, [header-based DSL](headers/klee_test.h) and [virtualization layer](virtualization) are provided:
same source file can be run as

- ordinary gtest, with sanitizers and optimizations enabled; or
- KLEE target, using symbolic execution to gather all possible execution paths

**Note**: any `test/symbolic/*.cpp` file is already run as gtest target via `python3 build.py build --run-tests` workflow, sanitizers enabled by default in `python3 build.py precommit`.

Sections below cover the KLEE-specific parts:

- [installation](#installation)
- [running all tests](#run-all-symbolic-tests)
- [writing new tests](#sample)
- [understanding which bugs may and may not be captured](#negative-tests)

## Installation

There is no ready-to-use KLEE binary release and building a custom LLVM/symbolic framework is not
user-friendly. Consider using [docker.io/klee/klee:3.3](https://hub.docker.com/layers/klee/klee/3.3/images/sha256-a6111e88b6b628a8a7161c20dc802090eaa5139fd33e1118a89ff31e08402bc8) image
or extract toolchain to local filesystem using the following snippet:

```sh
image=docker.io/klee/klee:3.3@sha256:a6111e88b6b628a8a7161c20dc802090eaa5139fd33e1118a89ff31e08402bc8

docker pull "$image"
docker run --rm -u root -v "$PWD/toolchain:/out" "$image" bash -c '
    set -euo pipefail
    kb=/tmp/klee_build180stp_z3; ll=/tmp/llvm-180-install_O_D_A; b=/out/klee
    mkdir -p $b/bin $b/lib $b/runtime $b/uclibc $b/libcxx $b/llvm/bin $b/llvm/lib
    cp $kb/bin/klee $b/bin/
    cp /tmp/z3-4.8.15-install/lib/libz3.so $b/lib/
    cp /tmp/stp-2.3.4-install/lib/libstp.so.2.3 $b/lib/
    cp /tmp/minisat-install/lib/libminisat.so.2.1.0 $b/lib/libminisat.so.2
    cp /tmp/tcmalloc-install-2.9.1/lib/libtcmalloc_minimal.so.4.5.9 $b/lib/libtcmalloc_minimal.so.4
    cp /tmp/sqlite-amalgamation-3400100/libsqlite3.so $b/lib/
    cp -r $kb/runtime/lib/. $b/runtime/
    cp /tmp/klee-uclibc-180/lib/libc.a $b/uclibc/
    cp /tmp/klee-uclibc-180/lib/libm.a $b/uclibc/
    cp -r /tmp/libc++-install-180/include $b/libcxx/include
    cp $ll/bin/clang $ll/bin/clang++ $ll/bin/llvm-link $ll/bin/llvm-nm $ll/bin/opt $b/llvm/bin/
    cp -r $ll/lib/clang $b/llvm/lib/
    cp $ll/lib/libLLVM.so.18.1 $ll/lib/libclang-cpp.so.18.1 $b/llvm/lib/'
```

To verify installation, run the sample test:

```sh
python3 test/klee/utils/run_test.py \
    --klee-home "$PWD/toolchain/klee" \
    --test-file test/symbolic/emitter/arith/add_sample.cpp
```

Expected output:
```
...
PASS add_sample
```

If you remove `{0x0000000000000000, 0x0000000000000000}` lines from [add_sample.cpp](../symbolic/emitter/arith/add_sample.cpp),
script will output:

```
.../test/symbolic/emitter/arith/add_sample.cpp: 0 SUITE_INPUT rows, 1 KLEE-generated rows
Following inputs are absent from SUITE_INPUT:
    {0x0000000000000000, 0x0000000000000000},
add_sample: BLOCKED, generated corpus not covered by INPUT
```

which is copy-paste firendly ;)


## Run all symbolic tests

[run-all.py](run-all.py) runs the whole symbolic suite on multiple cores:

```sh
python3 test/klee/run-all.py \
    --klee-home "$PWD/toolchain/klee" \
    --klee-timeout-per-test 50 \
    --enable-negative-tests \
    -j6
```

## Sample

Let's look at [add_sample.cpp](../symbolic/emitter/arith/add_sample.cpp)

```
// you can use any headers from project, as per usual test development
#include "../../../emit_test_common.h"

// do not forget to include DSL that will do all the magic under the hood
#include "../../../klee/headers/klee_test.h"

namespace Cbc {
namespace Emitter {
using namespace Cbc::Format;

// define suite name (for gtest pretty printing)
SUITE_NAME(EmitTest)

// define input matrix (developer ALWAYS define it as empty, new values will be populated by KLEE, see below)
SUITE_INPUT(
    {0x0000000000000000, 0x0000000000000000},
)

// convention: if your business logic can be replaced by simple function -- name it "oracle"
static uint64_t AddOracle(uint64_t x, uint64_t y) { return x + y; }

// GENERIC_TEST macro does all the heavy-lifting
//   instantiate TEST_P + INPUT matrix for gtest
//   prepare symbolic variables `x` and `y` for KLEE framework
GENERIC_TEST(Add64_RegisterFormSample, x, y)
{
    // arbitrary code, as in usual unit test
    Emitter e;
    e.Add(Width::W64, IReg::IR1, IReg::IR1, IReg::IR2);
    e.Ret();

    auto code = e.Build(heap);
    CHECK_DISASM(
        code,
        "0x000: add.64 IR1 IR1 IR2",
        "0x003: ret"
    );

    auto res = Interpret(code, U64(x), U64(y));
    // compare business logic with oracle
    EXPECT_EQ(res.u64, AddOracle(x, y));
}

} // namespace Emitter
} // namespace Cbc

```

Effectively this test says:

- for every `(uint64_t x, uint64_t y)` input, emitter+interpreter pipeline will provide
  the same result as plain unsigned addition, including wrapping semantics

Thanks to symbolic execution magic

- it is faster than testing all 2^64 x 2^64 possible inputs
- if it is not true, KLEE will provide a concrete counterexample so you can debug it under ordinary gtest run

Consider looking at more advanced scenarios:

- `e.MovImm(Width::W64, IReg::IR1, x)` uses different encodings for immediates depending on actual `x`, so [mov_imm.cpp](../symbolic/emitter/arith/mov_imm.cpp)
  illustrates that KLEE found relevant inputs to cover all possible execution paths
- `mov dst <- src` has implicit contract "all other registers remain unmodified", [mov.cpp](../symbolic/emitter/arith/mov.cpp)
  illustrates how to encode this as symbolic requirement and prove for all possible input values and register combinations


## Negative tests

[Negative tests folder](negative-tests) contains samples of C++ programs in which KLEE could
automatically find a bug (overflow UB, use-after-free, double-free ...). This folder could be used as
KLEE developer regression area -- add something there when new kinds of bugs become detectable due to
stdlib/application build process improvement. For example, KLEE without ubsan was able to find significantly
less bugs.

Current KLEE setup has the following known limitations:

- [virtualization layer](virtualization) explicitly assumes everything is single-threaded (in particular, `thread_local` replaced with `static`)
- all external code should be properly mocked (KLEE may analyze custom LLVM bitcode only, no third-party .so/.a dependencies supported)
- some scenarios may cause "path explosion" (unbounded loops, floating point arithmetic, large state-machine) causing OOM in KLEE solvers
- KLEE world is compiled at `-O0`, so it does not see optimizer-dependent behavior (type-based alias analysis/strict-aliasing, const-load folding ...)
- KLEE has implementation-specific limits (e.g. ignores `llvm.lifetime.{start,end}` intrinsics so cannot find `use-after-scope` bugs, does not poison uninitialized memory, does not have stack memory overflow protection etc.)
