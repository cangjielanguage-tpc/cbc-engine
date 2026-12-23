#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>

#include "interpreter/code.h"
#include "interpreter/ectype.h"
#include "interpreter/implicit_exceptions.h"
#include "interpreter/int_thunk.h"
#include "interpreter/interpreter.h"
#include "runtimesupport/runtime.h"
#include "utils/vector.h"

struct MockInterfaceCall {
    RTSupport::TypeInfo receiver;
    RTSupport::TypeInfo reference;
    int methodNum;
};

struct MockInterfaceDispatch {
    bool enabled = false;
    RTSupport::TypeInfo outerTi;
    Interpretation::Thunk thunk {};
    Utils::Vector<MockInterfaceCall> outerTiCalls;
    Utils::Vector<MockInterfaceCall> dispatchCalls;
};

MockInterfaceDispatch& InterfaceDispatchMock();

struct TestTypeInfo {
    size_t size;
    uint8_t alignment;
    Utils::Vector<uint32_t> referenceOffsets;

    TestTypeInfo(
        size_t size, uint8_t alignment = alignof(std::max_align_t), Utils::Vector<uint32_t> referenceOffsets = {}
    )
        : size(size),
          alignment(alignment),
          referenceOffsets(std::move(referenceOffsets))
    {}
};

inline Interpretation::Value::Primitive U32(uint32_t v) { return Interpretation::Value::Primitive { .u32 = v }; }

template <typename T>
inline Interpretation::Value::Primitive U64(T v) { return Interpretation::Value::Primitive { .u64 = static_cast<uint64_t>(v) }; }

inline Interpretation::Value::Primitive F32(float v) { return Interpretation::Value::Primitive { .f32 = v }; }

inline Interpretation::Value::Primitive F64(double v) { return Interpretation::Value::Primitive { .f64 = v }; }

Interpretation::Value::Primitive Interpret(
    Interpretation::Code code, Interpretation::Value::Primitive ir1, Interpretation::Value::Primitive ir2
);

Interpretation::Value::Primitive InterpretFPRes(
    Interpretation::Code code, Interpretation::Value::Primitive fr0, Interpretation::Value::Primitive fr1
);

Interpretation::Value::Primitive Interpret(
    Interpretation::Code code,
    Interpretation::Value::Primitive ir1,
    Interpretation::Value::Primitive ir2,
    Interpretation::Value::Primitive fr0,
    Interpretation::Value::Primitive fr1
);

Interpretation::Value::Primitive InterpretFPRes(
    Interpretation::Code code,
    Interpretation::Value::Primitive ir1,
    Interpretation::Value::Primitive ir2,
    Interpretation::Value::Primitive fr0,
    Interpretation::Value::Primitive fr1
);

Interpretation::Value::Primitive Interpret(
    Interpretation::Code code,
    Interpretation::Frame frame,
    Interpretation::Value::Primitive ir1,
    Interpretation::Value::Primitive ir2
);

Interpretation::Value::Primitive Interpret(
    Interpretation::Code code,
    Interpretation::Value::Primitive ir1,
    Interpretation::Value::Primitive ir2,
    Interpretation::Value::Primitive ir3
);

// Runs the code and returns the type of the implicit exception it throws
// (Interpretation::Type::Successful if it runs to completion).
Interpretation::Type InterpretThrows(
    Interpretation::Code code, Interpretation::Value::Primitive ir1, Interpretation::Value::Primitive ir2
);

Interpretation::Type InterpretThrows(
    Interpretation::Code code,
    Interpretation::Value::Primitive ir1,
    Interpretation::Value::Primitive ir2,
    Interpretation::Value::Primitive ir3
);

Interpretation::Value::Primitive InterpretFPRes(
    Interpretation::Code code,
    Interpretation::Frame frame,
    Interpretation::Value::Primitive fr0,
    Interpretation::Value::Primitive fr1
);

// Type of the implicit exception thrown by the last Interpret call
// (Interpretation::Type::Successful if it ran to completion).
namespace Interpretation {
Type LastImplicitThrow();
}

void InitializeMockInterpreter();
