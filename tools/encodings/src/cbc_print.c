#include "cbc_print.h"
#include "cbc_instruction_schema.h"
#include "cbc_schema.h"
#include "expr_print.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PRINT_INDENT 2
#define PRINT_FLOAT_DIGITS 17

typedef enum { NORMAL, GENERIC, SYMBOL, SIGNED } Style;
typedef struct {
    ExprUniverse const* universe;
    CbcWrite write;
    void* context;
    unsigned depth;
    unsigned inline_depth;
    size_t column;
} Printer;

static void emit(Printer* printer, char const* bytes, size_t size) {
    printer->write(printer->context, (void*)bytes, size);
    for (size_t index = 0; index < size; index++) {
        printer->column = bytes[index] == '\n' ? 0 : printer->column + 1;
    }
}

static void separator(Printer* printer, int nested) {
    emit(printer, nested && !printer->inline_depth ? "\n" : " ", 1);
    if (nested && !printer->inline_depth) {
        for (unsigned index = 0; index < printer->depth * PRINT_INDENT; index++) {
            emit(printer, " ", 1);
        }
    }
}

static void escaped(Printer* printer, struct ExprString const* text) {
    emit(printer, "\"", 1);
    for (uint32_t index = 0; index < text->size; index++) {
        unsigned char byte = (unsigned char)text->string[index];
        char buffer[5];
        if (byte == '"' || byte == '\\') {
            buffer[0] = '\\';
            buffer[1] = (char)byte;
            emit(printer, buffer, 2);
        } else if (byte >= 32 && byte <= 126) {
            emit(printer, text->string + index, 1);
        } else {
            snprintf(buffer, sizeof(buffer), "\\x%02x", byte);
            emit(printer, buffer, 4);
        }
    }
    emit(printer, "\"", 1);
}

static int is_tag(Printer const* printer, Entity entity, Tag tag) {
    return cbc_entity_is_tag(printer->universe, entity, tag);
}

static int symbol_safe(struct ExprString const* text) {
    if (!text->size) {
        return 0;
    }
    for (uint32_t index = 0; index < text->size; index++) {
        unsigned char byte = (unsigned char)text->string[index];
        if (!((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') || (byte >= '0' && byte <= '9') ||
              byte == '.' || byte == '_' || byte == '-')) {
            return 0;
        }
    }
    return 1;
}

static void node(Printer*, Entity, Style);

static void map(Printer* printer, EntityArray const* entries, Style style) {
    ARENA_LOCAL(arena, 512);
    size_t count = entries->count / 2;
    CbcProperty* properties = arena_zalloc(&arena, count * sizeof(*properties));
    for (size_t index = 0; index < count; index++) {
        properties[index] = (CbcProperty){entries->items[index * 2], entries->items[index * 2 + 1], NULL};
    }
    CbcRecordSchema const* schema = style == GENERIC ? NULL : cbc_schema_find(printer->universe, properties, count);
    emit(printer, "{", 1);
    size_t property_column = printer->column;
    printer->depth++;
    for (size_t index = 0; index < count; index++) {
        CbcProperty property = properties[index];
        if (index) {
            if (printer->inline_depth) {
                separator(printer, 0);
            } else {
                emit(printer, "\n", 1);
                for (size_t column = 0; column < property_column; column++) {
                    emit(printer, " ", 1);
                }
            }
        }
        emit(printer, ":", 1);
        node(printer, property.property, SYMBOL);
        separator(printer, 0);
        Style value_style = style == GENERIC ? GENERIC : NORMAL;
        if (schema) {
            for (size_t field = 0; field < schema->field_count; field++) {
                CbcFieldSchema const* description = &schema->fields[field];
                if (!is_tag(printer, property.property, description->property)) {
                    continue;
                }
                value_style = description->kind == CBC_VALUE_GENERIC  ? GENERIC
                              : description->kind == CBC_VALUE_SIGNED ? SIGNED
                              : description->kind == CBC_VALUE_SYMBOL || description->property == CBC_PROP_FLAGS ||
                                      (description->allows_none && is_tag(printer, property.value, CBC_NONE))
                                  ? SYMBOL
                                  : NORMAL;
                break;
            }
            if (is_tag(printer, property.property, CBC_PROP_ETAG)) {
                value_style = SYMBOL;
            }
        }
        node(printer, property.value, value_style);
    }
    printer->depth--;
    emit(printer, "}", 1);
    arena_free(&arena);
}

static void node(Printer* printer, Entity entity, Style style) {
    ExprUniverse const* universe = printer->universe;
    Tag tag = universe->tags[entity];
    Expression const* value = &universe->expressions[entity];
    char buffer[96];
    if (tag == EXPR_STRING) {
        if (style == SYMBOL && symbol_safe(value->string)) {
            emit(printer, value->string->string, value->string->size);
        } else {
            escaped(printer, value->string);
        }
        return;
    }
    if (tag == EXPR_INT_NUMBER) {
        int64_t signed_value;
        memcpy(&signed_value, &value->inum, sizeof(signed_value));
        int size = style == SIGNED ? snprintf(buffer, sizeof(buffer), "%" PRId64, signed_value)
                                   : snprintf(buffer, sizeof(buffer), "%" PRIu64, value->inum);
        emit(printer, buffer, (size_t)size);
        return;
    }
    if (tag == EXPR_FLOAT_NUMBER) {
        int size = snprintf(buffer, sizeof(buffer), "%.*g", PRINT_FLOAT_DIGITS, value->fnum);
        emit(printer, buffer, (size_t)size);
        return;
    }
    EntityArray const* list = value->entities;
    if (tag == EXPR_MAP) {
        map(printer, list, style);
        return;
    }
    CbcOperandSchema const* operand = NULL;
    int instruction = 0;
    if (style != GENERIC && list->count != 0) {
        if (universe->tags[list->items[0]] == EXPR_STRING) {
            struct ExprString const* name = universe->expressions[list->items[0]].string;
            for (CbcOperandKind kind = 0; kind < CBC_OPERAND_COUNT; kind++) {
                char const* expected = cbc_operand_name(kind);
                if (name->size == strlen(expected) && !memcmp(name->string, expected, name->size)) {
                    operand = cbc_operand_schema(kind);
                    break;
                }
            }
            instruction = name->size >= 6 && !memcmp(name->string, "instr.", 6);
        }
    }
    emit(printer, "(", 1);
    printer->depth++;
    if (instruction) {
        printer->inline_depth++;
    }
    int first = 1;
    for (uint32_t i = 0; i < list->count; i++) {
        Entity child = list->items[i];
        if (!first) {
            separator(printer, (universe->tags[child] == EXPR_LIST || universe->tags[child] == EXPR_MAP) &&
                                   universe->expressions[child].entities->count != 0);
        }
        Style child_style = style == GENERIC ? GENERIC : style == SYMBOL ? SYMBOL : NORMAL;
        if (first && (instruction || operand)) {
            child_style = SYMBOL;
        } else if (operand) {
            child_style = operand->payload == CBC_PAYLOAD_SIGNED ? SIGNED
                          : operand->enumeration || operand->payload == CBC_PAYLOAD_LABEL ||
                                  operand->payload == CBC_PAYLOAD_NONE
                              ? SYMBOL
                              : NORMAL;
        }
        node(printer, child, child_style);
        first = 0;
    }
    if (instruction) {
        printer->inline_depth--;
    }
    printer->depth--;
    emit(printer, ")", 1);
}

void cbc_print(ExprUniverse const* universe, Entity root, CbcWrite write, void* context) {
    Printer printer = {.universe = universe, .write = write, .context = context};
    node(&printer, root, NORMAL);
}

void expr_print(ExprUniverse const* universe, Entity root, CbcWrite write, void* context) {
    Printer printer = {.universe = universe, .write = write, .context = context};
    node(&printer, root, GENERIC);
}
