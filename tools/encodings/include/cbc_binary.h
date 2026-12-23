#ifndef CBC_BINARY_H
#define CBC_BINARY_H

#include "cbc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Encoding requires a validated semantic file, collects its shared values and plans their
// binary layout, then writes executable CBC with resolved references and positions.
// The input stays unchanged; the returned bytes are independent of its lifetime.
//
// Serialize a validated file snapshot as executable CBC version 1 without changing file.
// Return 1 on success, 0 on failure. Supply an empty result; release successful
// output with cbc_buffer_release. Failure leaves result empty; prior output is
// not released. Optional error receives NULL on success or borrowed diagnostic
// text, which a later encoding call on the same thread may overwrite.
int cbc_encode_binary(CbcFile* file, CbcValue root, CbcBuffer* result, char const** error);

#ifdef __cplusplus
}
#endif

#endif
