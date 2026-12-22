#include "cbc_instruction_schema.h"

static uint64_t const bitfield_widths[] = {32, 64};
static CbcOperandMember const argument_members[] = {
    {.kinds = {CBC_OPERAND_IREG}, .kind_count = 1, .maximum = 13},
    {.kinds = {CBC_OPERAND_FREG, CBC_OPERAND_UNTYPED_SLOT}, .kind_count = 2, .maximum = UINT64_MAX}};
static CbcOperandMember const location_members[] = {
    {.kinds = {CBC_OPERAND_IREG}, .kind_count = 1, .maximum = UINT64_MAX},
    {.kinds = {CBC_OPERAND_IREG, CBC_OPERAND_FIELD}, .kind_count = 2, .maximum = UINT64_MAX}};
static CbcOperandMember const type_info_members[] = {
    {.kinds = {CBC_OPERAND_IREG}, .kind_count = 1, .maximum = UINT64_MAX},
    {.kinds = {CBC_OPERAND_IREG}, .kind_count = 1, .maximum = UINT64_MAX}};
static CbcOperandMember const bitfield_members[] = {
    {.kinds = {CBC_OPERAND_INT_IMMEDIATE}, .kind_count = 1, .maximum = 64, .values = bitfield_widths, .value_count = 2},
    {.kinds = {CBC_OPERAND_INT_IMMEDIATE}, .kind_count = 1, .maximum = 64, .values = bitfield_widths, .value_count = 2},
    {.kinds = {CBC_OPERAND_INT_IMMEDIATE}, .kind_count = 1, .maximum = 1},
    {.kinds = {CBC_OPERAND_INT_IMMEDIATE}, .kind_count = 1, .maximum = 63},
    {.kinds = {CBC_OPERAND_INT_IMMEDIATE}, .kind_count = 1, .maximum = 127}};

static CbcOperandSchema const operands[] = {
    [CBC_OPERAND_NONE] = {.kind = CBC_OPERAND_NONE, .payload = CBC_PAYLOAD_NONE},
    [CBC_OPERAND_IREG] = {.kind = CBC_OPERAND_IREG, .payload = CBC_PAYLOAD_UNSIGNED, .maximum = 14},
    [CBC_OPERAND_FREG] = {.kind = CBC_OPERAND_FREG, .payload = CBC_PAYLOAD_UNSIGNED, .maximum = 15},
    [CBC_OPERAND_TYPED_SLOT] = {.kind = CBC_OPERAND_TYPED_SLOT, .payload = CBC_PAYLOAD_UNSIGNED, .maximum = UINT16_MAX},
    [CBC_OPERAND_UNTYPED_SLOT] = {.kind = CBC_OPERAND_UNTYPED_SLOT,
                                  .payload = CBC_PAYLOAD_UNSIGNED,
                                  .maximum = UINT16_MAX},
    [CBC_OPERAND_INT_IMMEDIATE] = {.kind = CBC_OPERAND_INT_IMMEDIATE,
                                   .payload = CBC_PAYLOAD_SIGNED,
                                   .maximum = UINT64_MAX},
    [CBC_OPERAND_FLOAT_IMMEDIATE] = {.kind = CBC_OPERAND_FLOAT_IMMEDIATE, .payload = CBC_PAYLOAD_FLOAT},
    [CBC_OPERAND_LABEL] = {.kind = CBC_OPERAND_LABEL, .payload = CBC_PAYLOAD_LABEL},
    [CBC_OPERAND_FIELD] = {.kind = CBC_OPERAND_FIELD, .payload = CBC_PAYLOAD_RECORD, .record_tag = CBC_ETAG_FIELD_REF},
    [CBC_OPERAND_METHOD] = {.kind = CBC_OPERAND_METHOD,
                            .payload = CBC_PAYLOAD_RECORD,
                            .record_tag = CBC_ETAG_METHOD_REF},
    [CBC_OPERAND_SIGNATURE] = {.kind = CBC_OPERAND_SIGNATURE,
                               .payload = CBC_PAYLOAD_RECORD,
                               .record_tag = CBC_ETAG_TYPESIG},
    [CBC_OPERAND_STRING] = {.kind = CBC_OPERAND_STRING,
                            .payload = CBC_PAYLOAD_RECORD,
                            .record_tag = CBC_ETAG_STRING_LITERAL},
    [CBC_OPERAND_RAW_DATA] = {.kind = CBC_OPERAND_RAW_DATA,
                              .payload = CBC_PAYLOAD_RECORD,
                              .record_tag = CBC_ETAG_RAW_DATA},
    [CBC_OPERAND_ARGUMENTS] = {.kind = CBC_OPERAND_ARGUMENTS,
                               .payload = CBC_PAYLOAD_GROUP,
                               .members = argument_members,
                               .member_count = 2,
                               .minimum_count = 0,
                               .maximum_count = UINT32_MAX,
                               .repeated = 1},
    [CBC_OPERAND_LOCATION] = {.kind = CBC_OPERAND_LOCATION,
                              .payload = CBC_PAYLOAD_GROUP,
                              .members = location_members,
                              .member_count = 2,
                              .minimum_count = 2,
                              .maximum_count = 2,
                              .repeated = 0},
    [CBC_OPERAND_TYPE_INFOS] = {.kind = CBC_OPERAND_TYPE_INFOS,
                                .payload = CBC_PAYLOAD_GROUP,
                                .members = type_info_members,
                                .member_count = 2,
                                .minimum_count = 2,
                                .maximum_count = 2,
                                .repeated = 0},
    [CBC_OPERAND_BITFIELD] = {.kind = CBC_OPERAND_BITFIELD,
                              .payload = CBC_PAYLOAD_GROUP,
                              .members = bitfield_members,
                              .member_count = 5,
                              .minimum_count = 5,
                              .maximum_count = 5,
                              .repeated = 0},
    [CBC_INTEGER_WIDTH] = {.kind = CBC_INTEGER_WIDTH,
                           .payload = CBC_PAYLOAD_INTEGER_WIDTH,
                           .enumeration = &cbc_selector_sets[CBC_INTEGER_WIDTH]},
    [CBC_FLOAT_WIDTH] = {.kind = CBC_FLOAT_WIDTH,
                         .payload = CBC_PAYLOAD_FLOAT_WIDTH,
                         .enumeration = &cbc_selector_sets[CBC_FLOAT_WIDTH]},
    [CBC_ARITHMETIC_WIDTH] = {.kind = CBC_ARITHMETIC_WIDTH,
                              .payload = CBC_PAYLOAD_ARITHMETIC_WIDTH,
                              .enumeration = &cbc_selector_sets[CBC_ARITHMETIC_WIDTH]},
    [CBC_CAST_FROM] = {.kind = CBC_CAST_FROM,
                       .payload = CBC_PAYLOAD_CAST_FROM,
                       .enumeration = &cbc_selector_sets[CBC_CAST_FROM]},
    [CBC_FUNARY_OP] = {.kind = CBC_FUNARY_OP,
                       .payload = CBC_PAYLOAD_FUNARY_OP,
                       .enumeration = &cbc_selector_sets[CBC_FUNARY_OP]},
    [CBC_FBIN_OP] = {.kind = CBC_FBIN_OP,
                     .payload = CBC_PAYLOAD_FBIN_OP,
                     .enumeration = &cbc_selector_sets[CBC_FBIN_OP]},
    [CBC_COMMON_OP] = {.kind = CBC_COMMON_OP,
                       .payload = CBC_PAYLOAD_COMMON_OP,
                       .enumeration = &cbc_selector_sets[CBC_COMMON_OP]},
    [CBC_CHECKED_OP] = {.kind = CBC_CHECKED_OP,
                        .payload = CBC_PAYLOAD_CHECKED_OP,
                        .enumeration = &cbc_selector_sets[CBC_CHECKED_OP]},
    [CBC_SATURATING_OP] = {.kind = CBC_SATURATING_OP,
                           .payload = CBC_PAYLOAD_SATURATING_OP,
                           .enumeration = &cbc_selector_sets[CBC_SATURATING_OP]},
    [CBC_CAST_TO] = {.kind = CBC_CAST_TO,
                     .payload = CBC_PAYLOAD_CAST_TO,
                     .enumeration = &cbc_selector_sets[CBC_CAST_TO]},
    [CBC_BRANCH_OP] = {.kind = CBC_BRANCH_OP,
                       .payload = CBC_PAYLOAD_BRANCH_OP,
                       .enumeration = &cbc_selector_sets[CBC_BRANCH_OP]},
    [CBC_LOAD_ACCESS_KIND] = {.kind = CBC_LOAD_ACCESS_KIND,
                              .payload = CBC_PAYLOAD_LOAD_ACCESS_KIND,
                              .enumeration = &cbc_selector_sets[CBC_LOAD_ACCESS_KIND]},
    [CBC_STORE_ACCESS_KIND] = {.kind = CBC_STORE_ACCESS_KIND,
                               .payload = CBC_PAYLOAD_STORE_ACCESS_KIND,
                               .enumeration = &cbc_selector_sets[CBC_STORE_ACCESS_KIND]},
    [CBC_RETURN_OP] = {.kind = CBC_RETURN_OP,
                       .payload = CBC_PAYLOAD_RETURN_OP,
                       .enumeration = &cbc_selector_sets[CBC_RETURN_OP]},
};

CbcOperandSchema const* cbc_operand_schema(CbcOperandKind kind) {
    return kind < CBC_OPERAND_COUNT ? &operands[kind] : NULL;
}

static void print_operand(ExprPrinter* printer, EntityList const* head, CbcOperandKind kind) {
    CbcOperandSchema const* schema = cbc_operand_schema(kind);
    ExprPrintStyle style = EXPR_PRINT_DEFAULT;
    if (schema && schema->payload == CBC_PAYLOAD_SIGNED) {
        style = EXPR_PRINT_SIGNED;
    } else if (schema &&
               (schema->enumeration || schema->payload == CBC_PAYLOAD_LABEL || schema->payload == CBC_PAYLOAD_NONE)) {
        style = EXPR_PRINT_SYMBOL;
    }
    expr_printer_open(printer);
    expr_printer_child(printer, head->entity, EXPR_PRINT_SYMBOL);
    for (EntityList const* link = head->link; link != &entity_list_dummy; link = link->link) {
        expr_printer_separator(
            printer, schema && (schema->payload == CBC_PAYLOAD_RECORD || schema->payload == CBC_PAYLOAD_GROUP));
        expr_printer_child(printer, link->entity, style);
    }
    expr_printer_close(printer);
}

static void print_instruction(ExprPrinter* printer, EntityList const* head) {
    int indented = expr_printer_set_indented(printer, 0);
    expr_printer_open(printer);
    expr_printer_child(printer, head->entity, EXPR_PRINT_SYMBOL);
    for (EntityList const* link = head->link; link != &entity_list_dummy; link = link->link) {
        expr_printer_separator(printer, 1);
        expr_printer_child(printer, link->entity, EXPR_PRINT_DEFAULT);
    }
    expr_printer_close(printer);
    expr_printer_set_indented(printer, indented);
}

int cbc_instruction_present(ExprPrinter* printer, CbcPrintState const* state, Entity entity, Tag tag,
                            Expression const* value) {
    (void)entity;
    if (tag != EXPR_LIST || value->entities == &entity_list_dummy) {
        return 0;
    }
    EntityList const* head = value->entities;
    CbcPrintSymbol symbol = cbc_print_symbol(state, head->entity);
    if (symbol.family == CBC_SYMBOL_OPERAND) {
        print_operand(printer, head, symbol.operand);
        return 1;
    }
    if (symbol.family == CBC_SYMBOL_INSTRUCTION) {
        print_instruction(printer, head);
        return 1;
    }
    return 0;
}
