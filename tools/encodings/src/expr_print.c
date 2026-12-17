#include "expr_print.h"
#include "errors.h"

#include <assert.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct ExprTraversal {
    ExprUniverse const* universe;
    ExprVisitor const* visitor;
    void* context;
    ExprVisitOptions options;
    ExprStatus error;
    uint32_t depth;
};

static ExprStatus check_list(EntityList const* list) {
    for (EntityList const* link = list; link != &entity_list_dummy; link = link->link) {
        if (!link || !link->link) return EXPR_ERR_LIST;
    }
    return EXPR_OK;
}

static void bad_entity(ExprTraversal* traversal, Entity entity, ExprStatus error) {
    if (traversal->error == EXPR_OK) traversal->error = error;
    if (traversal->visitor->visit)
        traversal->visitor->visit(traversal->context, traversal, entity, EXPR_ILLEGAL, NULL);
}

void expr_visit_children(ExprTraversal* traversal, EntityList const* children) {
    ExprStatus status = check_list(children);
    if (status != EXPR_OK) {
        bad_entity(traversal, ILLEGAL_ENTITY, status);
        return;
    }
    for (EntityList const* child = children; child != &entity_list_dummy; child = child->link)
        expr_visit_child(traversal, child->entity);
}

void expr_visit_default(void* context, ExprTraversal* traversal,
                        Entity entity, Tag tag, Expression const* value) {
    (void) context;
    (void) entity;
    if (tag == EXPR_LIST) expr_visit_children(traversal, value->entities);
}

void expr_visit_child(ExprTraversal* traversal, Entity child) {
    if (traversal->depth >= traversal->options.max_depth) {
        bad_entity(traversal, child, EXPR_ERR_LIMIT);
        return;
    }
    traversal->depth++;
    ExprUniverse const* universe = traversal->universe;
    if (child >= universe->expr_count || !universe->expressions || !universe->tags) {
        bad_entity(traversal, child, EXPR_ERR_ENTITY);
    } else {
        Tag tag = universe->tags[child];
        Expression const* value = &universe->expressions[child];
        if (tag < EXPR_STRING || tag > EXPR_LIST) {
            bad_entity(traversal, child, EXPR_ERR_TAG);
        } else if (tag == EXPR_STRING && !value->string) {
            bad_entity(traversal, child, EXPR_ERR_ARGUMENT);
        } else {
            ExprStatus status = tag == EXPR_LIST ? check_list(value->entities) : EXPR_OK;
            if (status != EXPR_OK) {
                bad_entity(traversal, child, status);
            } else if (traversal->visitor->visit) {
                traversal->visitor->visit(traversal->context, traversal, child, tag, value);
            } else {
                expr_visit_default(traversal->context, traversal, child, tag, value);
            }
        }
    }
    traversal->depth--;
}

ExprStatus expr_visit(ExprUniverse const* universe, Entity root,
                      ExprVisitor const* visitor, void* context,
                      ExprVisitOptions const* options) {
    if (!universe || !visitor) {
        return EXPR_ERR_ARGUMENT;
    }
    ExprTraversal traversal = {
        .universe = universe, .visitor = visitor, .context = context,
        .options = {256}
    };
    if (options) {
        if (options->max_depth) traversal.options.max_depth = options->max_depth;
    }
    if (traversal.options.max_depth > 256) traversal.options.max_depth = 256;
    expr_visit_child(&traversal, root);
    return traversal.error;
}

struct ExprPrinter {
    ExprWrite write;
    void* context;
    ExprPrintOptions options;
    uint32_t depth;
    ExprTraversal* traversal;
    ExprPrintVisitor const* visitor;
    void* visitor_context;
    ExprPrintVisitor const* child_visitor;
    void* child_context;
    ExprPrintStyle style;
};
typedef struct ExprPrinter Printer;

static void emit(Printer* printer, char const* bytes, size_t size) {
    printer->write(printer->context, bytes, size);
}

static char spaces[8] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};

static void newline(Printer* printer, uint32_t depth) {
    emit(printer, "\n", 1);
    size_t space_count = (size_t) depth * printer->options.indent_width;
    while (space_count > 0) {
        size_t chunk_size = space_count < sizeof(spaces) ? space_count : sizeof(spaces);
        emit(printer, spaces, chunk_size);
        space_count -= chunk_size;
    }
}

ExprStatus expr_printer_inspect(ExprPrinter* printer, Entity entity,
                                Tag* tag, Expression const** value) {
    ExprTraversal* traversal = printer->traversal;
    ExprUniverse const* universe = traversal->universe;
    if (entity >= universe->expr_count || !universe->tags || !universe->expressions) {
        return EXPR_ERR_ENTITY;
    }
    *tag = universe->tags[entity];
    *value = &universe->expressions[entity];
    if (*tag < EXPR_STRING || *tag > EXPR_LIST) {
        return EXPR_ERR_TAG;
    }
    if (*tag == EXPR_LIST) {
        return check_list((*value)->entities);
    }
    return EXPR_OK;
}

void expr_printer_write(ExprPrinter* printer, char const* bytes, size_t size) {
    emit(printer, bytes, size);
}

void expr_printer_open(ExprPrinter* printer) {
    expr_printer_write(printer, "(", 1);
    printer->depth++;
}

void expr_printer_close(ExprPrinter* printer) {
    printer->depth--;
    expr_printer_write(printer, ")", 1);
}

void expr_printer_separator(ExprPrinter* printer, int nested) {
    if (nested && printer->options.indented) newline(printer, printer->depth);
    else expr_printer_write(printer, " ", 1);
}

int expr_printer_set_indented(ExprPrinter* printer, int indented) {
    int previous = printer->options.indented;
    printer->options.indented = indented;
    return previous;
}

void expr_printer_child(ExprPrinter* printer, Entity entity, ExprPrintStyle style) {
    ExprPrintStyle saved = printer->style;
    if (saved != EXPR_PRINT_GENERIC) printer->style = style;
    expr_visit_child(printer->traversal, entity);
    printer->style = saved;
}

void expr_printer_child_with_visitor(ExprPrinter* printer, Entity entity,
                                     ExprPrintVisitor const* visitor, void* context) {
    ExprPrintVisitor const* saved = printer->child_visitor;
    void* saved_context = printer->child_context;
    printer->child_visitor = visitor;
    printer->child_context = context;
    expr_printer_child(printer, entity, EXPR_PRINT_DEFAULT);
    printer->child_visitor = saved;
    printer->child_context = saved_context;
}

static void print_escaped_string(Printer* printer, struct ExprString const* string) {
    char buffer[128];
    char* end    = buffer + sizeof(buffer);
    char* cursor = buffer;
    cursor[0] = '"';
    cursor++;

    for (uint32_t index = 0; index < string->size; index++) {
        size_t escaped_upper_bound = strlen("\\xAA") + 4; // upper bound for escaped sprintf path + size for '"'
        if (end - cursor < escaped_upper_bound) {
            expr_printer_write(printer, buffer, cursor - buffer);
            cursor = buffer;
        }
        unsigned char byte = (unsigned char) string->string[index];
        if (byte == '"' || byte == '\\') {
            cursor[0] = '\\';
            cursor[1] = (char) byte;
            cursor += 2;
        } else if (byte >= 32 && byte <= 126) {
            cursor[0] = (char) byte;
            cursor += 1;
        } else {
            int size = sprintf(cursor, "\\x%02x", byte);
            assert(size >= 0);
            cursor += size;
        }
    }
    cursor[0] = '"';
    cursor++;
    expr_printer_write(printer, buffer, cursor - buffer);
}

void expr_printer_default(ExprPrinter* printer, Entity entity, Tag tag, Expression const* value) {
    (void) entity;
    ExprTraversal* traversal = printer->traversal;
    if (tag == EXPR_ILLEGAL) {
        expr_printer_write(printer, "#<invalid-expression>", sizeof("#<invalid-expression>") - 1);
        return;
    }
    char text[96];
    if (tag == EXPR_STRING && printer->style == EXPR_PRINT_SYMBOL) {
        emit(printer, value->string->string, value->string->size);
    } else if (tag == EXPR_STRING) {
        print_escaped_string(printer, value->string);
    } else if (tag == EXPR_INT_NUMBER) {
        int length;
        if (printer->style == EXPR_PRINT_SIGNED) {
            int64_t number;
            memcpy(&number, &value->inum, sizeof(number));
            length = snprintf(text, sizeof(text), "%" PRId64, number);
        } else {
            length = snprintf(text, sizeof(text), "%" PRIu64, value->inum);
        }
        emit(printer, text, (size_t) length);
    } else if (tag == EXPR_FLOAT_NUMBER) {
        int length = snprintf(text, sizeof(text), "%.17g", value->fnum);
        emit(printer, text, (size_t) length);
    } else {
        emit(printer, "(", 1);
        printer->depth++;
        int first = 1;
        for (EntityList const* child = value->entities; child != &entity_list_dummy; child = child->link) {
            int nested_list = child->entity < traversal->universe->expr_count
                && traversal->universe->tags[child->entity] == EXPR_LIST
                && traversal->universe->expressions[child->entity].entities != &entity_list_dummy;

            if (!first && printer->options.indented && nested_list) {
                newline(printer, printer->depth);
            } else if (!first) {
                emit(printer, " ", 1);
            }
            first = 0;
            expr_visit_child(traversal, child->entity);
        }
        printer->depth--;
        emit(printer, ")", 1);
    }
}

void expr_printer_generic(ExprPrinter* printer, Entity entity, Tag tag, Expression const* value) {
    ExprPrintStyle saved = printer->style;
    printer->style = EXPR_PRINT_GENERIC;
    expr_printer_default(printer, entity, tag, value);
    printer->style = saved;
}

static void print_node(void* context, ExprTraversal* traversal,
                        Entity entity, Tag tag, Expression const* value) {
    Printer* printer = context;
    printer->traversal = traversal;
    ExprPrintVisitor const* visitor = printer->child_visitor ? printer->child_visitor : printer->visitor;
    void* visitor_context = printer->child_visitor ? printer->child_context : printer->visitor_context;
    printer->child_visitor = NULL;
    printer->child_context = NULL;
    if (tag != EXPR_ILLEGAL && printer->style == EXPR_PRINT_DEFAULT && visitor && visitor->visit)
        visitor->visit(visitor_context, printer, entity, tag, value);
    else expr_printer_default(printer, entity, tag, value);
}

ExprStatus expr_print_with_visitor(ExprUniverse const* universe, Entity root,
                                ExprPrintOptions const* options, ExprWrite write,
                                void* context,
                                ExprPrintVisitor const* visitor, void* visitor_context) {
    if (!write) {
        return EXPR_ERR_ARGUMENT;
    }
    Printer printer = { .write = write, .context = context,
        .visitor = visitor, .visitor_context = visitor_context };
    if (options) {
        printer.options = *options;
    }
    if (!printer.options.indent_width) {
        printer.options.indent_width = 2;
    }
    ExprVisitor traversal_visitor = {print_node};
    return expr_visit(universe, root, &traversal_visitor, &printer, &printer.options.traversal);
}

ExprStatus expr_print(ExprUniverse const* universe, Entity root,
                      ExprPrintOptions const* options, ExprWrite write,
                      void* context) {
    return expr_print_with_visitor(universe, root, options, write, context, NULL, NULL);
}

void expr_string_write(void* context, char const* bytes, size_t size) {
    ExprStringSink* sink = context;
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
}

ExprStatus expr_print_string(ExprUniverse const* universe, Entity root,
                             ExprPrintOptions const* options, Arena* arena,
                             char const** result, size_t* size) {
    if (result) *result = NULL;
    if (size) *size = 0;
    if (!arena || !result || !size) {
        return EXPR_ERR_ARGUMENT;
    }
    ExprStringSink sink = { .arena = arena };
    ExprStatus status = expr_print(universe, root, options, expr_string_write, &sink);
    *result = sink.data;
    *size = sink.size;
    return status;
}
