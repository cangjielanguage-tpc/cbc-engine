#include "cfunc_wrappers.h"

#include <mutex>

namespace Engine {
namespace {

struct CFuncWrapperRegistry {
    std::mutex lock;
    CFuncWrappers wrappers;
};

CFuncWrapperRegistry& GetRegistry()
{
    // Library constructors can register before the engine instance exists.
    static CFuncWrapperRegistry registry;
    return registry;
}

} // namespace

bool RegisterCFuncWrappers(CFuncWrappers&& wrappers)
{
    auto& registry = GetRegistry();
    std::lock_guard guard(registry.lock);
    for (const auto& [name, address] : wrappers) {
        auto it = registry.wrappers.find(name);
        if (it != registry.wrappers.end() && it->second != address) {
            return false;
        }
    }
    registry.wrappers.merge(wrappers);
    return true;
}

CFuncWrapperAddress FindCFuncWrapper(std::string_view typeName, std::string_view funcName)
{
    auto& registry = GetRegistry();
    std::lock_guard guard(registry.lock);
    auto it = registry.wrappers.find({ std::string(typeName), std::string(funcName) });
    return it != registry.wrappers.end() ? it->second : nullptr;
}

} // namespace Engine
