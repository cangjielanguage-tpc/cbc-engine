#pragma once

#include "function_handle.h"

namespace Interpretation {

/// Acquire trampoline to the interpreter for given function handle.
void* GetDirectCallTrampoline(DynamicFunctionHandle* fuh);

/// Returns appropriate I2Call adapter for given method.
/// Expects that method is dynamic (cbc).
C2Call PrepareC2Call(Engine::Session& session, Image::Identifier<Image::MethodDefinition> methodDef);

/// Entry into a compiler-emitted AOT body. There is no bytecode to prepare, so
/// a machine-code method's handle points its `c2call` here instead: the stub
/// resolves the method and continues into the body.
C2Call AotEntryC2Call();

} // namespace Interpretation