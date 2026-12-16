#pragma once

#include "cbc/isa_parser.h"
#include "engine/engine.h"
#include "resolution/resolution.h"
#include "utils/logger.h"
#include <optional>
#include <string>

namespace Cbc {

extern Logging::Logger log;

std::optional<Interpretation::ExecBytecodeInfo> Rewrite(
    MethodCode code, Resolution::Resolver& resolver, Memory::Heap& heap
);
/// On failure, returns `nullopt` and describes the reason in `error`.
std::optional<Interpretation::ExecBytecodeInfo> Rewrite(
    Engine::Session& session, Image::Identifier<Image::MethodDefinition> method, Memory::Heap& heap, std::string& error
);

} // namespace Cbc
