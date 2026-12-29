#include "flags.h"
#include "utils/ostream.h"

namespace Image {

Stream::Output& operator<<(Stream::Output& stream, MethodRefFlags flags)
{
    for (MethodRefFlag flag : MethodRefFlag::values) {
        if (flags.Is(flag)) {
            stream << " " << flag;
        }
    }
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, TypeFlags flags)
{
    stream << flags.GetAccessKind() << " " << flags.GetTypeKind();
    for (TypeFlag flag : TypeFlag::values) {
        if (flags.Is(flag)) {
            stream << " " << flag;
        }
    }
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, MethodFlags flags)
{
    stream << flags.GetAccessKind();
    for (MethodFlag flag : MethodFlag::values) {
        if (flags.Is(flag)) {
            stream << " " << flag;
        }
    }
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, FieldFlags flags)
{
    stream << flags.GetAccessKind();
    for (FieldFlag flag : FieldFlag::values) {
        if (flags.Is(flag)) {
            stream << " " << flag;
        }
    }
    return stream;
}

Stream::Output& operator<<(Stream::Output& stream, FieldFlag flag) { return stream << flag.ToString(); }

Stream::Output& operator<<(Stream::Output& stream, TypeFlag flag) { return stream << flag.ToString(); }

Stream::Output& operator<<(Stream::Output& stream, MethodFlag flag) { return stream << flag.ToString(); }

Stream::Output& operator<<(Stream::Output& stream, MethodRefFlag flag) { return stream << flag.ToString(); }

Stream::Output& operator<<(Stream::Output& stream, MethodAbiKind kind)
{
    return stream << [kind]() {
        switch (kind) {
            case MethodAbiKind::STATIC:         return "STATIC";
            case MethodAbiKind::HAS_THIS_TI:    return "THIS_TI";
            case MethodAbiKind::MUT:            return "MUT";
            case MethodAbiKind::REF_RECEIVER:   return "REF_RECEIVER";
            case MethodAbiKind::REC_RECEIVER:   return "REC_RECEIVER";
            case MethodAbiKind::PRIM_RECEIVER:  return "PRIM_RECEIVER";
            case MethodAbiKind::FPRIM_RECEIVER: return "FPRIM_RECEIVER";
            default:                            ASSERT(false); return "<invalid>";
        }
    }();
}

template <typename T> static std::string Str(T const* t)
{
    Stream::StringBuffer buf;
    buf << *t;
    return buf.ToString();
}

std::string TypeFlags::ToString() const { return Str(this); }

std::string FieldFlags::ToString() const { return Str(this); }

std::string MethodFlags::ToString() const { return Str(this); }

std::string MethodRefFlags::ToString() const { return Str(this); }

} // namespace Image
