#pragma once

#include "isa_parser.h"
#include "resolution/resolution.h"
#include "utils/ostream.h"

namespace Cbc {

using DisasmFunction = void (*)(Stream::Output&, Cbc::MethodCode, Resolution::Resolver*);
extern DisasmFunction const Disasm;

inline void TryDisasm(Stream::Output& stream, Cbc::MethodCode code, Resolution::Resolver* resolver)
{
    if (Disasm) {
        Disasm(stream, code, resolver);
    }
}

} // namespace Cbc
