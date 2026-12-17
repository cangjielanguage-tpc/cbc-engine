#pragma once

#include "runtimesupport/runtime.h"
#include <cstdint>

namespace Interpretation {

struct StringStorage {
    RTSupport::TypeInfo typeInfo;
    uint64_t size;
    char string[];
};

} // namespace Interpretation
