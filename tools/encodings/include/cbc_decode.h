#ifndef CBC_DECODE_H
#define CBC_DECODE_H

#include "cbc.h"

namespace Engine {
class Session;
}

namespace Image {
struct FileId;
}

namespace CbcEncoding {

struct DecodeResult {
    CbcValue root;
    char const* error;
};

/* Copy a loaded engine image into an empty destination file; input arguments must be valid. */
DecodeResult DecodeFile(CbcFile* destination, Engine::Session& session, Image::FileId fileId);

} // namespace CbcEncoding

#endif
