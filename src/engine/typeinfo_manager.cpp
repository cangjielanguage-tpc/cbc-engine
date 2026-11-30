#include "typeinfo_manager.h"
#include "engine/engine.h"
#include "engine/resolving_output.h"
#include "engine/terms.h"
#include "runtimesupport/runtime.h"
#include "runtimesupport/typeinfo_factory.h"
#include "utils/assertion.h"
#include "utils/logger.h"
#include "utils/ostream.h"
#include <mutex>
#include <optional>
#include <variant>

namespace Engine {

using TypeInfo = RTSupport::TypeInfo;

struct Failed {
} failed;

struct Pending {
    TypeInfo ti;
} pending;

using ResolutionState = std::variant<TypeInfo, Failed, Pending>;

struct TermHasher {
    uint64_t operator()(GlobalTerm const& term) const { return term.Hash(); }
};

struct BasicTypeInfoManager : public RTSupport::TypeInfoManager {
    std::optional<RTSupport::TypeInfo> AcquireTypeInfo(Session& session, GlobalTerm term) override
    {
        if (term.GetKind() == TermKind::BOX) {
            term = term.Subterm(0);
        }
        auto it = storage.find(term);
        if (storage.end() != it) {
            auto state = it->second;
            if (std::holds_alternative<TypeInfo>(state)) {
                return std::get<TypeInfo>(state);
            } else if (std::holds_alternative<Failed>(state)) {
                return std::nullopt;
            } else if (std::holds_alternative<Pending>(state)) {
                // recursive access
                auto ti = std::get<Pending>(state).ti;
                if (ti.Raw() == nullptr) {
                    return std::nullopt;
                }
                return ti;
            }
        }

        storage.insert_or_assign(term, Pending {});

        auto result = RTSupport::CreateTypeInfo(session, *this, term);
        if (result.has_value()) {
            typesWithoutUUID.PushBack(std::make_pair(term, *result));
            storage.insert_or_assign(term, result.value());
        } else {
            storage.insert_or_assign(term, failed);
        }

        return result;
    }

    GlobalTerm AcquireTerm(Session& session, TypeInfo ti) override
    {
        auto uuid = RTSupport::MetaInfo::GetUUID(ti);
        auto it   = uuidMap.find(uuid);
        if (it != uuidMap.end()) {
            return it->second;
        }
        // unknown uuid -> aot type was provided
        // We need to accurately reconstruct term.
        auto term = RTSupport::ReconstructTerm(session, *this, ti);
        uuidMap.insert_or_assign(uuid, term);
        storage.insert_or_assign(term, ti);
        return term;
    }

    void RegisterPartial(GlobalTerm term, TypeInfo typeInfo) override
    {
        storage.insert_or_assign(term, Pending { typeInfo });
    }

    void RegisterUUID(GlobalTerm term, RTSupport::TypeInfoUUID uuid) override
    {
        uuidMap.insert_or_assign(uuid, term);
    }

    void HandleUUIDs(Session& session)
    {
        for (auto [t, ti] : typesWithoutUUID) {
            auto uuid = RTSupport::MetaInfo::GetUUID(ti);
            if (auto it = uuidMap.find(uuid); it != uuidMap.end() && it->second != t) {
                // The `result` Typeinfo already been created before,
                // which is possible only if we incorrectly reconstructed term
                // from TypeInfo.
                GlobalTerm term = it->second;
                Stream::StringBuffer buf;
                Stream::ResolvingOutput out(session, buf);
                out << term;
                auto found = buf.ToCString();
                buf.Clear();
                out << t;
                auto added = buf.ToCString();
                FATAL("Unexpected UUID associated term. uuid=%d, ti=%s, found=%s", uuid, added, found);
            }
            uuidMap.insert_or_assign(uuid, t);
        }
        typesWithoutUUID.Clear();
    }

protected:
    Utils::Vector<std::pair<GlobalTerm, TypeInfo>> typesWithoutUUID;
    std::unordered_map<GlobalTerm, ResolutionState, TermHasher> storage;
    std::unordered_map<RTSupport::TypeInfoUUID, GlobalTerm> uuidMap;
};

struct LockedTypeInfoManager : public TypeInfoManager {
    std::optional<RTSupport::TypeInfo> AcquireTypeInfo(Session& session, GlobalTerm term) override
    {
        std::lock_guard guard(lock);
        auto ti = unsafe.AcquireTypeInfo(session, term);
        unsafe.HandleUUIDs(session);
        return ti;
    }

    GlobalTerm AcquireTerm(Session& session, RTSupport::TypeInfo ti) override
    {
        std::lock_guard guard(lock);
        return unsafe.AcquireTerm(session, ti);
    }

private:
    BasicTypeInfoManager unsafe;

    // Recursive mutexes are avoided intentionally.
    std::mutex lock;
};

std::unique_ptr<TypeInfoManager> TypeInfoManager::NewInstance() { return std::make_unique<LockedTypeInfoManager>(); }

std::optional<RTSupport::TypeInfo> TypeInfoManager::AcquireTypeInfo(Session& session, Term& term)
{
    auto gterm = TermManager::Of(session).Globalize(term);
    return AcquireTypeInfo(session, gterm);
}

} // namespace Engine
