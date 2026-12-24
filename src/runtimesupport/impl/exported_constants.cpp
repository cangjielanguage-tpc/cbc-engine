#include "cbc_engine.h"

#include "asm_export.h"
#include "interpreter/function_handle.h"

extern "C" CBC_EXPORT constexpr Export engine_exported_constants[] = {
    { EXPORT_FUH_BC_OFFSET, offsetof(Interpretation::DynamicFunctionHandle, bytecode) },
    { EXPORT_FUH_METHOD_DEF_OFFSET, offsetof(Interpretation::DynamicFunctionHandle, methodDef) },
    { EXPORT_FUH_DEBUG_NAME_OFFSET, offsetof(Interpretation::DynamicFunctionHandle, debugName) },
    { EXPORT_EXEC_BC_SIZE_OFFSET, EXEC_BYTECODE_INFO_BYTECODE_SIZE_OFFSET },
    { EXPORT_EXEC_BC_START_OFFSET, EXEC_BYTECODE_INFO_BYTECODE_OFFSET },
    { EXPORT_EXEC_BC_FRAME_SIZE_OFFSET, EXEC_BYTECODE_INFO_FRAME_SIZE_OFFSET },
    { EXPORT_EXEC_BC_STATIC_FRAME_SIZE_OFFSET, offsetof(Interpretation::ExecBytecodeInfo, staticFrameSize) },
    { EXPORT_FRAME_FUH_SLOT_OFFSET, FUH_SLOT_OFFSET },
    { EXPORT_FRAME_CURSOR_SLOT_OFFSET, READER_SLOT_OFFSET },
    { EXPORT_END, 0 },
};

static_assert([] {
    uint64_t previous = EXPORT_END;
    for (size_t i = 0; i + 1 < sizeof(engine_exported_constants) / sizeof(Export); ++i) {
        const auto tag = engine_exported_constants[i].tag;
        if (tag <= previous || tag > EXPORT_LAST_USED_TAG) {
            return false;
        }
        previous = tag;
    }
    const auto& end = engine_exported_constants[sizeof(engine_exported_constants) / sizeof(Export) - 1];
    return end.tag == EXPORT_END && end.value == 0;
}(), "Export tags must be unique, increasing, and terminated by {0, 0}");
