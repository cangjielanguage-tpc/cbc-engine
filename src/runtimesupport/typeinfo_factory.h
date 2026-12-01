#pragma once

#include "engine/engine.h"
#include "engine/terms.h"
#include "engine/typeinfo_manager.h"
#include "runtimesupport/runtime.h"
#include <optional>

namespace RTSupport {

struct TypeInfoManager : public Engine::TypeInfoManager {
    struct Fixup {
        Engine::GlobalTerm term;
        TypeInfo* location;
    };

    /// Register partially initialized typeInfo to allow recursive queries during typeinfo creation.
    virtual void RegisterPartial(Engine::GlobalTerm term, TypeInfo typeInfo) = 0;

private:
    Utils::Vector<Fixup> fixups;
};

/// Performs creation of type info for the given instance of term.
/// Note, that this method can use TypeInfoManager to query `TypeInfo` of other terms,
/// but do not queries `TypeInfo` for the term provided.
///
/// In case of resolution errors, nullopt is returned.
///
/// Note that TypeInfo creation can be used as part of `TypeInfoManager::AcquireTypeInfo` query,
/// which must be thread-safe.
/// To prevent deadlocks on recursive queries, safe implementation of `TypeInfoManager` is passed explicitly.
std::optional<TypeInfo> CreateTypeInfo(Engine::Session& session, TypeInfoManager& manager, Engine::GlobalTerm term);

/// Fills `Interpretation::builtinTypeInfos` with engine-built type infos of the primitive types.
/// Built the same way as the other engine-provided type infos (VArray, Tuple, ...), so it does
/// not query the AOT runtime and succeeds at any initialization point, even when no AOT library
/// is loaded yet.
///
/// Must be called once during engine initialization, before any emitter or interpreter run:
/// the emitter reads the array at emit time to bake type info pointers into bytecode.
void InitBuiltinTypeInfos();

/// Installs extension data built from the image `extend <builtin>` declarations into
/// `Interpretation::builtinTypeInfos` type infos (in-place, see typeinfo_factory.cpp).
///
/// Must be called after the engine is loaded and the runtime bridge is initialized
/// (building the tables queries type infos of interfaces), but before any interpreted
/// code performs an interface call on a boxed builtin.
///
/// Synchronizes internally: concurrent and repeated calls wait until the first
/// one has installed the tables.
void AugmentBuiltinTypeInfos(Engine::Session& session);

/// Cheap check for hot dispatch paths: true once AugmentBuiltinTypeInfos has completed.
bool BuiltinTypeInfosAugmented();

/// Reconstruct term based on TypeInfo being provided.
/// Expects that `ti` is not CBC provided!
Engine::GlobalTerm ReconstructTerm(Engine::Session& session, TypeInfoManager& manager, TypeInfo ti);

} // namespace RTSupport
