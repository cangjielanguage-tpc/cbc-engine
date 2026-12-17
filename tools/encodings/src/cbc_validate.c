#include "cbc_validate.h"
#include "cbc_schema.h"
#include "cbc_selectors.h"
#include "cbc_instruction_schema.h"

#include <string.h>

typedef struct {
    ExprUniverse const* universe;
    CbcValidationVisitor const* visitor;
    void* context;
    CbcValidationStatus status;
    uint32_t errors;
} Validation;

typedef struct {
    Entity payload;
    CbcOperandKind kind;
    CbcSelector selector;
} Operand;

static void report(Validation* validation, CbcValidationLocation location, CbcValidationStatus status) {
    if (validation->status == CBC_VALID) {
        validation->status = status;
    }
    validation->errors++;
    if (validation->visitor && validation->visitor->error) {
        validation->visitor->error(validation->context, &location, status);
    }
}

static int enter(Validation* validation, CbcValidationLocation location, uint32_t depth) {
    if (depth >= 256) {
        report(validation, location, CBC_VALIDATION_DEPTH);
        return 0;
    }
    if (validation->visitor && validation->visitor->visit) {
        validation->visitor->visit(validation->context, &location);
    }
    return 1;
}

static int is_tag(Validation const* validation, Entity entity, Tag tag) {
    ExprUniverse const* universe = validation->universe;
    if (entity == ILLEGAL_ENTITY || universe->tags[entity] != EXPR_STRING) {
        return 0;
    }
    struct ExprString const* text = universe->expressions[entity].string;
    char const* name = cbc_tag_name(tag);
    return text->size == strlen(name) && !memcmp(text->string, name, text->size);
}

static CbcValidationLocation child_location(CbcValidationLocation parent, Entity entity, uint32_t index) {
    return (CbcValidationLocation) {entity, parent.entity, parent.property, index, -1};
}

static int pair(Validation* validation, Entity entity, Entity* name, Entity* value) {
    ExprUniverse const* universe = validation->universe;
    if (universe->tags[entity] != EXPR_LIST) {
        return 0;
    }
    EntityList const* list = universe->expressions[entity].entities;
    if (!entity_list_has_length(list, 2) || universe->tags[list->entity] != EXPR_STRING) {
        return 0;
    }
    *name = list->entity;
    *value = list->link->entity;
    return 1;
}

static int same_name(Validation const* validation, Entity left, Entity right) {
    struct ExprString const* first = validation->universe->expressions[left].string;
    struct ExprString const* second = validation->universe->expressions[right].string;
    return first->size == second->size && !memcmp(first->string, second->string, first->size);
}

static int named(Validation const* validation, Entity entity, char const* name) {
    if (validation->universe->tags[entity] != EXPR_STRING) {
        return 0;
    }
    struct ExprString const* text = validation->universe->expressions[entity].string;
    return text->size == strlen(name) && !memcmp(text->string, name, text->size);
}

static void visit_record(Validation*, CbcValidationLocation, int, uint32_t);
static void visit_instruction(Validation*, CbcValidationLocation, uint32_t);
static int visit_operand(Validation*, CbcValidationLocation, CbcOperandKind, uint32_t, Operand*);

static int nested_kind(Tag record, Tag property) {
    switch (property) {
        case CBC_PROP_TYPES: return CBC_ETAG_TYPE_DEF;
        case CBC_PROP_EXTENSIONS: return CBC_ETAG_EXTENSION;
        case CBC_PROP_METHODS: return CBC_ETAG_METHOD_DEF;
        case CBC_PROP_FIELDS: return CBC_ETAG_FIELD_DEF;
        case CBC_PROP_CODE: return CBC_ETAG_METHOD_CODE;
        case CBC_PROP_SEGMENT: return CBC_ETAG_SEGMENT;
        case CBC_PROP_SUBREFS: return CBC_ETAG_FIELD_REF;
        case CBC_PROP_AOT_DATA: return CBC_ETAG_AOT_DATA;
        case CBC_PROP_VALUE: return record == CBC_ETAG_FIELD_DEF ? CBC_ETAG_CONSTANT : -1;
        case CBC_PROP_SUPER:
        case CBC_PROP_EXTENDED_TYPE:
        case CBC_PROP_REF_TYPE:
        case CBC_PROP_TYPE:
        case CBC_PROP_SIGNATURE:
        case CBC_PROP_RESULT:
        case CBC_PROP_TYPEARGS:
        case CBC_PROP_TYPEVARS:
        case CBC_PROP_INTERFACES:
        case CBC_PROP_CONSTRAINTS:
        case CBC_PROP_UNION_FIELDS:
        case CBC_PROP_STACK_ALLOCATED_TYPES:
        case CBC_PROP_VARIABLE_SIZE_TYPES: return CBC_ETAG_TYPESIG;
        default: return -1;
    }
}

static int flag_allowed(Tag record, Tag flag) {
    switch (record) {
        case CBC_ETAG_TYPE_DEF:
            return flag == CBC_FLAG_PUBLIC || flag == CBC_FLAG_FINAL || flag == CBC_FLAG_ABSTRACT
                || flag == CBC_FLAG_SEALED || flag == CBC_FLAG_CJN_AOT || flag == CBC_FLAG_PATCH
                || flag == CBC_FLAG_INTERFACE || flag == CBC_FLAG_LAMBDA || flag == CBC_FLAG_RECORD
                || flag == CBC_FLAG_ENUM;
        case CBC_ETAG_FIELD_DEF:
            return flag == CBC_FLAG_PUBLIC || flag == CBC_FLAG_PRIVATE || flag == CBC_FLAG_PROTECTED
                || flag == CBC_FLAG_STATIC || flag == CBC_FLAG_CJN_AOT || flag == CBC_FLAG_FINAL;
        case CBC_ETAG_METHOD_DEF:
            if (flag == CBC_FLAG_PUBLIC || flag == CBC_FLAG_PRIVATE || flag == CBC_FLAG_PROTECTED
                || flag == CBC_FLAG_FINAL || flag == CBC_FLAG_FOREIGN || flag == CBC_FLAG_ABSTRACT
                || flag == CBC_FLAG_VIRTUAL || flag == CBC_FLAG_PKG_INIT || flag == CBC_FLAG_LIT_INIT) {
                return 1;
            }
            return flag == CBC_FLAG_SRET || flag == CBC_FLAG_HAS_OUTER_TI || flag == CBC_FLAG_CJN_AOT
                || flag == CBC_FLAG_STATIC || flag == CBC_FLAG_HAS_THIS_TI || flag == CBC_FLAG_MUT
                || flag == CBC_FLAG_REC_RECEIVER || flag == CBC_FLAG_REF_RECEIVER
                || flag == CBC_FLAG_PRIM_RECEIVER || flag == CBC_FLAG_FPRIM_RECEIVER;
        case CBC_ETAG_METHOD_REF:
            return flag == CBC_FLAG_SRET || flag == CBC_FLAG_HAS_OUTER_TI || flag == CBC_FLAG_HAS_FTVARS
                || flag == CBC_FLAG_CJN_AOT || flag == CBC_FLAG_STATIC || flag == CBC_FLAG_HAS_THIS_TI
                || flag == CBC_FLAG_MUT || flag == CBC_FLAG_REC_RECEIVER || flag == CBC_FLAG_REF_RECEIVER
                || flag == CBC_FLAG_PRIM_RECEIVER || flag == CBC_FLAG_FPRIM_RECEIVER;
        default: return 0;
    }
}

static void visit_field(Validation* validation, CbcValidationLocation location,
                        CbcRecordSchema const* record, CbcFieldSchema const* field, uint32_t depth) {
    ExprUniverse const* universe = validation->universe;
    Entity entity = location.entity;
    Tag tag = universe->tags[entity];
    if (field->allows_none && is_tag(validation, entity, CBC_NONE)) {
        enter(validation, location, depth);
        return;
    }
    switch (field->kind) {
        case CBC_VALUE_STRING:
        case CBC_VALUE_SYMBOL:
            if (tag != EXPR_STRING) {
                report(validation, location, CBC_INVALID_VALUE);
                return;
            }
            if (field->property == CBC_PROP_ENUM_KIND) {
                int found = 0;
                for (Tag kind = CBC_ENUM_NOT_ENUM; kind <= CBC_ENUM_PRIMITIVE; kind++) {
                    found |= is_tag(validation, entity, kind);
                }
                if (!found) {
                    report(validation, location, CBC_INVALID_VALUE);
                }
            }
            break;
        case CBC_VALUE_SIGNED:
        case CBC_VALUE_UNSIGNED:
            if (tag != EXPR_INT_NUMBER || (field->property == CBC_PROP_NATIVE_CALLS
                && universe->expressions[entity].inum > 1)) {
                report(validation, location, CBC_INVALID_VALUE);
                return;
            }
            break;
        case CBC_VALUE_RECORD:
            visit_record(validation, location, nested_kind(record->etag, field->property), depth);
            return;
        case CBC_VALUE_SEQUENCE: {
            if (tag != EXPR_LIST) {
                report(validation, location, CBC_INVALID_VALUE);
                return;
            }
            if (!enter(validation, location, depth)) {
                return;
            }
            uint32_t index = 0;
            for (EntityList const* link = universe->expressions[entity].entities;
                 link != &entity_list_dummy; link = link->link, index++) {
                CbcValidationLocation child = child_location(location, link->entity, index);
                if (field->property == CBC_PROP_INSTRUCTIONS) {
                    visit_instruction(validation, child, depth + 1);
                } else if (field->property == CBC_PROP_FLAGS) {
                    int found = 0;
                    for (Tag flag = CBC_FLAG_PUBLIC; flag <= CBC_FLAG_VOLATILE; flag++) {
                        found |= flag_allowed(record->etag, flag) && is_tag(validation, link->entity, flag);
                    }
                    if (!found) {
                        report(validation, child, CBC_INVALID_VALUE);
                    }
                    enter(validation, child, depth + 1);
                } else {
                    visit_record(validation, child, nested_kind(record->etag, field->property), depth + 1);
                }
            }
            if (field->property == CBC_PROP_SUBREFS && !index) {
                report(validation, location, CBC_INVALID_VALUE);
            }
            return;
        }
        default: break;
    }
    enter(validation, location, depth);
}

static void visit_record(Validation* validation, CbcValidationLocation location, int expected, uint32_t depth) {
    if (!enter(validation, location, depth)) {
        return;
    }
    ExprUniverse const* universe = validation->universe;
    if (universe->tags[location.entity] != EXPR_LIST) {
        report(validation, location, CBC_INVALID_RECORD);
        return;
    }
    EntityList const* list = universe->expressions[location.entity].entities;
    size_t count = entity_list_length(universe->expressions[location.entity].entities);
    Arena arena = ARENA_INITIALIZER;
    CbcProperty* properties = arena_zalloc(&arena, (count ? count : 1) * sizeof(*properties));
    Entity etag = ILLEGAL_ENTITY;
    size_t index = 0;
    for (EntityList const* link = list; link != &entity_list_dummy; link = link->link, index++) {
        CbcValidationLocation child = child_location(location, link->entity, (uint32_t) index);
        if (!pair(validation, link->entity, &properties[index].property, &properties[index].value)) {
            properties[index].property = ILLEGAL_ENTITY;
            report(validation, child, CBC_INVALID_PAIR);
            continue;
        }
        child.property = properties[index].property;
        for (size_t previous = 0; previous < index; previous++) {
            if (properties[previous].property != ILLEGAL_ENTITY
                && same_name(validation, properties[previous].property, properties[index].property)) {
                report(validation, child, CBC_DUPLICATE_PROPERTY);
                break;
            }
        }
        if (is_tag(validation, properties[index].property, CBC_PROP_ETAG)) {
            etag = properties[index].value;
        }
    }
    if (etag == ILLEGAL_ENTITY || (expected >= 0 && !is_tag(validation, etag, (Tag) expected))) {
        report(validation, location, CBC_INVALID_RECORD);
        arena_free(&arena);
        return;
    }
    CbcRecordSchema const* schema = cbc_schema_find(universe, properties, count);
    if (!schema) {
        report(validation, location, CBC_INVALID_RECORD);
        arena_free(&arena);
        return;
    }
    for (size_t field = 0; field < schema->field_count; field++) {
        int found = 0;
        for (index = 0; index < count; index++) {
            if (is_tag(validation, properties[index].property, schema->fields[field].property)) {
                properties[index].schema = &schema->fields[field];
                found = 1;
            }
        }
        int optional_args = schema->etag == CBC_ETAG_TYPESIG
            && schema->fields[field].property == CBC_PROP_TYPEARGS
            && schema->discriminator_value != CBC_TYPE_FUNCTIONAL;
        if (!found && !optional_args) {
            CbcValidationLocation missing = location;
            missing.property = ILLEGAL_ENTITY;
            missing.expected_property = schema->fields[field].property;
            report(validation, missing, CBC_MISSING_PROPERTY);
        }
    }
    for (index = 0; index < count; index++) {
        CbcProperty const* property = &properties[index];
        if (property->property == ILLEGAL_ENTITY) {
            continue;
        }
        if (is_tag(validation, property->property, CBC_PROP_ETAG)) {
            continue;
        }
        CbcValidationLocation child = child_location(location, property->value, (uint32_t) index);
        child.property = property->property;
        if (!property->schema) {
            report(validation, child, CBC_UNKNOWN_PROPERTY);
            continue;
        }
        visit_field(validation, child, schema, property->schema, depth + 1);
    }
    arena_free(&arena);
}

static CbcOperandKind operand_kind(Validation const* validation, Entity name) {
    for (CbcOperandKind kind = 0; kind < CBC_OPERAND_COUNT; kind++) {
        if (named(validation, name, cbc_operand_name(kind))) {
            return kind;
        }
    }
    return CBC_OPERAND_COUNT;
}

static int visit_operand(Validation* validation, CbcValidationLocation location,
                         CbcOperandKind expected, uint32_t depth, Operand* result) {
    if (!enter(validation, location, depth)) {
        return 0;
    }
    uint32_t errors = validation->errors;
    Entity name;
    Entity payload;
    if (!pair(validation, location.entity, &name, &payload)) {
        report(validation, location, CBC_INVALID_PAIR);
        return 0;
    }
    CbcOperandKind kind = operand_kind(validation, name);
    CbcOperandSchema const* schema = cbc_operand_schema(kind);
    CbcOperandSchema const* wanted_schema = cbc_operand_schema(expected);
    int matches = expected == CBC_OPERAND_COUNT || kind == expected;
    if (wanted_schema) {
        for (size_t index = 0; index < wanted_schema->alternative_count; index++) {
            matches |= kind == wanted_schema->alternatives[index];
        }
    }
    if (!schema || !matches || schema->payload == CBC_PAYLOAD_ALTERNATIVE) {
        report(validation, location, CBC_INVALID_OPERAND);
        return 0;
    }
    *result = (Operand) {.payload = payload, .kind = kind};
    ExprUniverse const* universe = validation->universe;
    Tag tag = universe->tags[payload];
    Expression const* value = &universe->expressions[payload];
    CbcValidationLocation child = child_location(location, payload, 1);
    if (schema->payload != CBC_PAYLOAD_RECORD
        && !enter(validation, child, depth + 1)) {
        return 0;
    }
    switch (schema->payload) {
        case CBC_PAYLOAD_INTEGER_WIDTH:
        case CBC_PAYLOAD_FLOAT_WIDTH:
        case CBC_PAYLOAD_ARITHMETIC_WIDTH:
        case CBC_PAYLOAD_CAST_FROM:
        case CBC_PAYLOAD_CAST_TO:
        case CBC_PAYLOAD_FUNARY_OP:
        case CBC_PAYLOAD_FBIN_OP:
        case CBC_PAYLOAD_COMMON_OP:
        case CBC_PAYLOAD_CHECKED_OP:
        case CBC_PAYLOAD_SATURATING_OP:
        case CBC_PAYLOAD_BRANCH_OP:
        case CBC_PAYLOAD_LOAD_ACCESS_KIND:
        case CBC_PAYLOAD_STORE_ACCESS_KIND:
        case CBC_PAYLOAD_RETURN_OP:
            if (tag != EXPR_STRING || !cbc_selector_find(kind, value->string, &result->selector)) {
                report(validation, child, CBC_INVALID_SELECTOR);
            }
            break;
        case CBC_PAYLOAD_NONE:
            if (!is_tag(validation, payload, CBC_NONE)) {
                report(validation, child, CBC_INVALID_VALUE);
            }
            break;
        case CBC_PAYLOAD_UNSIGNED:
        case CBC_PAYLOAD_SIGNED:
            if (tag != EXPR_INT_NUMBER || value->inum < schema->minimum || value->inum > schema->maximum) {
                report(validation, child, CBC_INVALID_VALUE);
            }
            break;
        case CBC_PAYLOAD_FLOAT:
            if (tag != EXPR_FLOAT_NUMBER) {
                report(validation, child, CBC_INVALID_VALUE);
            }
            break;
        case CBC_PAYLOAD_RECORD:
            visit_record(validation, child, schema->record_tag, depth + 1);
            break;
        case CBC_PAYLOAD_GROUP: {
            if (tag != EXPR_LIST) {
                report(validation, child, CBC_INVALID_VALUE);
                break;
            }
            size_t count = entity_list_length(value->entities);
            if (count < schema->minimum_count || count > schema->maximum_count) {
                report(validation, child, CBC_INVALID_ARITY);
            }
            size_t index = 0;
            for (EntityList const* link = value->entities; link != &entity_list_dummy; link = link->link, index++) {
                CbcValidationLocation member = child_location(child, link->entity, (uint32_t) index);
                size_t position = schema->repeated ? 0 : index;
                Operand operand;
                if (!visit_operand(validation, member, CBC_OPERAND_COUNT, depth + 2, &operand)
                    || position >= schema->member_count) {
                    continue;
                }
                CbcOperandMember const* descriptor = &schema->members[position];
                int accepted = 0;
                for (size_t choice = 0; choice < descriptor->kind_count; choice++) {
                    accepted |= operand.kind == descriptor->kinds[choice];
                }
                if (!accepted) {
                    report(validation, member, CBC_INVALID_OPERAND);
                    continue;
                }
                if (universe->tags[operand.payload] == EXPR_INT_NUMBER) {
                    uint64_t number = universe->expressions[operand.payload].inum;
                    int allowed = !descriptor->value_count;
                    for (size_t choice = 0; choice < descriptor->value_count; choice++) {
                        allowed |= number == descriptor->values[choice];
                    }
                    if (!allowed || number < descriptor->minimum || number > descriptor->maximum) {
                        report(validation, member, CBC_INVALID_VALUE);
                    }
                }
            }
            break;
        }
        default: report(validation, location, CBC_INVALID_OPERAND); break;
    }
    return errors == validation->errors;
}

static int instruction_semantics(Validation* validation, CbcInstruction kind,
                                 Operand const* operands, uint32_t count) {
    if (!count) {
        return 1;
    }
    if (kind == CBC_INSTR_FPOWI) {
        static char const* const widths[] = {"32", "64"};
        for (size_t index = 0; index < sizeof(widths) / sizeof(*widths); index++) {
            if (named(validation, operands[0].payload, widths[index])) {
                return 1;
            }
        }
        return 0;
    }
    CbcInstructionSchema const* schema = cbc_instruction_schema(kind);
    CbcOperandKind const* kinds = schema->operands;
    CbcSelector const* selector = &operands[0].selector;
    switch (operands[0].kind) {
        case CBC_RETURN_OP:
        case CBC_LOAD_ACCESS_KIND:
        case CBC_STORE_ACCESS_KIND: return kinds[1] == selector->destination;
        case CBC_CAST_FROM: {
            CbcCast cast;
            int checked = kind == CBC_INSTR_CHECKED_CAST_IREG_IREG || kind == CBC_INSTR_CHECKED_CAST_IREG_FREG;
            return cbc_cast_type_parse(validation->universe->expressions[operands[0].payload].string, &cast.from)
                && cbc_cast_type_parse(validation->universe->expressions[operands[1].payload].string, &cast.to)
                && cbc_cast_supported(cast, checked) && kinds[2] == cbc_cast_bank(cast.to)
                && kinds[3] == cbc_cast_bank(cast.from);
        }
        case CBC_BRANCH_OP: {
            uint32_t right = count - 1;
            if (kinds[right] == CBC_OPERAND_INSTRUCTION_NUMBER) {
                right--;
            }
            if (kinds[right - 1] != selector->source) {
                return 0;
            }
            if (kinds[right] != CBC_OPERAND_INT_IMMEDIATE) {
                return kinds[right] == selector->source;
            }
            return selector->category != CBC_SELECTOR_FLOAT_COMPARISON
                && (selector->category != CBC_SELECTOR_REFERENCE_COMPARISON
                    || !validation->universe->expressions[operands[right].payload].inum);
        }
        default: return 1;
    }
}

static void visit_instruction(Validation* validation, CbcValidationLocation location, uint32_t depth) {
    if (!enter(validation, location, depth)) {
        return;
    }
    ExprUniverse const* universe = validation->universe;
    if (universe->tags[location.entity] != EXPR_LIST) {
        report(validation, location, CBC_INVALID_INSTRUCTION);
        return;
    }
    EntityList const* head = universe->expressions[location.entity].entities;
    CbcInstruction kind = 0;
    for (; kind < CBC_INSTR_COUNT; kind++) {
        if (head != &entity_list_dummy && named(validation, head->entity, cbc_instruction_name(kind))) {
            break;
        }
    }
    if (kind == CBC_INSTR_COUNT) {
        report(validation, location, CBC_INVALID_INSTRUCTION);
        return;
    }
    uint32_t arity = cbc_instruction_arity(kind);
    if (!entity_list_has_length(head->link, arity)) {
        report(validation, location, CBC_INVALID_ARITY);
        return;
    }
    Operand operands[CBC_MAX_INSTRUCTION_OPERANDS] = {0};
    uint32_t errors = validation->errors;
    uint32_t index = 0;
    for (EntityList const* link = head->link; link != &entity_list_dummy; link = link->link, index++) {
        visit_operand(validation, child_location(location, link->entity, index),
            cbc_instruction_operand_kind(kind, index), depth + 1, &operands[index]);
    }
    if (validation->errors == errors && !instruction_semantics(validation, kind, operands, arity)) {
        report(validation, location, CBC_INVALID_COMBINATION);
    }
}

static CbcValidationStatus validate(ExprUniverse const* universe, Entity root,
    CbcValidationVisitor const* visitor, void* context, int file) {
    if (!universe) {
        return CBC_INVALID_ARGUMENT;
    }
    Validation validation = {universe, visitor, context, CBC_VALID, 0};
    CbcValidationLocation location = {root, ILLEGAL_ENTITY, ILLEGAL_ENTITY, 0, -1};
    if (!file && universe->tags[root] == EXPR_LIST
        && universe->expressions[root].entities != &entity_list_dummy) {
        Entity head = universe->expressions[root].entities->entity;
        if (operand_kind(&validation, head) != CBC_OPERAND_COUNT) {
            Operand operand;
            visit_operand(&validation, location, CBC_OPERAND_COUNT, 0, &operand);
            return validation.status;
        }
        for (CbcInstruction kind = 0; kind < CBC_INSTR_COUNT; kind++) {
            if (named(&validation, head, cbc_instruction_name(kind))) {
                visit_instruction(&validation, location, 0);
                return validation.status;
            }
        }
    }
    visit_record(&validation, location, file ? CBC_ETAG_FILE : -1, 0);
    return validation.status;
}

CbcValidationStatus cbc_validate_file(ExprUniverse const* universe, Entity root,
    CbcValidationVisitor const* visitor, void* context) {
    return validate(universe, root, visitor, context, 1);
}

CbcValidationStatus cbc_validate(ExprUniverse const* universe, Entity root,
    CbcValidationVisitor const* visitor, void* context) {
    return validate(universe, root, visitor, context, 0);
}
