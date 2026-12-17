#ifndef CBC_PRINT_H
#define CBC_PRINT_H

#include "expr_print.h"

#ifdef __cplusplus
extern "C" {
#endif

ExprStatus cbc_print(ExprUniverse const* universe, Entity root,
                     ExprPrintOptions const* options, ExprWrite write,
                     void* context);
// Returns arena-owned CBC text and length excluding NUL; partial text survives errors.
ExprStatus cbc_print_string(ExprUniverse const* universe, Entity root,
                            ExprPrintOptions const* options, Arena* arena,
                            char const** result, size_t* size);

#ifdef __cplusplus
}
#endif
#endif
