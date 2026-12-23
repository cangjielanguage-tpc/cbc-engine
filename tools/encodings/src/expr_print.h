#ifndef EXPR_PRINT_H
#define EXPR_PRINT_H
#include "cbc.h"
#include "expressions.h"
#ifdef __cplusplus
extern "C" {
#endif
void expr_print(ExprUniverse const* universe, Entity root, CbcWrite write, void* context);
#ifdef __cplusplus
}
#endif
#endif
