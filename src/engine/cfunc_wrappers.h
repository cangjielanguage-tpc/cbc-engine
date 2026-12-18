#pragma once

#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace Engine {

extern "C" {
using CFuncWrapperAddress = void (*)(void);
}

using CFuncWrappers = std::map<std::pair<std::string, std::string>, CFuncWrapperAddress>;

bool RegisterCFuncWrappers(CFuncWrappers&& wrappers);
CFuncWrapperAddress FindCFuncWrapper(std::string_view typeName, std::string_view funcName);

} // namespace Engine
