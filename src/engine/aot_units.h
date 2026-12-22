#pragma once

#include "cbc_engine.h"
#include "engine/image/cbc_file.h"

namespace Engine {
class Session;

namespace Aot {
/// One compiler-emitted AOT unit that has been registered through
/// `engine_register_aot_unit`.
struct RegisteredUnit {
    CbcAotDescriptor const* descriptor;
    char const* fingerprint;

    Image::CbcFile const* file = nullptr;
};

/// Records a unit by linking `link`, which the unit itself provides, into the
/// registry. Called from `.init_array`, that is, from inside `dlopen` or before
/// `main`, so it must not touch the engine: no engine access, no allocation, no
/// loading.
void RegisterUnit(CbcAotDescriptor const* descriptor, CbcAotLink* link);

/// Associates every registered unit with the `.cbc` file compiled from it.
/// Runs once, after all files are loaded.
void BindUnits(Session& session);

/// The unit associated with `file`, or null.
RegisteredUnit const* FindUnit(Image::FileId file);

/// The body of the `defIndex`-th machine-code method of `unit`.
char const* BodyAddress(RegisteredUnit const& unit, uint32_t defIndex);

/// `offset` bytes past the start of `descriptor`.
void* Bytes(CbcAotDescriptor const& descriptor, int32_t offset);

/// The fingerprint the descriptor inlines.
char const* Fingerprint(CbcAotDescriptor const& descriptor);

/// The body of the `defIndex`-th machine-code method.
char const* Body(CbcAotDescriptor const& descriptor, uint32_t defIndex);

/// The `index`-th slot of the unit, a pair of the callee handle and the target
/// the call site calls.
void* SlotTable(RegisteredUnit const& unit, uint32_t index);

/// The stub of the `index`-th slot: the universal trampoline with the index
/// already in place.
void* Trampoline(RegisteredUnit const& unit, uint32_t index);

/// Fills `slot_table[index]` with `fuh` and `target`. Returns `false` when the
/// slot was already filled.
bool FillSlot(RegisteredUnit const& unit, uint32_t index, void* fuh, void* target);

} // namespace Aot
} // namespace Engine
