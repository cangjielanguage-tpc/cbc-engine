#pragma once

#include "utils/vector.h"
#include <string_view>

namespace RTSupport::RuntimeIntrinsics {

/// Registry of runtime intrinsics installed through the staging interface
/// (see the INTRINSIC_* tokens in cbc_engine.h). Tokens are stored by the
/// runtime symbol name (without the `:0` token suffix) and are looked up by
/// the AOT call resolution when no dependency table can provide the symbol.
///
/// Header-only: it is consulted from cbc_lib (resolution) and populated from
/// cbcengine (staging), while the runtimesupport sources are not a part of
/// cbc_lib.

struct Entry {
    std::string_view name;
    void* symbol;
};

inline Utils::Vector<Entry>& Entries()
{
    static Utils::Vector<Entry> entries;
    return entries;
}

inline void Install(char const* token, void* symbol)
{
    std::string_view name { token };
    // Strip the stable `:0` suffix to get the runtime symbol name.
    if (name.size() >= 2 && name.substr(name.size() - 2) == ":0") {
        name.remove_suffix(2);
    }
    for (auto& entry : Entries()) {
        if (entry.name == name) {
            entry.symbol = symbol;
            return;
        }
    }
    Entries().EmplaceBack(Entry { name, symbol });
}

inline void* Find(std::string_view name)
{
    for (auto& entry : Entries()) {
        if (entry.name == name) {
            return entry.symbol;
        }
    }
    return nullptr;
}

} // namespace RTSupport::RuntimeIntrinsics
