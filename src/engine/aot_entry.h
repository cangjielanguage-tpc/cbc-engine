#pragma once

#include "engine/identifiers.h"

namespace Engine {
class Session;
}

namespace Engine::Aot {

/// Resolves a compiler-emitted method and returns the body to continue into.
char const* PrepareBody(Session& session, Image::Identifier<Image::MethodDefinition> method);

} // namespace Engine::Aot
