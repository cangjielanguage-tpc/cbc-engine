#pragma once

#include "utils/assertion.h"
#include "utils/vector.h"

#include <optional>
#include <stdint.h>
#include <unistd.h>
#include <unordered_map>
#include <variant>
#ifdef CBC_ENGINE_ENABLE_INLINER
#include <vector>
#endif

namespace Cbc {

namespace Emitter {
class Emitter;
class Label;
} // namespace Emitter

enum InstructionType {
    CBC,
    REWRITTEN
};

#ifdef CBC_ENGINE_ENABLE_INLINER
struct RewrittenCodeEdit {
    uint32_t oldBegin;
    uint32_t oldEnd;
    uint32_t newSize;
};

std::optional<uint32_t> RelocateRewrittenPosition(uint32_t oldPosition, const std::vector<RewrittenCodeEdit>& edits);

#endif
class InstructionOffsetsIndex {
    using Offset = uint32_t;

public:
    static InstructionOffsetsIndex Create(
        Emitter::Emitter const& emitter, std::unordered_map<ssize_t, Emitter::Label> labels
    );

    int Length();

    bool IsEmpty() { return Length() == 0; }

    std::optional<Offset> FindMappedOffset(InstructionType type, Offset srcOffset) const;

#ifdef CBC_ENGINE_ENABLE_INLINER
    std::optional<Offset> FindContainingCbcOffset(Offset rtOffset) const;

    InstructionOffsetsIndex RelocateRewrittenOffsets(const std::vector<RewrittenCodeEdit>& edits, uint32_t base = 0)
        const;

#endif
private:
    Utils::Vector<Offset> cbcOffsets = {};
    Utils::Vector<Offset> rtOffsets  = {};

    bool OffsetsAreInAscendingOrder(Utils::Vector<Offset> const& offsets);
};

}; // namespace Cbc
