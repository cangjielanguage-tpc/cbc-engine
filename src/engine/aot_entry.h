#pragma once

#include "engine/identifiers.h"

namespace Engine {
class Session;
}

namespace Engine::Aot {

/// Resolves a compiler-emitted method and returns the body to continue into.
///
/// Called from `engine_aot_entry` with the call's arguments still in the ABI
/// registers. Every entry comes here, because machine code calls machine code
/// only through the engine; resolving again is cheap since the slots are
/// claimed against zero, so only the first entry does the work.
char const* PrepareBody(Session& session, Image::Identifier<Image::MethodDefinition> method);

} // namespace Engine::Aot
