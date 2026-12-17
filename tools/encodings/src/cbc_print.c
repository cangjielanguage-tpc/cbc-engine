#include "cbc_print.h"
#include "alloc.h"
#include "cbc_schema.h"
#include "cbc_instruction_schema.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    CbcProperty property;
    Entity pair;
    struct ExprString const* name;
    size_t order;
} Property;

static int compare_names(struct ExprString const* left, struct ExprString const* right) {
    size_t size = left->size < right->size ? left->size : right->size;
    int result = memcmp(left->string, right->string, size);
    return result ? result : (left->size > right->size) - (left->size < right->size);
}

static int valid_symbol(struct ExprString const* string) {
    if (!string->size) {
        return 0;
    }
    for (uint32_t index = 0; index < string->size; index++) {
        unsigned char byte = (unsigned char) string->string[index];
        if (!((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z')
            || (byte >= '0' && byte <= '9') || byte == '.' || byte == '_' || byte == '-')) {
            return 0;
        }
    }
    return 1;
}

static void print_record(void* context, ExprPrinter* printer, Entity entity,
                         Tag tag, Expression const* value) {
    CbcPrintState const* state = context;
    ExprUniverse const* universe = state->universe;
    // Instruction and operand lists have positional syntax, not record properties.
    if (cbc_instruction_present(printer, state, entity, tag, value)) {
        return;
    }
    // Scalars and empty lists need no record recognition.
    if (tag != EXPR_LIST || value->entities == &entity_list_dummy) {
        expr_printer_default(printer, entity, tag, value);
        return;
    }
    Entity etag = ILLEGAL_ENTITY;
    for (EntityList const* link = value->entities; link != &entity_list_dummy; link = link->link) {
        if (universe->tags[link->entity] == EXPR_LIST) {
            EntityList const* pair = universe->expressions[link->entity].entities;
            if (pair != &entity_list_dummy && cbc_print_is_tag(state, pair->entity, CBC_PROP_ETAG)) {
                etag = pair->link->entity;
            }
        }
    }
    if (etag == ILLEGAL_ENTITY) {
        expr_printer_default(printer, entity, tag, value);
        return;
    }
    uint32_t count = entity_list_length(value->entities);
    Arena scratch_arena = ARENA_INITIALIZER;
    Property* properties = arena_zalloc(&scratch_arena, count * sizeof(*properties));
    CbcProperty* lookup = arena_zalloc(&scratch_arena, count * sizeof(*lookup));
    size_t index = 0;
    for (EntityList const* link = value->entities; link != &entity_list_dummy; link = link->link, index++) {
        EntityList const* pair = universe->expressions[link->entity].entities;
        properties[index] = (Property) {
            .property = {pair->entity, pair->link->entity, NULL},
            .pair = link->entity, .name = universe->expressions[pair->entity].string, .order = SIZE_MAX
        };
        lookup[index] = properties[index].property;
    }
    CbcRecordSchema const* schema = cbc_schema_find(universe, lookup, count);
    for (size_t field = 0; schema && field < schema->field_count; field++) {
        for (index = 0; index < count; index++) {
            if (cbc_print_is_tag(state, properties[index].property.property, schema->fields[field].property)) {
                properties[index].property.schema = &schema->fields[field];
                properties[index].order = field;
            }
        }
    }
    // Schema fields come first; unknown properties follow in bytewise name order.
    for (index = 1; index < count; index++) {
        Property next = properties[index];
        size_t position = index;
        while (position) {
            Property const* previous = &properties[position - 1];
            if (previous->order < next.order || (previous->order == next.order
                && compare_names(previous->name, next.name) <= 0)) {
                break;
            }
            properties[position] = *previous;
            position--;
        }
        properties[position] = next;
    }
    // Render the record kind as the head, replacing the explicit etag property.
    expr_printer_open(printer);
    struct ExprString const* name = universe->expressions[etag].string;
    expr_printer_write(printer, name->string, name->size);
    for (index = 0; index < count; index++) {
        Property const* property = &properties[index];
        if (cbc_print_is_tag(state, property->property.property, CBC_PROP_ETAG)) {
            continue;
        }
        expr_printer_separator(printer, 1);
        expr_printer_open(printer);
        // Keep unsafe names quoted; child visits retain nested CBC recognition.
        ExprPrintStyle name_style = valid_symbol(property->name) ? EXPR_PRINT_SYMBOL : EXPR_PRINT_GENERIC;
        expr_printer_child(printer, property->property.property, name_style);
        Tag value_tag = universe->tags[property->property.value];
        Expression const* field_value = &universe->expressions[property->property.value];
        expr_printer_separator(printer, value_tag == EXPR_LIST && field_value->entities != &entity_list_dummy);
        // Apply schema-specific signedness, symbols, or fully generic value output.
        ExprPrintStyle style = EXPR_PRINT_DEFAULT;
        CbcFieldSchema const* field = property->property.schema;
        if (field && field->kind == CBC_VALUE_GENERIC) {
            style = EXPR_PRINT_GENERIC;
        } else if (field && field->kind == CBC_VALUE_SIGNED) {
            style = EXPR_PRINT_SIGNED;
        } else if (field && ((field->kind == CBC_VALUE_SYMBOL && value_tag == EXPR_STRING
            && valid_symbol(field_value->string)) || (field->allows_none
            && cbc_print_is_tag(state, property->property.value, CBC_NONE)))) {
            style = EXPR_PRINT_SYMBOL;
        }
        expr_printer_child(printer, property->property.value, style);
        expr_printer_close(printer);
    }
    expr_printer_close(printer);
    arena_free(&scratch_arena);
}

ExprStatus cbc_print(ExprUniverse const* universe, Entity root,
                     ExprPrintOptions const* options, ExprWrite write,
                     void* context) {
    CbcPrintState state;
    cbc_print_state_init(&state, universe);
    ExprPrintVisitor visitor = {print_record};
    return expr_print_with_visitor(universe, root, options, write, context,
                                    &visitor, &state);
}

ExprStatus cbc_print_string(ExprUniverse const* universe, Entity root,
                            ExprPrintOptions const* options, Arena* arena,
                            char const** result, size_t* size) {
    if (!arena || !result || !size) {
        return EXPR_ERR_ARGUMENT;
    }
    *result = NULL;
    *size = 0;
    ExprStringSink sink = {.arena = arena};
    ExprStatus status = cbc_print(universe, root, options, expr_string_write, &sink);
    *result = sink.data;
    *size = sink.size;
    return status;
}
