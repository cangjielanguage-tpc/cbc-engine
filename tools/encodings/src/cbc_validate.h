#ifndef CBC_VALIDATE_H
#define CBC_VALIDATE_H
#include "cbc.h"
#include "cbc_encode.h"
#ifdef __cplusplus
extern "C" {
#endif
CbcValidationStatus cbc_validate_file(ExprUniverse const* universe, Entity root, CbcValidationError* error);
#ifdef __cplusplus
}
#endif
#endif
