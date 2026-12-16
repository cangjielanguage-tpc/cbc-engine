#include "implicit_exceptions.h"

#include "utils/assertion.h"

namespace Interpretation {

[[noreturn]] static void MissingImplicitThrower(int kind)
{
    FATAL(
        "implicit exception %d was raised, but no thrower is available: the helper package "
        "cangjie.runtime.cbcengine.helper is not loaded",
        kind
    );
}

void SetImplicitThrower(void (*&slot)(int), void* thrower)
{
    if (thrower != nullptr) {
        slot = reinterpret_cast<void (*)(int)>(thrower);
    } else if (slot == nullptr) {
        slot = &MissingImplicitThrower;
    }
}

} // namespace Interpretation
