#pragma once

#include "cbc_engine.h"
#include "engine/image/cbc_file.h"

#include <vector>

namespace Engine {
class Session;

namespace Aot {
/// One compiler-emitted AOT unit that has been registered through
/// `engine_register_aot_unit`. `handle` is the shared object carrying the
/// descriptor.
struct RegisteredUnit {
    CbcAotDescriptor const* descriptor;
    char const* packageName;
    void* handle;

    Image::CbcFile const* file = nullptr;
};

/// Records a unit. Called from `.init_array`, that is, from inside `dlopen`
/// or before `main`, so it must not touch the engine: no engine access, no
/// allocation, no loading.
///
/// Returns `false` when the fixed-size table is full, which drops the unit.
bool RegisterUnit(CbcAotDescriptor const* descriptor);

/// Associates every registered unit with the `.cbc` file compiled from it, and
/// cross-checks the descriptor's method count against that file. Runs once,
/// after all files are loaded.
void BindUnits(Session& session);

/// The unit associated with `file`, or null.
RegisteredUnit const* FindUnit(Image::FileId file);

/// The body of the `defIndex`-th machine-code method of `unit`.
char const* BodyAddress(RegisteredUnit const& unit, uint32_t defIndex);

/// Every machine-code method the file declares, in `def_table` order.
std::vector<Image::Identifier<Image::MethodDefinition>> CollectAotMethods(
    Session& session, Image::CbcFile const& file
);

/// `offset` bytes past the start of `descriptor`.
char const* Bytes(CbcAotDescriptor const& descriptor, int32_t offset);

/// The package name the descriptor inlines.
char const* PackageName(CbcAotDescriptor const& descriptor);

/// The body of the `defIndex`-th machine-code method.
char const* Body(CbcAotDescriptor const& descriptor, uint32_t defIndex);

/// Where a machine-code body finds the address of a method it calls.
void** FuncSlot(RegisteredUnit const& unit, uint32_t index);

void** FuhSlot(RegisteredUnit const& unit, uint32_t index);

/// Fills `func_table[index]` with `target`, and publishes `fuh` into
/// `fuh_table[index]` as the marker that the slot is done. Returns `false` when
/// another caller got there first.
bool FillSlot(RegisteredUnit const& unit, uint32_t index, void* fuh, void* target);

} // namespace Aot
} // namespace Engine
