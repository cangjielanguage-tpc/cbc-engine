#include "expr_print.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

struct ExprTraversal {
    ExprUniverse const* universe;
    ExprVisitor const* visitor;
    void* context;
    ExprVisitOptions options;
    ExprDiagnostic* diagnostic;
    ExprStatus status;
    uint64_t work;
    uint32_t depth;
    Entity path[256];
};

ExprStatus expr_visit_fail(ExprTraversal* traversal, ExprStatus status) {
    if (!traversal) return EXPR_ERR_ARGUMENT;
    if (traversal->status == EXPR_OK) {
        traversal->status = status;
        if (traversal->diagnostic) {
            ExprDiagnostic* diagnostic = traversal->diagnostic;
            diagnostic->status = status;
            diagnostic->depth = traversal->depth;
            diagnostic->entity = traversal->depth ? traversal->path[traversal->depth - 1] : ILLEGAL_ENTITY;
            memcpy(diagnostic->path, traversal->path, traversal->depth * sizeof(Entity));
        }
    }
    return traversal->status;
}

static ExprStatus consume_work(ExprTraversal* traversal) {
    if (traversal->status != EXPR_OK) return traversal->status;
    if (traversal->work >= traversal->options.max_work) return expr_visit_fail(traversal, EXPR_ERR_LIMIT);
    traversal->work++;
    return EXPR_OK;
}

static ExprStatus check_list(ExprTraversal* traversal, EntityList const* list) {
    EntityList const* slow = list;
    EntityList const* fast = list;
    while (fast != &entity_list_dummy) {
        if (consume_work(traversal) != EXPR_OK) return traversal->status;
        if (!fast || !fast->link) return expr_visit_fail(traversal, EXPR_ERR_LIST);
        fast = fast->link;
        if (fast == &entity_list_dummy) break;
        if (!fast->link || !slow) return expr_visit_fail(traversal, EXPR_ERR_LIST);
        fast = fast->link;
        slow = slow->link;
        if (fast == slow) return expr_visit_fail(traversal, EXPR_ERR_CYCLE);
    }
    return EXPR_OK;
}

ExprStatus expr_visit_children(ExprTraversal* traversal, EntityList const* children) {
    if (!traversal) return EXPR_ERR_ARGUMENT;
    if (check_list(traversal, children) != EXPR_OK) return traversal->status;
    for (EntityList const* child = children; child != &entity_list_dummy; child = child->link) {
        if (consume_work(traversal) != EXPR_OK || expr_visit_child(traversal, child->entity) != EXPR_OK) {
            return traversal->status;
        }
    }
    return traversal->status;
}

ExprStatus expr_visit_child(ExprTraversal* traversal, Entity child) {
    if (!traversal) return EXPR_ERR_ARGUMENT;
    if (consume_work(traversal) != EXPR_OK) return traversal->status;
    if (traversal->depth >= traversal->options.max_depth) {
        expr_visit_fail(traversal, EXPR_ERR_LIMIT);
        if (traversal->diagnostic) traversal->diagnostic->entity = child;
        return traversal->status;
    }
    for (uint32_t index = 0; index < traversal->depth; index++) {
        if (traversal->path[index] == child) {
            traversal->path[traversal->depth++] = child;
            expr_visit_fail(traversal, EXPR_ERR_CYCLE);
            traversal->depth--;
            return traversal->status;
        }
    }
    traversal->path[traversal->depth++] = child;
    ExprUniverse const* universe = traversal->universe;
    if (child >= universe->expr_count || !universe->expressions || !universe->tags) {
        expr_visit_fail(traversal, EXPR_ERR_ENTITY);
    } else {
        Tag tag = universe->tags[child];
        Expression const* value = &universe->expressions[child];
        if (tag < EXPR_STRING || tag > EXPR_LIST) {
            expr_visit_fail(traversal, EXPR_ERR_TAG);
        } else if (tag == EXPR_STRING && !value->string) {
            expr_visit_fail(traversal, EXPR_ERR_ARGUMENT);
        } else if (tag != EXPR_LIST || check_list(traversal, value->entities) == EXPR_OK) {
            ExprVisitAction action = traversal->visitor->visit
                ? traversal->visitor->visit(traversal->context, traversal, child, tag, value)
                : EXPR_VISIT_CONTINUE;
            if (action == EXPR_VISIT_STOP) expr_visit_fail(traversal, EXPR_STOPPED);
            else if (action == EXPR_VISIT_ERROR) expr_visit_fail(traversal, EXPR_ERR_VISITOR);
            else if (action == EXPR_VISIT_CONTINUE && tag == EXPR_LIST && traversal->status == EXPR_OK) {
                expr_visit_children(traversal, value->entities);
            } else if (action != EXPR_VISIT_CONTINUE && action != EXPR_VISIT_SKIP_CHILDREN) {
                expr_visit_fail(traversal, EXPR_ERR_VISITOR);
            }
        }
    }
    traversal->depth--;
    return traversal->status;
}

ExprStatus expr_visit(ExprUniverse const* universe, Entity root,
                      ExprVisitor const* visitor, void* context,
                      ExprVisitOptions const* options, ExprDiagnostic* diagnostic) {
    if (diagnostic) *diagnostic = (ExprDiagnostic) { .entity = root };
    if (!universe || !visitor) {
        if (diagnostic) diagnostic->status = EXPR_ERR_ARGUMENT;
        return EXPR_ERR_ARGUMENT;
    }
    ExprTraversal traversal = {
        .universe = universe, .visitor = visitor, .context = context,
        .options = {256, 1000000}, .diagnostic = diagnostic
    };
    if (options) {
        if (options->max_depth) traversal.options.max_depth = options->max_depth;
        if (options->max_work) traversal.options.max_work = options->max_work;
    }
    if (traversal.options.max_depth > 256) traversal.options.max_depth = 256;
    return expr_visit_child(&traversal, root);
}

typedef struct {
    ExprWrite write;
    void* context;
    ExprPrintOptions options;
    size_t output;
    uint32_t depth;
} Printer;

static int emit(Printer* printer, ExprTraversal* traversal, char const* bytes, size_t size) {
    if (traversal->status != EXPR_OK) return 0;
    if (size > printer->options.max_output - printer->output) {
        expr_visit_fail(traversal, EXPR_ERR_LIMIT);
        return 0;
    }
    if (printer->write(printer->context, bytes, size) != 0) {
        expr_visit_fail(traversal, EXPR_ERR_WRITE);
        return 0;
    }
    printer->output += size;
    return 1;
}

static int newline(Printer* printer, ExprTraversal* traversal, uint32_t depth) {
    if (!emit(printer, traversal, "\n", 1)) return 0;
    for (uint32_t level = 0; level < depth; level++) {
        for (uint32_t space = 0; space < printer->options.indent_width; space++) {
            if (!emit(printer, traversal, " ", 1)) return 0;
        }
    }
    return 1;
}

static ExprVisitAction print_node(void* context, ExprTraversal* traversal,
                                  Entity entity, Tag tag, Expression const* value) {
    (void) entity;
    Printer* printer = context;
    char text[96];
    int length = 0;
    if (tag == EXPR_STRING) {
        if (!emit(printer, traversal, "\"", 1)) return EXPR_VISIT_ERROR;
        for (uint32_t index = 0; index < value->string->size; index++) {
            unsigned char byte = (unsigned char) value->string->string[index];
            if (byte == '"' || byte == '\\') {
                char escaped[] = {'\\', (char) byte};
                if (!emit(printer, traversal, escaped, 2)) return EXPR_VISIT_ERROR;
            } else if (byte >= 32 && byte <= 126) {
                if (!emit(printer, traversal, (char const*) &byte, 1)) return EXPR_VISIT_ERROR;
            } else {
                static char const hex[] = "0123456789abcdef";
                char escaped[] = {'\\', 'x', hex[byte >> 4], hex[byte & 15]};
                if (!emit(printer, traversal, escaped, 4)) return EXPR_VISIT_ERROR;
            }
        }
        emit(printer, traversal, "\"", 1);
    } else if (tag == EXPR_INT_NUMBER) {
        length = snprintf(text, sizeof(text), "%" PRIu64, value->inum);
    } else if (tag == EXPR_FLOAT_NUMBER) {
        uint64_t bits;
        memcpy(&bits, &value->fnum, sizeof(bits));
        if ((bits & UINT64_C(0x7ff0000000000000)) == UINT64_C(0x7ff0000000000000)) {
            if (bits & UINT64_C(0x000fffffffffffff)) {
                length = snprintf(text, sizeof(text), "f64:0x%016" PRIx64, bits);
            } else {
                length = snprintf(text, sizeof(text), "%sinf", bits >> 63 ? "-" : "");
            }
        } else if (bits == UINT64_C(0x8000000000000000)) {
            length = snprintf(text, sizeof(text), "-0.0");
        } else {
            length = snprintf(text, sizeof(text), "%.17g", value->fnum);
            if (length > 0 && !strchr(text, '.') && !strchr(text, ',') && !strchr(text, 'e') && !strchr(text, 'E')) {
                text[length++] = '.';
                text[length++] = '0';
            }
        }
    } else {
        if (!emit(printer, traversal, "(", 1)) return EXPR_VISIT_ERROR;
        printer->depth++;
        int first = 1;
        for (EntityList const* child = value->entities; child != &entity_list_dummy; child = child->link) {
            if (consume_work(traversal) != EXPR_OK) break;
            int nested_list = child->entity < traversal->universe->expr_count
                && traversal->universe->tags[child->entity] == EXPR_LIST
                && traversal->universe->expressions[child->entity].entities != &entity_list_dummy;
            if (!first && printer->options.indented && nested_list) {
                if (!newline(printer, traversal, printer->depth)) break;
            } else if (!first && !emit(printer, traversal, " ", 1)) break;
            first = 0;
            if (expr_visit_child(traversal, child->entity) != EXPR_OK) break;
        }
        printer->depth--;
        emit(printer, traversal, ")", 1);
    }
    if (length > 0 && (size_t) length < sizeof(text)) emit(printer, traversal, text, (size_t) length);
    else if (length < 0 || (size_t) length >= sizeof(text)) expr_visit_fail(traversal, EXPR_ERR_WRITE);
    return EXPR_VISIT_SKIP_CHILDREN;
}

ExprStatus expr_print(ExprUniverse const* universe, Entity root,
                      ExprPrintOptions const* options, ExprWrite write,
                      void* context, ExprDiagnostic* diagnostic) {
    if (!write) {
        if (diagnostic) *diagnostic = (ExprDiagnostic) { .status = EXPR_ERR_ARGUMENT, .entity = root };
        return EXPR_ERR_ARGUMENT;
    }
    Printer printer = { .write = write, .context = context };
    if (options) printer.options = *options;
    if (!printer.options.indent_width) printer.options.indent_width = 2;
    if (!printer.options.max_output) printer.options.max_output = 16 * 1024 * 1024;
    ExprVisitor visitor = {print_node};
    return expr_visit(universe, root, &visitor, &printer, &printer.options.traversal, diagnostic);
}

int expr_string_write(void* context, char const* bytes, size_t size) {
    ExprStringSink* sink = context;
    if (!sink || !sink->arena || (!bytes && size) || sink->size == SIZE_MAX || size > SIZE_MAX - sink->size - 1) return 1;
    size_t required = sink->size + size + 1;
    if (required > sink->capacity) {
        size_t capacity = sink->capacity ? sink->capacity : 64;
        while (capacity < required) {
            if (capacity > SIZE_MAX / 2) { capacity = required; break; }
            capacity *= 2;
        }
        char* data = arena_alloc(sink->arena, capacity);
        if (sink->size) memcpy(data, sink->data, sink->size);
        sink->data = data;
        sink->capacity = capacity;
    }
    if (size) memcpy(sink->data + sink->size, bytes, size);
    sink->size += size;
    sink->data[sink->size] = 0;
    return 0;
}

int expr_buffer_write(void* context, char const* bytes, size_t size) {
    ExprBufferSink* sink = context;
    if (!sink || !sink->data || (!bytes && size) || sink->size >= sink->capacity || size >= sink->capacity - sink->size) return 1;
    if (size) memcpy(sink->data + sink->size, bytes, size);
    sink->size += size;
    sink->data[sink->size] = 0;
    return 0;
}

ExprStatus expr_print_string(ExprUniverse const* universe, Entity root,
                             ExprPrintOptions const* options, Arena* arena,
                             char const** result, size_t* size,
                             ExprDiagnostic* diagnostic) {
    if (result) *result = NULL;
    if (size) *size = 0;
    if (!arena || !result || !size) {
        if (diagnostic) *diagnostic = (ExprDiagnostic) { .status = EXPR_ERR_ARGUMENT, .entity = root };
        return EXPR_ERR_ARGUMENT;
    }
    ExprStringSink sink = { .arena = arena };
    ExprStatus status = expr_print(universe, root, options, expr_string_write, &sink, diagnostic);
    if (status == EXPR_OK) { *result = sink.data; *size = sink.size; }
    return status;
}
