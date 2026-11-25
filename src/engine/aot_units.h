#pragma once

#include "engine/image/cbc_file.h"
#include "utils/span.h"

#include <atomic>
#include <vector>

namespace Engine {
class Session;

namespace Aot {
/// One compiler-emitted AOT unit that has announced itself through
/// `cbc_register`. The descriptor is the `.cbc_info` block the unit's
/// `.init_array` hands over; `module` is the shared object containing it.
struct RegisteredUnit {
    char const* descriptor;
    char const* packageName;
    void* module;

    /// The `.cbc` file compiled from the same unit, once associated. Files are
    /// stable after loading, so a pointer is enough.
    Image::CbcFile const* file = nullptr;

    /// Set when the tables below have been, or are being, filled. Filling is
    /// per unit and runs once; a unit is never entered twice.
    mutable std::atomic<bool> filling {false};
};

/// Records a unit. Called from `.init_array`, that is, from inside `dlopen`
/// or before `main`, so it must not touch the engine: no engine access, no
/// allocation, no loading.
///
/// Returns `false` when the fixed-size table is full, which drops the unit.
bool RegisterUnit(char const* descriptor);

/// Package name of a descriptor, read from its first field. Shared with
/// `cbc_register`, which logs it.
char const* ReadPackageName(char const* descriptor);

/// Associates every registered unit with the `.cbc` file compiled from it, and
/// cross-checks the descriptor's method count against that file. Runs once,
/// after all files are loaded.
void BindUnits(Session& session);

/// The unit associated with `file`, or null.
RegisteredUnit const* FindUnit(Image::FileId file);

/// The body of the `defIndex`-th machine-code method of `unit`. Entries of
/// `def_table` are 32-bit offsets from the start of that table, so the whole
/// path is descriptor-relative and fixed at link time: no relocation, no
/// symbol lookup by name.
char const* BodyAddress(RegisteredUnit const& unit, uint32_t defIndex);

/// Every machine-code method the file declares, in `def_table` order. Both
/// in-line and extension methods can carry machine code, and `def_table` holds
/// both.
std::vector<Image::Identifier<Image::MethodDefinition>> CollectAotMethods(
    Session& session, Image::CbcFile const& file
);

/// `func_table[index]`: where a machine-code body of `unit` finds the address
/// of a method it calls.
void** FuncSlot(RegisteredUnit const& unit, uint32_t index);

/// `fuh_table[index]`: the same handle that `dataMT` holds for the method.
/// Filled for the contract, not for the current trampolines.
void** FuhSlot(RegisteredUnit const& unit, uint32_t index);

/// Reports whether the unit's tables still have to be filled, and marks them
/// as filling. Filling runs once per unit and only covers that unit: a method
/// that calls into another unit relies on that unit being filled when its own
/// first call is resolved.
bool BeginFill(RegisteredUnit const& unit);
} // namespace Aot
} // namespace Engine
