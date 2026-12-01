#ifndef INTERPRETER_ECTYPE_H
#define INTERPRETER_ECTYPE_H

#include "asm_export.h"
#include "cbc/isa.h"
#include "interpreter/loggers.h"
#include "utils/float16.h"
#include "utils/logger.h"
#include <cstddef>
#include <cstdint>

#define MAGIC_WORD 0xCBC0C0DE

namespace Interpretation {

using namespace Cbc;

namespace Value {
struct Reference {
    uintptr_t value;
};

/// Type-punning using union is not allowed in C++ as in C.
/// So, adding other values here, like i32 or i64 can cause bugs.
/// Instead, we need to cast values.
union Primitive {
    uint64_t u64;
    uint32_t u32;
    Utils::Float16 f16;
    float f32;
    double f64;
};

static_assert(sizeof(float) == 4);
static_assert(sizeof(double) == 8);

inline uint16_t F16Bits(Primitive value)
{
    uint16_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

inline Primitive MakeF16Bits(uint16_t bits)
{
    Primitive value { .u64 = 0 };
    value.f16 = 0; // make f16 active union member
    std::memcpy(&value.f16, &bits, sizeof(bits));
    return value;
}
}; // namespace Value

union IRegContainer {
    Value::Primitive primitive;
    Value::Reference reference;
};

struct FRegContainer {
    Value::Primitive primitive;
};

enum class Mark : uint8_t {
    PRIMITIVE = 0,
    REFERENCE = 1
};

class Ectype {
public:
    // zero-initialize everything (including marks)
    Ectype() : iregs {}, fregs {} {}

    inline void Put(IReg reg, Value::Primitive primitive)
    {
#ifndef NDEBUG
        Log::interpretation.Log(LogLevel(), [&](Stream::Output& out) {
            out << reg.ToStr() << " <- " << primitive.u64 << Stream::endl;
        });
#endif
        ASSERT(reg != IReg::IRZ);
        iregs[reg].primitive = primitive;
    }

    inline void Put(IReg reg, Value::Reference reference)
    {
#ifndef NDEBUG
        Log::interpretation.Log(LogLevel(), [&](Stream::Output& out) {
            out.PrintFmt("%s <- %p", reg.ToStr().data(), reference.value);
            out.NewLine();
        });
#endif
        ASSERT(reg != IReg::IRZ);
        iregs[reg].reference = reference;
    }

    inline void Put(FReg reg, Value::Primitive primitive)
    {
#ifndef NDEBUG
        Log::interpretation.Log(LogLevel(), [&](Stream::Output& out) {
            out << reg.ToStr() << " <- " << primitive.f64 << Stream::endl;
        });
#endif
        fregs[reg].primitive = primitive;
    }

    inline Value::Reference GetReference(IReg reg) { return iregs[reg].reference; }

    inline Value::Primitive GetPrimitive(IReg reg) { return iregs[reg].primitive; }

    inline Value::Primitive GetPrimitive(FReg reg) { return fregs[reg].primitive; }

    inline IRegContainer* GetIRegLocation(IReg reg) { return &iregs[reg]; }

    inline Ectype* Checked()
    {
        ASSERT(magic == MAGIC_WORD);
        return this;
    }

    friend class EctypeInvariants;
    IRegContainer iregs[IReg::COUNT];
    FRegContainer fregs[FReg::COUNT];

    int64_t funcCtr { 0 };
    uint32_t magic = MAGIC_WORD;

    // Snapshot of the interrupted frame's volatile iregs (IR1..IR[ECTYPE_TRAP_IREG_COUNT],
    // arch-dependent, includes TAIL_REG), taken by the ThrowImplicit thunk before the
    // implicit-exception helper is invoked. The helper is entered through the C2I adapter
    // and runs as a nested interpretation on this shared Ectype, clobbering the volatile
    // iregs that the interrupted frame's catch handler may still rely on (e.g. an SRET
    // pointer kept in IR1). trapFrameRbp stores the interrupted frame's frame pointer as
    // identity and doubles as the "snapshot pending" flag (0 = no active snapshot); the
    // catch-resume path restores the snapshot for the matching frame only.
    // Indexed by IReg number: slot 0 is unused, IRn at trapSavedIRegs[n].
    uintptr_t trapSavedIRegs[ECTYPE_TRAP_IREG_COUNT + 1];
    uintptr_t trapFrameRbp = 0;

private:
    Logging::Level LogLevel() { return funcCtr > Log::skipThreshold ? Logging::Level::TRACE : Logging::Level::BLOCK; }
};

class EctypeInvariants {
    static_assert(offsetof(Ectype, iregs) == ECTYPE_IREGS_OFFSET);
    static_assert(offsetof(Ectype, fregs) == ECTYPE_FREGS_OFFSET);
    static_assert(offsetof(Ectype, funcCtr) == ECTYPE_FUNC_COUNTER_OFFSET);
    static_assert(offsetof(Ectype, iregs[IReg::IR_ACC]) == ECTYPE_IACC_OFFSET);
    static_assert(offsetof(Ectype, trapSavedIRegs) == ECTYPE_TRAP_IREGS_OFFSET);
    static_assert(offsetof(Ectype, trapFrameRbp) == ECTYPE_TRAP_FRAME_RBP_OFFSET);
    static_assert(ECTYPE_IACC_NUM == IReg::IR_ACC);
    static_assert(IReg::COUNT == ECTYPE_IREGS_COUNT);
};

} // namespace Interpretation

#endif // INTERPRETER_ECTYPE_H
