#define DIRECT_CALL_TRAMPOLINE_SIZE 10
#define DYN_CALL_TRAMPOLINE_SIZE 10

#ifndef NDEBUG
    #define READER_SLOTS_SIZE 0x18
#else
    #define READER_SLOTS_SIZE 0x8
#endif

#define FUH_SLOT_OFFSET 0x8
#define ECTYPE_REG_SAVED_SLOT_OFFSET (FUH_SLOT_OFFSET + 0x8)
#define LITERALS_REG_SAVED_SLOT_OFFSET (ECTYPE_REG_SAVED_SLOT_OFFSET + 0x8)
#define EXTRA_SAVED_REG_OFFSET (LITERALS_REG_SAVED_SLOT_OFFSET + 0x8)
#define CHECK_SUM_OFFSET (EXTRA_SAVED_REG_OFFSET + 0x8)
#define READER_SLOT_OFFSET (CHECK_SUM_OFFSET + READER_SLOTS_SIZE)
#define LOCAL_SLOTS_OFFSET ((READER_SLOT_OFFSET + 0xf) & ~0xf)

#define TAIL_REG IR7
#define TAIL_REG_OFFS (ECTYPE_IREGS_OFFSET + ECTYPE_REG_SIZE * 7)

#define TLS_REG r15
#define ECTYPE_REG rbx

#define LITERALS_REG r14
#define IREG_ABI_AMOUNT 6
#define IREG_PARAM_PASSING_AMOUNT 6
#define FREG_ABI_AMOUNT 8

#define I2N_VEC_COUNT_SHIFT 48
#define I2N_STACK_ARGS_SIZE_SHIFT 52

#define EXTRA_REG r13
#define EXTRA_REGd r13d

// Number of volatile iregs clobbered between a checked-operation trap and the
// interrupted frame's catch handler: the C2I adapter stores ABI args into
// IR1..IR6 and TAIL_REG (IR7), and the implicit-exception helper running as a
// nested interpretation clobbers them further. The ThrowImplicit thunk
// snapshots IR1..ECTYPE_TRAP_IREG_COUNT (see SAVE_TRAP_IREGS in trampolines.S).
#define ECTYPE_TRAP_IREG_COUNT 7
