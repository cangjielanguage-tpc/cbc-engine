#define DIRECT_CALL_TRAMPOLINE_SIZE 8
#define DYN_CALL_TRAMPOLINE_SIZE 8

#ifndef NDEBUG
    #define READER_SLOTS_SIZE 0x18
#else
    #define READER_SLOTS_SIZE 0x8
#endif

#define FUH_SLOT_OFFSET 0x8
#define FUH_SLOT_OFFSET 0x8
#define ECTYPE_REG_SAVED_SLOT_OFFSET (FUH_SLOT_OFFSET + 0x8)
#define LITERALS_REG_SAVED_SLOT_OFFSET (ECTYPE_REG_SAVED_SLOT_OFFSET + 0x8)
#define EXTRA_SAVED_REG_OFFSET (LITERALS_REG_SAVED_SLOT_OFFSET + 0x8)
#define READER_SLOT_OFFSET (EXTRA_SAVED_REG_OFFSET + READER_SLOTS_SIZE)
#define LOCAL_SLOTS_OFFSET ((READER_SLOT_OFFSET + 0xf) & ~0xf)

#define TAIL_REG IR10
#define TAIL_REG_OFFS (ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE * 10)

#define TLS_REG x28
#define ECTYPE_REG x19
#define LITERALS_REG x20
#define IREG_ABI_AMOUNT 9
#define IREG_PARAM_PASSING_AMOUNT 8
#define FREG_ABI_AMOUNT 8

#define I2N_VEC_COUNT_SHIFT 48
#define I2N_STACK_ARGS_SIZE_SHIFT 52

#define EXTRA_REG x21
#define EXTRA_REGd w21

// Number of volatile iregs clobbered between a checked-operation trap and the
// interrupted frame's catch handler: the C2I adapter stores ABI args into
// IR1..IR9 and TAIL_REG (IR10), and the implicit-exception helper running as a
// nested interpretation clobbers them further. The ThrowImplicit thunk
// snapshots IR1..ECTYPE_TRAP_IREG_COUNT (see .Lthunk_op_ThrowImplicit in
// trampolines.S).
#define ECTYPE_TRAP_IREG_COUNT 10
