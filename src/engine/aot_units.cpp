#include "engine/aot_units.h"

#include "asm_export.h"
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

char const* Fingerprint(CbcAotDescriptor const& descriptor)
{
    return static_cast<char const*>(Bytes(descriptor, descriptor.fingerprint));
}

char const* Body(CbcAotDescriptor const& descriptor, uint32_t defIndex)
{
    auto table     = static_cast<char const*>(Bytes(descriptor, descriptor.defTable));
    int32_t offset = 0;
    std::memcpy(&offset, table + defIndex * sizeof(offset), sizeof(offset));
    return table + offset;
}

void* SlotTable(RegisteredUnit const& unit, uint32_t index)
{
    return static_cast<char*>(Bytes(*unit.descriptor, unit.descriptor->slotTable)) + index * AOT_SLOT_SIZE;
}

void* Trampoline(RegisteredUnit const& unit, uint32_t index)
{
    return static_cast<char*>(Bytes(*unit.descriptor, unit.descriptor->trampTable)) + index * AOT_TRAMP_SIZE;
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

/// The `.cbc` file that declares `fingerprint` as its own. The fingerprint is
/// the only thing the two artifacts share, so the file's own name plays no
/// part.
static Image::CbcFile const* FindFile(Session& session, char const* fingerprint)
{
    for (auto& file : session.GetEngine().Files()) {
        auto declared = file.GetFingerprint();
        if (declared.has_value() && Decode::Read(session, *declared) == fingerprint) {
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
        unit.fingerprint = Fingerprint(*link->descriptor);

        auto const* match = FindFile(session, unit.fingerprint);
        if (match == nullptr) {
            LOG_WARN(
                RTSupport::Log::rt,
                "aot: unit \"{}\" has no matching .cbc file",
                unit.fingerprint
            );
            continue;
        }

        unit.file                       = match;
        unitsByFile[static_cast<size_t>(match->id)] = &unit;
        LOG_TRACE(
            RTSupport::Log::rt,
            "aot: unit \"{}\" bound to {} ({} machine-code methods)",
            unit.fingerprint,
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
/// claimed with a compare-exchange against zero: the handle is the claim, and
/// the target is published after it. Returns `false` when the slot was already
/// claimed, which is the case for every call site of a prepared method.
bool FillSlot(RegisteredUnit const& unit, uint32_t index, void* fuh, void* target)
{
    auto slot      = reinterpret_cast<std::atomic<void*>*>(SlotTable(unit, index));
    void* expected = nullptr;
    if (!slot->compare_exchange_strong(expected, fuh, std::memory_order_acq_rel)) {
        return false;
    }
    auto targetSlot = reinterpret_cast<std::atomic<void*>*>(
        static_cast<char*>(SlotTable(unit, index)) + AOT_SLOT_TARGET_OFFSET
    );
    targetSlot->store(target, std::memory_order_release);
    return true;
}

} // namespace Engine::Aot
