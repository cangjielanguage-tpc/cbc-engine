#pragma once

#include "engine/image/cbc_file.h"
#include "utils/span.h"

#include <atomic>
#include <vector>

namespace Engine {
class Session;

namespace Aot {
/// The `.cbc_info` block a unit's load-time initialization hands over, as laid
/// out by `CbcFileObjectWriter`. The offsets are 32-bit and relative to the
/// descriptor start, written by a PC-relative relocation, so they are signed;
/// the package name is inlined right behind the fixed part.
struct Descriptor {
    int32_t name;
    int32_t defTable;
    int32_t funcTable;
    int32_t fuhTable;
    int32_t gvTable;
    int32_t typeTable;
    uint32_t defCount;
    uint32_t funcCount;
    uint32_t gvCount;
    uint32_t typeCount;

    char const* PackageName() const;

    /// The body of the `defIndex`-th machine-code method.
    char const* Body(uint32_t defIndex) const;

    /// Where a machine-code body finds the address of a method it calls.
    void** FuncSlot(uint32_t index) const;

    /// The handle of the method `func_table[index]` names.
    void** FuhSlot(uint32_t index) const;
};

/// One compiler-emitted AOT unit that has been registered through
/// `cbc_register`. `handle` is the shared object carrying the descriptor.
struct RegisteredUnit {
    Descriptor const* descriptor;
    char const* packageName;
    void* handle;

    Image::CbcFile const* file = nullptr;
};

/// Records a unit. Called from `.init_array`, that is, from inside `dlopen`
/// or before `main`, so it must not touch the engine: no engine access, no
/// allocation, no loading.
///
/// Returns `false` when the fixed-size table is full, which drops the unit.
bool RegisterUnit(Descriptor const* descriptor);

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

void** FuncSlot(RegisteredUnit const& unit, uint32_t index);

void** FuhSlot(RegisteredUnit const& unit, uint32_t index);

/// Fills `func_table[index]` with `target`, and publishes `fuh` into
/// `fuh_table[index]` as the marker that the slot is done.
///
/// Both tables live in the unit's `.bss`, so they start zeroed and the slot is
/// claimed with a compare-exchange against zero. A method is resolved on first
/// use, so only the references its own body reaches have to be ready by then;
/// returning `false` means some other caller got there first.
bool FillSlot(RegisteredUnit const& unit, uint32_t index, void* fuh, void* target);

} // namespace Aot
} // namespace Engine
