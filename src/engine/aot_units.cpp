#include "engine/aot_units.h"

#include "engine/decode/reader.h"
#include "engine/engine.h"
#include "utils/logger.h"
#include "utils/vector.h"
#include "utils/rt_logger.h"

#include <atomic>
#include <cstdint>
#include <cstring>

namespace Engine::Aot {

/// Process-wide and engine independent: `.init_array` runs before the engine
/// exists, so the registry can not live in it. Registration only prepends to
/// the list and needs no lock: each unit owns its own node, and the head is
/// published with a release store.
static std::atomic<CbcAotLink*> registeredUnits {nullptr};

/// Everything registration knew, resolved against the engine once the files are
/// loaded. Empty before `BindUnits`.
static Utils::Vector<RegisteredUnit> units;

/// Unit per `.cbc` file id, so that the reverse lookup is one indexed read.
static Utils::Vector<RegisteredUnit const*> unitsByFile;

void* Bytes(CbcAotDescriptor const& descriptor, int32_t offset)
{
    return const_cast<char*>(reinterpret_cast<char const*>(&descriptor)) + offset;
}

char const* PackageName(CbcAotDescriptor const& descriptor)
{
    return static_cast<char const*>(Bytes(descriptor, descriptor.name));
}

char const* Body(CbcAotDescriptor const& descriptor, uint32_t defIndex)
{
    auto table     = static_cast<char const*>(Bytes(descriptor, descriptor.defTable));
    int32_t offset = 0;
    std::memcpy(&offset, table + defIndex * sizeof(offset), sizeof(offset));
    return table + offset;
}

void* FuncSlot(RegisteredUnit const& unit, uint32_t index)
{
    return static_cast<void**>(Bytes(*unit.descriptor, unit.descriptor->funcTable)) + index;
}

void* FuhSlot(RegisteredUnit const& unit, uint32_t index)
{
    return static_cast<void**>(Bytes(*unit.descriptor, unit.descriptor->fuhTable)) + index;
}

void RegisterUnit(CbcAotDescriptor const* descriptor, CbcAotLink* link)
{
    link->descriptor = descriptor;
    link->next       = registeredUnits.load(std::memory_order_relaxed);
    while (!registeredUnits.compare_exchange_weak(
        link->next, link, std::memory_order_release, std::memory_order_relaxed
    )) {
    }
}

/// The `.cbc` file that declares `packageName` as its fingerprint. The
/// fingerprint is the only thing the two artifacts share, so the file's own
/// name plays no part.
static Image::CbcFile const* FindFile(Session& session, char const* packageName)
{
    for (auto& file : session.GetEngine().Files()) {
        auto fingerprint = file.GetFingerprint();
        if (fingerprint.has_value() && Decode::Read(session, *fingerprint) == packageName) {
            return &file;
        }
    }
    return nullptr;
}

void BindUnits(Session& session)
{
    auto& engine = session.GetEngine();

    size_t registered = 0;
    for (auto link = registeredUnits.load(std::memory_order_acquire); link != nullptr; link = link->next) {
        registered += 1;
    }

    // The units are pointed at from `unitsByFile`, so they are all in place
    // before any pointer is taken.
    units.Clear();
    units.Resize(registered);
    unitsByFile.Resize(engine.Files().Size());
    for (auto& slot : unitsByFile) {
        slot = nullptr;
    }

    size_t index = 0;
    for (auto link = registeredUnits.load(std::memory_order_acquire); link != nullptr; link = link->next) {
        auto& unit       = units[index];
        index           += 1;
        unit.descriptor  = link->descriptor;
        unit.packageName = PackageName(*link->descriptor);

        auto const* match = FindFile(session, unit.packageName);
        if (match == nullptr) {
            LOG_WARN(
                RTSupport::Log::rt,
                "aot: unit \"{}\" has no matching .cbc file",
                unit.packageName
            );
            continue;
        }

        unit.file                       = match;
        unitsByFile[static_cast<size_t>(match->id)] = &unit;
        LOG_TRACE(
            RTSupport::Log::rt,
            "aot: unit \"{}\" bound to {} ({} machine-code methods)",
            unit.packageName,
            match->GetPath(),
            unit.descriptor->defCount
        );
    }
}

RegisteredUnit const* FindUnit(Image::FileId file)
{
    auto index = static_cast<size_t>(file);
    return index < unitsByFile.Size() ? unitsByFile[index] : nullptr;
}

char const* BodyAddress(RegisteredUnit const& unit, uint32_t defIndex)
{
    return Body(*unit.descriptor, defIndex);
}

/// Both tables live in the unit's `.bss`, so they start zeroed and the slot is
/// claimed with a compare-exchange against zero.
bool FillSlot(RegisteredUnit const& unit, uint32_t index, void* fuh, void* target)
{
    auto slot      = reinterpret_cast<std::atomic<void*>*>(FuhSlot(unit, index));
    void* expected = nullptr;
    if (!slot->compare_exchange_strong(expected, fuh, std::memory_order_acq_rel)) {
        return false;
    }
    reinterpret_cast<std::atomic<void*>*>(FuncSlot(unit, index))->store(target, std::memory_order_release);
    return true;
}

} // namespace Engine::Aot
