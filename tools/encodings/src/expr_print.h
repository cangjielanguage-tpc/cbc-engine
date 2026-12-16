#ifndef EXPR_PRINT_H
#define EXPR_PRINT_H

#include "expressions.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EXPR_OK,
    EXPR_STOPPED,
    EXPR_ERR_ARGUMENT,
    EXPR_ERR_ENTITY,
    EXPR_ERR_TAG,
    EXPR_ERR_CYCLE,
    EXPR_ERR_LIMIT,
    EXPR_ERR_WRITE,
    EXPR_ERR_VISITOR,
    EXPR_ERR_MEMORY,
    EXPR_ERR_LIST
} ExprStatus;

typedef enum {
    EXPR_VISIT_CONTINUE,
    EXPR_VISIT_SKIP_CHILDREN,
    EXPR_VISIT_STOP,
    EXPR_VISIT_ERROR
} ExprVisitAction;

typedef struct {
    uint32_t max_depth;
    uint64_t max_work;
} ExprVisitOptions;

typedef struct {
    ExprStatus status;
    Entity entity;
    uint32_t depth;
    Entity path[256];
} ExprDiagnostic;

typedef struct ExprTraversal ExprTraversal;
typedef struct {
    ExprVisitAction (*visit)(void* context, ExprTraversal* traversal,
                            Entity entity, Tag tag, Expression const* value);
} ExprVisitor;

typedef int (*ExprWrite)(void* context, char const* bytes, size_t size);

typedef struct {
    int indented;
    uint32_t indent_width;
    size_t max_output;
    ExprVisitOptions traversal;
} ExprPrintOptions;

typedef struct {
    Arena* arena;
    char* data;
    size_t size;
    size_t capacity;
} ExprStringSink;

typedef struct {
    char* data;
    size_t size;
    size_t capacity;
} ExprBufferSink;

ExprStatus expr_visit(ExprUniverse const* universe, Entity root,
                      ExprVisitor const* visitor, void* context,
                      ExprVisitOptions const* options, ExprDiagnostic* diagnostic);
ExprStatus expr_visit_child(ExprTraversal* traversal, Entity child);
ExprStatus expr_visit_children(ExprTraversal* traversal, EntityList const* children);
ExprStatus expr_visit_fail(ExprTraversal* traversal, ExprStatus status);
ExprStatus expr_print(ExprUniverse const* universe, Entity root,
                      ExprPrintOptions const* options, ExprWrite write,
                      void* context, ExprDiagnostic* diagnostic);
int expr_string_write(void* context, char const* bytes, size_t size);
int expr_buffer_write(void* context, char const* bytes, size_t size);
ExprStatus expr_print_string(ExprUniverse const* universe, Entity root,
                             ExprPrintOptions const* options, Arena* arena,
                             char const** result, size_t* size,
                             ExprDiagnostic* diagnostic);

#ifdef __cplusplus
}
#endif

#endif
