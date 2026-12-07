#pragma once
#include "interpreter/code.h"
#include "interpreter/literals.h"
#include "utils/ostream.h"

namespace Cbc {
namespace RT {

void Log(Interpretation::Code code, Stream::Output& stream);
void Log(Interpretation::LiteralTable* table, Stream::Output& stream, uint8_t* cursor, uint8_t* start, int64_t funcCtr);

} // namespace RT
} // namespace Cbc
