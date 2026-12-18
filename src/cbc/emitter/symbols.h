#ifndef CBC_EMITTER_SYMBOLS_H
#define CBC_EMITTER_SYMBOLS_H

#include <cstdint>
#include "cbc/emitter/segment.h"

namespace Cbc {
namespace Emitter {

class Label {
public:
    uint32_t const id;

private:
    friend class Symbols;

    inline Label(uint32_t _id) : id(_id) {}
};

/// Tracks bytecode positions of branch targets and metadata labels.
class Symbols {
public:
    Symbols() = default;
    Label NewLabel();
    void Bind(Label label, int32_t position);
    int32_t LabelPosition(Label label) const;

private:
    Utils::Vector<int32_t> labelPositions;
};

class Fixup {
public:
    explicit Fixup(Label target) : label(target) {}

    virtual ~Fixup() {}

    // Returns the distance from the end of the instruction to the target.
    int32_t Distance(Symbols const& symbols) const;

    virtual int32_t Size() const = 0;
    virtual void Resolve(Segment& segment, Symbols const& symbols) const = 0;

protected:
    friend class Emitter;
    Label label;
    int32_t position;
};

} // namespace Emitter
} // namespace Cbc

#endif // CBC_EMITTER_SYMBOLS_H
