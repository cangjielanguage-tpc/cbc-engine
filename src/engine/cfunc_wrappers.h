#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace Engine {

extern "C" {
using CFuncWrapperAddress = void (*)(void);
}

using CFuncWrapperKey = std::pair<std::string, std::string>;

struct CFuncWrapperKeyHash {
    std::size_t operator()(const CFuncWrapperKey& key) const noexcept
    {
        std::hash<std::string> hash;
        auto typeHash = hash(key.first);
        return typeHash ^ (hash(key.second) + 0x9e3779b9U + (typeHash << 6) + (typeHash >> 2));
    }
};

using CFuncWrappers = std::unordered_map<CFuncWrapperKey, CFuncWrapperAddress, CFuncWrapperKeyHash>;

bool RegisterCFuncWrappers(CFuncWrappers&& wrappers);
CFuncWrapperAddress FindCFuncWrapper(std::string_view typeName, std::string_view funcName);

} // namespace Engine
