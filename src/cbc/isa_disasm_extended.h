#pragma once

#include "cbc/isa_disasm.h"

#ifdef CBC_ENGINE_ENABLE_ISA_FORMATTING

namespace Cbc {

extern bool g_IsRawDisasmEnabled;

void EnableRawDisasm();

void RawDisasm(Stream::Output& stream, Cbc::MethodCode code);
void RawDisasm(Stream::Output& stream, Decoder::FatByteReader reader);
void RawDisasm(Stream::Output& stream, uint8_t* start, uint8_t* end);
void DisasmRange(Stream::Output& stream, Decoder::FatByteReader reader, Resolution::Resolver* resolver);
void DisasmRange(Stream::Output& stream, uint8_t* start, uint8_t* end, Resolution::Resolver* resolver);

} // namespace Cbc

#endif
