#ifndef EXPR_PRINT_H
#define EXPR_PRINT_H

#include "expressions.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EXPR_OK,
    EXPR_ERR_ARGUMENT,
    EXPR_ERR_ENTITY,
    EXPR_ERR_TAG,
    EXPR_ERR_LIMIT,
    EXPR_ERR_LIST
} ExprStatus;

// Recursion limit: zero selects 256; larger values are clamped to 256.
typedef struct {
    uint32_t max_depth;
} ExprVisitOptions;

// Shared state for synchronous nested visits; valid only during callbacks.
typedef struct ExprTraversal ExprTraversal;
// Return to skip children; delegate to expr_visit_default to traverse them.
typedef struct {
    void (*visit)(void* context, ExprTraversal* traversal,
                  Entity entity, Tag tag, Expression const* value);
} ExprVisitor;

// Receives byte spans; the destination owns all write-error handling.
typedef void (*ExprWrite)(void* context, char const* bytes, size_t size);

// Compact by default; zero indent_width selects two spaces.
typedef struct {
    int indented;
    uint32_t indent_width;
    ExprVisitOptions traversal;
} ExprPrintOptions;

// Growable NUL-terminated output. Zero-initialize, then set the owning arena.
typedef struct {
    Arena* arena;
    char* data;
    size_t size;
    size_t capacity;
} ExprStringSink;

// Visits occurrences; errors are deferred and never suppress later siblings.
ExprStatus expr_visit(ExprUniverse const* universe, Entity root,
                      ExprVisitor const* visitor, void* context,
                      ExprVisitOptions const* options);
// Traverses list children through the active visitor; ignores scalar/invalid nodes.
void expr_visit_default(void* context, ExprTraversal* traversal,
                        Entity entity, Tag tag, Expression const* value);
// Visits one child using the shared depth limit.
void expr_visit_child(ExprTraversal* traversal, Entity child);
// Visits children in stored order; list links must be acyclic.
void expr_visit_children(ExprTraversal* traversal, EntityList const* children);
// Writes generic S-expressions; malformed nodes emit placeholders and defer errors.
ExprStatus expr_print(ExprUniverse const* universe, Entity root,
                      ExprPrintOptions const* options, ExprWrite write,
                      void* context);
// Formatting state borrowed by printer visitor callbacks.
typedef struct ExprPrinter ExprPrinter;
typedef enum {
    EXPR_PRINT_DEFAULT,
    EXPR_PRINT_GENERIC,
    EXPR_PRINT_SYMBOL,
    EXPR_PRINT_SIGNED
} ExprPrintStyle;
// Overrides node output; delegate to expr_printer_default or expr_printer_generic.
typedef struct {
    void (*visit)(void* context, ExprPrinter* printer,
                  Entity entity, Tag tag, Expression const* value);
} ExprPrintVisitor;

// Writes raw bytes.
void expr_printer_write(ExprPrinter* printer, char const* bytes, size_t size);
// Writes '(' and increases indentation depth.
void expr_printer_open(ExprPrinter* printer);
// Decreases indentation depth and writes ')'.
void expr_printer_close(ExprPrinter* printer);
// Writes a space, or an indented newline when nested and indentation is enabled.
void expr_printer_separator(ExprPrinter* printer, int nested);
int expr_printer_set_indented(ExprPrinter* printer, int indented);
// Prints a child with the requested style; generic ancestors remain generic.
void expr_printer_child(ExprPrinter* printer, Entity entity, ExprPrintStyle style);
// Overrides this child only, retaining shared traversal depth accounting.
void expr_printer_child_with_visitor(ExprPrinter* printer, Entity entity,
                                     ExprPrintVisitor const* visitor, void* context);
// Borrows a validated payload without visiting it or recording validation errors.
ExprStatus expr_printer_inspect(ExprPrinter* printer, Entity entity,
                                Tag* tag, Expression const** value);
// Prints the current node normally; children still use the active visitor.
void expr_printer_default(ExprPrinter* printer, Entity entity, Tag tag, Expression const* value);
// Prints the entire current subtree without custom recognition.
void expr_printer_generic(ExprPrinter* printer, Entity entity, Tag tag, Expression const* value);
// Prints using explicit visitor delegation and shared traversal limits.
ExprStatus expr_print_with_visitor(ExprUniverse const* universe, Entity root,
                                   ExprPrintOptions const* options, ExprWrite write,
                                   void* context,
                                   ExprPrintVisitor const* visitor, void* visitor_context);

// Appends bytes to an ExprStringSink and maintains NUL termination.
void expr_string_write(void* context, char const* bytes, size_t size);
// Returns arena-owned text and length excluding NUL, including partial text on errors.
ExprStatus expr_print_string(ExprUniverse const* universe, Entity root,
                             ExprPrintOptions const* options, Arena* arena,
                             char const** result, size_t* size);

#ifdef __cplusplus
}
#endif

#endif
