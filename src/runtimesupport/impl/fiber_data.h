#ifndef RTSUPPORT_FIBER_DATA_H
#define RTSUPPORT_FIBER_DATA_H

#include "RTInterface.h"
#include "interpreter/ectype.h"

namespace Interpretation {

struct FiberData {
    DYN_CJThreadSpecificData header {};
    Ectype ectype;
};

static_assert(offsetof(FiberData, header) == 0);
static_assert(offsetof(FiberData, ectype) == THREAD_DATA_ECTYPE_OFFSET);
static_assert(offsetof(DYN_CJThreadSpecificData, tld) == 0);

} // namespace Interpretation

#endif
