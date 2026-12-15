#ifndef EXPR_ENCODINGS_H
#define EXPR_ENCODINGS_H

#include "expressions.h"
#include <stdint.h>

enum {
    DECODE_OK = 0,
    DECODE_ERR_MAGIC = -1,
    DECODE_ERR_SIZE_MISMATCH = -2,
    DECODE_ERR_TOO_BIG = -3,
    DECODE_OUT_OF_BOUNDS = -4,
    DECODE_ERR_INCORRECT_FORMAT = -5,
    DECODE_ERR_CYCLE = -7,
};

void encode_expressions(ExprUniverse* exprs, Entity root, char** result, uint32_t* result_size);
int decode_expressions(char const* data, uint32_t size, ExprUniverse* universe, Entity* root);

#endif // EXPR_ENCODINGS_H
