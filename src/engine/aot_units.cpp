#include "engine/aot_units.h"

#include "engine/decode/reader.h"
#include "engine/engine.h"
#include "utils/logger.h"
#include "utils/ostream.h"
#include "utils/rt_logger.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string_view>

#if defined(_WIN32) || defined(_WIN64)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace Engine::Aot {

/// Process-wide and engine independent: `.init_array` runs before the engine
/// exists, so the table can not live in it. Fixed size, because registration
/// happens while the loader holds its own locks.
static constexpr size_t MaxUnits = 64;
static RegisteredUnit units[MaxUnits];
static std::atomic<size_t> unitCount {0};
static std::mutex registrationLock;

/// Descriptor field offsets. Every field is 32-bit and relative to the
/// descriptor start; tables are read as `descriptor + offset`.
enum Field : size_t {
    Name      = 0,
    DefTable  = 4,
    FuncTable = 8,
    FuhTable  = 12,
    GvTable   = 16,
    TypeTable = 20,
    DefCount  = 24,
    FuncCount = 28,
    GvCount   = 32,
    TypeCount = 36,
};

int32_t ReadW32(char const* descriptor, size_t field)
{
    int32_t value = 0;
    std::memcpy(&value, descriptor + field, sizeof(value));
    return value;
}

char const* ReadPackageName(char const* descriptor) { return descriptor + ReadW32(descriptor, Name); }

/// The shared object that carries `address`. The unit hands over a descriptor,
/// not a handle, and by the time anyone asks, loading is already over.
static void* FindModule(char const* address)
{
#if defined(_WIN32) || defined(_WIN64)
    HMODULE module = nullptr;
    if (GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            address,
            &module
        )) {
        return module;
    }
    return nullptr;
#else
    Dl_info info {};
    if (dladdr(address, &info) == 0) {
        return nullptr;
    }
    return info.dli_fbase;
#endif
}

bool RegisterUnit(char const* descriptor)
{
    if (descriptor == nullptr) {
        return false;
    }

    std::lock_guard guard(registrationLock);

    auto slot = unitCount.load(std::memory_order_relaxed);
    if (slot == MaxUnits) {
        return false;
    }

    auto& entry       = units[slot];
    entry.descriptor  = descriptor;
    entry.packageName = ReadPackageName(descriptor);
    entry.module      = FindModule(descriptor);
    entry.file        = nullptr;

    unitCount.store(slot + 1, std::memory_order_release);
    return true;
}

/// The release store in `RegisterUnit` happens after the entry is written and
/// the acquire load here happens before the count is used, so a reader that
/// observes the count also observes the entry.
static Utils::Span<RegisteredUnit> RegisteredUnits()
{
    return Utils::Span<RegisteredUnit>(units, unitCount.load(std::memory_order_acquire));
}

/// The package name a `.cbc` file was compiled from. The file format has no
/// field for it, so the file's own name is used: the compiler names the output
/// after the source unit.
static std::string_view PackageNameOf(Image::CbcFile const& file)
{
    std::string_view path = file.GetPath();
    auto slash            = path.find_last_of('/');
    auto stem             = path.substr(slash == std::string_view::npos ? 0 : slash + 1);
    auto dot              = stem.find_last_of('.');
    return dot == std::string_view::npos ? stem : stem.substr(0, dot);
}

/// Number of machine-code methods the file declares. Both in-line and
/// extension methods can carry machine code, and `def_table` holds both.
std::vector<Image::Identifier<Image::MethodDefinition>> CollectAotMethods(
    Session& session, Image::CbcFile const& file
)
{
    std::vector<Image::Identifier<Image::MethodDefinition>> methods;

    for (auto typeId : Decode::AllEntries(session, file.GetTypeIndex())) {
        for (auto methodId : Decode::AllEntries(session, Decode::Read(session, typeId).GetMethods())) {
            if (Decode::Read(session, methodId).HasAotCode()) {
                methods.push_back(methodId);
            }
        }
    }
    for (auto extId : Decode::Reader::Resolve(session, file.extensions)) {
        for (auto methodId : Decode::Reader::Resolve(session, Decode::Read(session, extId).GetVirtualMethods())) {
            if (Decode::Read(session, methodId).HasAotCode()) {
                methods.push_back(methodId);
            }
        }
    }
    return methods;
}

void BindUnits(Session& session)
{
    auto& engine = session.GetEngine();

    for (auto& unit : RegisteredUnits()) {
        Image::CbcFile const* match = nullptr;
        for (auto& file : engine.Files()) {
            if (PackageNameOf(file) == unit.packageName) {
                match = &file;
                break;
            }
        }

        if (match == nullptr) {
            LOG_WARN(
                RTSupport::Log::rt,
                "aot: unit \"{}\" has no matching .cbc file",
                unit.packageName
            );
            continue;
        }

        auto declared = static_cast<size_t>(ReadW32(unit.descriptor, DefCount));
        auto actual   = CollectAotMethods(session, *match).size();
        if (declared != actual) {
            LOG_WARN(
                RTSupport::Log::rt,
                "aot: unit \"{}\" declares {} machine-code methods, {} has {}",
                unit.packageName,
                declared,
                match->GetPath(),
                actual
            );
            continue;
        }

        unit.file = match;
        LOG_TRACE(
            RTSupport::Log::rt,
            "aot: unit \"{}\" bound to {} ({} machine-code methods)",
            unit.packageName,
            match->GetPath(),
            declared
        );
    }
}

RegisteredUnit const* FindUnit(Image::FileId file)
{
    for (auto& unit : RegisteredUnits()) {
        if (unit.file != nullptr && unit.file->id == file) {
            return &unit;
        }
    }
    return nullptr;
}

char const* BodyAddress(RegisteredUnit const& unit, uint32_t defIndex)
{
    auto defTable = unit.descriptor + ReadW32(unit.descriptor, DefTable);
    return defTable + ReadW32(defTable, defIndex * sizeof(int32_t));
}

/// Table `field` of the descriptor, as the address of its first entry.
template <Field field> static void** TableOf(RegisteredUnit const& unit)
{
    return reinterpret_cast<void**>(
        const_cast<char*>(unit.descriptor) + ReadW32(unit.descriptor, field)
    );
}

void** FuncSlot(RegisteredUnit const& unit, uint32_t index) { return TableOf<FuncTable>(unit) + index; }

void** FuhSlot(RegisteredUnit const& unit, uint32_t index) { return TableOf<FuhTable>(unit) + index; }

bool BeginFill(RegisteredUnit const& unit, uint32_t index, void* fuh)
{
    auto slot      = reinterpret_cast<std::atomic<void*>*>(FuhSlot(unit, index));
    void* expected = nullptr;
    return slot->compare_exchange_strong(expected, fuh, std::memory_order_acq_rel);
}

} // namespace Engine::Aot
