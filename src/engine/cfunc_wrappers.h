#pragma once

#include <string_view>

#include "cbc_engine.h"

namespace Engine {

CbcStatus RegisterCFuncWrappers(CbcCFuncWrapper const* wrappers, size_t count);
CbcCFuncWrapperAddress FindCFuncWrapper(std::string_view typeName, std::string_view funcName);

} // namespace Engine
