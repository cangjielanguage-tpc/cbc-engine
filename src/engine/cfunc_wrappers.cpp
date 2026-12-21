#include "cfunc_wrappers.h"

#include <functional>
#include <unordered_map>
#include <utility>

namespace Engine {
namespace {

using CFuncWrapperKey = std::pair<std::string_view, std::string_view>;

struct CFuncWrapperKeyHash {
    size_t operator()(const CFuncWrapperKey& key) const noexcept
    {
        std::hash<std::string_view> hash;
        auto typeHash = hash(key.first);
        return typeHash ^ (hash(key.second) + 0x9e3779b9U + (typeHash << 6) + (typeHash >> 2));
    }
};

using CFuncWrappers = std::unordered_map<CFuncWrapperKey, CbcCFuncWrapperAddress, CFuncWrapperKeyHash>;

CFuncWrappers& GetCFuncWrappers()
{
    // Statically linked wrapper constructors may be invoked before globals are initialized.
    // So, registry is static variable and must be accessed using GetCFuncWrappers.
    static CFuncWrappers wrappers;
    return wrappers;
}

} // namespace

CbcStatus RegisterCFuncWrappers(CbcCFuncWrapper const* wrappers, size_t count)
{
    if (wrappers == nullptr && count != 0) {
        return CBC_INVALID_ARGUMENT;
    }

    auto& registry = GetCFuncWrappers();
    for (size_t i = 0; i < count; i++) {
        const auto& wrapper = wrappers[i];
        if (wrapper.typeName == nullptr || wrapper.typeName[0] == '\0' || wrapper.funcName == nullptr ||
            wrapper.funcName[0] == '\0' || wrapper.address == nullptr) {
            return CBC_INVALID_ARGUMENT;
        }

        auto [it, inserted] = registry.try_emplace({ wrapper.typeName, wrapper.funcName }, wrapper.address);
        if (!inserted && it->second != wrapper.address) {
            return CBC_AMBIGUOUS_RESOLUTION_ERROR;
        }
    }

    return CBC_OK;
}

CbcCFuncWrapperAddress FindCFuncWrapper(std::string_view typeName, std::string_view funcName)
{
    const auto& wrappers = GetCFuncWrappers();
    auto it              = wrappers.find({ typeName, funcName });
    return it != wrappers.end() ? it->second : nullptr;
}

} // namespace Engine
