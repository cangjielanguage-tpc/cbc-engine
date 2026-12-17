#include "symbols.h"
#include "utils/assertion.h"

namespace Cbc {
namespace Emitter {

constexpr int32_t INVALID_POSITION = -1;

Label Symbols::NewLabel()
{
    auto id = (uint32_t)labelPositions.Size();
    labelPositions.PushBack(INVALID_POSITION);
    return Label(id);
}

void Symbols::Bind(Label label, int32_t position)
{
    ASSERTION(labelPositions.At(label.id) == INVALID_POSITION, "Already initialized");
    labelPositions.At(label.id) = position;
}

int32_t Symbols::LabelPosition(Label label) const
{
    auto position = labelPositions.At(label.id);
    ASSERTION(position != INVALID_POSITION, "Label is not bound");
    return position;
}

int32_t Fixup::Distance(Symbols const& symbols) const
{
    return symbols.LabelPosition(label) - this->position - Size();
}

} // namespace Emitter
} // namespace Cbc
