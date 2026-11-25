#pragma once

#include "engine/image/cbc_file.h"
#include "utils/span.h"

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
} // namespace Aot
} // namespace Engine
