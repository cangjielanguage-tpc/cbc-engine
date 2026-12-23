#include "cbc_validate.h"
#include "cbc_instruction_schema.h"
#include "cbc_schema.h"
#include "cbc_selectors.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    Entity entity;
    Entity property;
} CbcValidationLocation;

typedef struct LabelOccurrence {
    Entity name;
    CbcValidationLocation location;
    struct LabelOccurrence* next;
} LabelOccurrence;

typedef struct {
    Arena* arena;
    LabelOccurrence* bindings;
    LabelOccurrence* references;
    LabelOccurrence** reference_tail;
} LabelScope;

typedef struct {
    ExprUniverse const* universe;
    CbcValidationError* error;
    CbcValidationStatus status;
    LabelScope* labels;
} Validation;

typedef struct {
    Entity payload;
    CbcOperandKind kind;
    CbcSelector selector;
} Operand;

static void report(Validation* validation, CbcValidationLocation location, CbcValidationStatus status) {
    if (validation->status != CBC_VALID) {
        return;
    }
    validation->status = status;
    if (validation->error) {
        *validation->error = (CbcValidationError){status, location.entity, location.property};
    }
}

static int valid_entity(Validation const* validation, Entity entity) {
    ExprUniverse const* universe = validation->universe;
    return entity < universe->expr_count && universe->tags && universe->expressions &&
           universe->tags[entity] >= EXPR_STRING && universe->tags[entity] <= EXPR_LIST &&
           (universe->tags[entity] != EXPR_STRING || universe->expressions[entity].string);
}

static int enter(Validation* validation, CbcValidationLocation location, uint32_t depth) {
    if (validation->status != CBC_VALID) {
        return 0;
    }
    if (depth >= 256) {
        report(validation, location, CBC_VALIDATION_DEPTH);
        return 0;
    }
    if (!valid_entity(validation, location.entity)) {
        report(validation, location, CBC_INVALID_VALUE);
        return 0;
    }
    ExprUniverse const* universe = validation->universe;
    if (universe->tags[location.entity] == EXPR_LIST) {
        EntityList const* slow = universe->expressions[location.entity].entities;
        EntityList const* fast = slow;
        while (fast != &entity_list_dummy) {
            if (!fast || !fast->link) {
                report(validation, location, CBC_INVALID_VALUE);
                return 0;
            }
            fast = fast->link;
            if (fast == &entity_list_dummy) {
                break;
            }
            if (!fast || !fast->link) {
                report(validation, location, CBC_INVALID_VALUE);
                return 0;
            }
            fast = fast->link;
            slow = slow->link;
            if (fast == slow) {
                report(validation, location, CBC_INVALID_VALUE);
                return 0;
            }
        }
        for (EntityList const* link = universe->expressions[location.entity].entities; link != &entity_list_dummy;
             link = link->link) {
            if (!valid_entity(validation, link->entity)) {
                location.entity = link->entity;
                report(validation, location, CBC_INVALID_VALUE);
                return 0;
            }
        }
    }
    return 1;
}

static int is_tag(Validation const* validation, Entity entity, Tag tag) {
    ExprUniverse const* universe = validation->universe;
    if (!valid_entity(validation, entity) || universe->tags[entity] != EXPR_STRING) {
        return 0;
    }
    struct ExprString const* text = universe->expressions[entity].string;
    char const* name = cbc_tag_name(tag);
    return text->size == strlen(name) && !memcmp(text->string, name, text->size);
}

static CbcValidationLocation child_location(CbcValidationLocation parent, Entity entity) {
    return (CbcValidationLocation){entity, parent.property};
}

static int pair(Validation* validation, Entity entity, Entity* name, Entity* value) {
    ExprUniverse const* universe = validation->universe;
    if (!enter(validation, (CbcValidationLocation){.entity = entity, .property = ILLEGAL_ENTITY}, 0) ||
        universe->tags[entity] != EXPR_LIST) {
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

static int named(Validation const* validation, Entity entity, char const* name) {
    if (!valid_entity(validation, entity) || validation->universe->tags[entity] != EXPR_STRING) {
        return 0;
    }
    struct ExprString const* text = validation->universe->expressions[entity].string;
    return text->size == strlen(name) && !memcmp(text->string, name, text->size);
}

static void visit_generic(Validation*, CbcValidationLocation, uint32_t);
static void visit_record(Validation*, CbcValidationLocation, int, uint32_t);
static void visit_instruction(Validation*, CbcValidationLocation, uint32_t);
static int visit_operand(Validation*, CbcValidationLocation, CbcOperandKind, uint32_t, Operand*);

static int nested_kind(Tag record, Tag property) {
    switch (property) {
    case CBC_PROP_EXCEPTIONS: return CBC_ETAG_EXCEPTION_REGION;
    case CBC_PROP_CODE_METADATA: return CBC_ETAG_CODE_METADATA;
    case CBC_PROP_DERIVED_POINTERS: return CBC_ETAG_DERIVED_POINTER;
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
        return flag == CBC_FLAG_PUBLIC || flag == CBC_FLAG_FINAL || flag == CBC_FLAG_ABSTRACT ||
               flag == CBC_FLAG_SEALED || flag == CBC_FLAG_CJN_AOT || flag == CBC_FLAG_PATCH ||
               flag == CBC_FLAG_INTERFACE || flag == CBC_FLAG_LAMBDA || flag == CBC_FLAG_RECORD ||
               flag == CBC_FLAG_ENUM;
    case CBC_ETAG_FIELD_DEF:
        return flag == CBC_FLAG_PUBLIC || flag == CBC_FLAG_PRIVATE || flag == CBC_FLAG_PROTECTED ||
               flag == CBC_FLAG_STATIC || flag == CBC_FLAG_CJN_AOT || flag == CBC_FLAG_FINAL;
    case CBC_ETAG_METHOD_DEF:
        if (flag == CBC_FLAG_PUBLIC || flag == CBC_FLAG_PRIVATE || flag == CBC_FLAG_PROTECTED ||
            flag == CBC_FLAG_FINAL || flag == CBC_FLAG_FOREIGN || flag == CBC_FLAG_ABSTRACT ||
            flag == CBC_FLAG_VIRTUAL || flag == CBC_FLAG_PKG_INIT || flag == CBC_FLAG_LIT_INIT) {
            return 1;
        }
        return flag == CBC_FLAG_SRET || flag == CBC_FLAG_HAS_OUTER_TI || flag == CBC_FLAG_CJN_AOT ||
               flag == CBC_FLAG_STATIC || flag == CBC_FLAG_HAS_THIS_TI || flag == CBC_FLAG_MUT ||
               flag == CBC_FLAG_REC_RECEIVER || flag == CBC_FLAG_REF_RECEIVER || flag == CBC_FLAG_PRIM_RECEIVER ||
               flag == CBC_FLAG_FPRIM_RECEIVER;
    case CBC_ETAG_METHOD_REF:
        return flag == CBC_FLAG_SRET || flag == CBC_FLAG_HAS_OUTER_TI || flag == CBC_FLAG_HAS_FTVARS ||
               flag == CBC_FLAG_CJN_AOT || flag == CBC_FLAG_STATIC || flag == CBC_FLAG_HAS_THIS_TI ||
               flag == CBC_FLAG_MUT || flag == CBC_FLAG_REC_RECEIVER || flag == CBC_FLAG_REF_RECEIVER ||
               flag == CBC_FLAG_PRIM_RECEIVER || flag == CBC_FLAG_FPRIM_RECEIVER;
    default: return 0;
    }
}

static void visit_field(Validation* validation, CbcValidationLocation location, CbcRecordSchema const* record,
                        CbcFieldSchema const* field, uint32_t depth) {
    if (!enter(validation, location, depth)) {
        return;
    }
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
        if ((field->property == CBC_PROP_START || field->property == CBC_PROP_END ||
             field->property == CBC_PROP_TARGET || field->property == CBC_PROP_POSITION) &&
            !universe->expressions[entity].string->size) {
            report(validation, location, CBC_INVALID_VALUE);
        }
        if (field->property == CBC_PROP_ENUM_KIND) {
            int found = 0;
            for (Tag kind = CBC_ENUM_NOT_ENUM; validation->status == CBC_VALID && (kind <= CBC_ENUM_PRIMITIVE);
                 kind++) {
                found |= is_tag(validation, entity, kind);
            }
            if (!found) {
                report(validation, location, CBC_INVALID_VALUE);
            }
        }
        break;
    case CBC_VALUE_SIGNED:
    case CBC_VALUE_UNSIGNED:
        if (tag != EXPR_INT_NUMBER) {
            report(validation, location, CBC_INVALID_VALUE);
            return;
        }
        if ((field->bounded && (universe->expressions[entity].inum < field->minimum ||
                                universe->expressions[entity].inum > field->maximum)) ||
            (universe->expressions[entity].inum & field->forbidden_bits)) {
            report(validation, location, CBC_INVALID_VALUE);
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
             validation->status == CBC_VALID && (link != &entity_list_dummy); link = link->link, index++) {
            CbcValidationLocation child = child_location(location, link->entity);
            if (field->property == CBC_PROP_INSTRUCTIONS) {
                visit_instruction(validation, child, depth + 1);
            } else if (field->property == CBC_PROP_LIVE_REFS_SLOTS || field->property == CBC_PROP_LIVE_STACK_SLOTS) {
                if (universe->tags[link->entity] != EXPR_INT_NUMBER ||
                    universe->expressions[link->entity].inum > UINT16_MAX) {
                    report(validation, child, CBC_INVALID_VALUE);
                }
                for (EntityList const* previous = universe->expressions[entity].entities;
                     validation->status == CBC_VALID && (previous != link); previous = previous->link) {
                    if (previous->entity == link->entity) {
                        report(validation, child, CBC_INVALID_COMBINATION);
                        break;
                    }
                }
                enter(validation, child, depth + 1);
            } else if (field->property == CBC_PROP_FLAGS) {
                int found = 0;
                for (Tag flag = CBC_FLAG_PUBLIC; validation->status == CBC_VALID && (flag <= CBC_FLAG_VOLATILE);
                     flag++) {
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
        if (field->bounded_count && (index < field->minimum_count || index > field->maximum_count)) {
            report(validation, location, CBC_INVALID_VALUE);
        }
        return;
    }
    default: visit_generic(validation, location, depth); return;
    }
    enter(validation, location, depth);
}

static Entity metadata_field(Validation const* validation, Entity record, Tag property) {
    for (EntityList const* link = validation->universe->expressions[record].entities; link != &entity_list_dummy;
         link = link->link) {
        EntityList const* pair = validation->universe->expressions[link->entity].entities;
        if (is_tag(validation, pair->entity, property)) {
            return pair->link->entity;
        }
    }
    return ILLEGAL_ENTITY;
}

static int record_has_flag(Validation const* validation, Entity record, Tag flag) {
    Entity flags = metadata_field(validation, record, CBC_PROP_FLAGS);
    if (flags == ILLEGAL_ENTITY) {
        return 0;
    }
    for (EntityList const* link = validation->universe->expressions[flags].entities; link != &entity_list_dummy;
         link = link->link) {
        if (is_tag(validation, link->entity, flag)) {
            return 1;
        }
    }
    return 0;
}

static void verify_record_metadata(Validation* validation, CbcValidationLocation location, Tag tag) {
    Entity record = location.entity;
    unsigned access = record_has_flag(validation, record, CBC_FLAG_PUBLIC) +
                      record_has_flag(validation, record, CBC_FLAG_PRIVATE) +
                      record_has_flag(validation, record, CBC_FLAG_PROTECTED);
    unsigned abi = 0;
    Tag const abi_flags[] = {CBC_FLAG_STATIC,        CBC_FLAG_HAS_THIS_TI,  CBC_FLAG_MUT,
                             CBC_FLAG_REC_RECEIVER,  CBC_FLAG_REF_RECEIVER, CBC_FLAG_PRIM_RECEIVER,
                             CBC_FLAG_FPRIM_RECEIVER};
    if (tag == CBC_ETAG_METHOD_DEF || tag == CBC_ETAG_METHOD_REF) {
        for (size_t index = 0; validation->status == CBC_VALID && (index < sizeof(abi_flags) / sizeof(*abi_flags));
             ++index) {
            abi += record_has_flag(validation, record, abi_flags[index]);
        }
    }
    if (access > 1 || abi > 1) {
        report(validation, location, CBC_INVALID_COMBINATION);
    }
    if (tag != CBC_ETAG_METHOD_REF && tag != CBC_ETAG_FIELD_REF) {
        return;
    }
    Entity aot = metadata_field(validation, record, CBC_PROP_AOT_DATA);
    int present = aot != ILLEGAL_ENTITY && !is_tag(validation, aot, CBC_NONE);
    if (tag == CBC_ETAG_METHOD_REF) {
        if (present != record_has_flag(validation, record, CBC_FLAG_CJN_AOT)) {
            report(validation, location, CBC_INVALID_COMBINATION);
        }
        Entity typevars = metadata_field(validation, record, CBC_PROP_TYPEVARS);
        if (typevars != ILLEGAL_ENTITY && validation->universe->expressions[typevars].entities != &entity_list_dummy &&
            !record_has_flag(validation, record, CBC_FLAG_HAS_FTVARS)) {
            report(validation, location, CBC_INVALID_COMBINATION);
        }
    }
    if (present) {
        Entity kind = metadata_field(validation, aot, CBC_PROP_KIND);
        int allowed =
            tag == CBC_ETAG_METHOD_REF
                ? is_tag(validation, kind, CBC_AOT_DIRECT_CALL) || is_tag(validation, kind, CBC_AOT_VIRTUAL_CALL) ||
                      is_tag(validation, kind, CBC_AOT_INTERFACE_CALL)
                : is_tag(validation, kind, CBC_AOT_STATIC_FIELD) || is_tag(validation, kind, CBC_AOT_INSTANCE_FIELD);
        if (!allowed) {
            report(validation, location, CBC_INVALID_COMBINATION);
        }
    }
}

typedef struct {
    Entity name;
    uint64_t position;
} LabelPosition;

typedef struct {
    LabelPosition* entries;
    size_t count;
} LabelPositions;

static int compare_label_positions(void const* left, void const* right) {
    Entity first = ((LabelPosition const*)left)->name;
    Entity second = ((LabelPosition const*)right)->name;
    return (first > second) - (first < second);
}

static LabelPositions collect_label_positions(Validation* validation, Entity instructions, Arena* arena,
                                              CbcValidationLocation location) {
    ExprUniverse const* universe = validation->universe;
    size_t count = 0;
    EntityList const* list = universe->expressions[instructions].entities;
    for (EntityList const* link = list; link != &entity_list_dummy; link = link->link) {
        EntityList const* instruction = universe->expressions[link->entity].entities;
        count += named(validation, instruction->entity, "instr.bind");
    }
    LabelPositions labels = {.count = count};
    if (!count) {
        return labels;
    }
    labels.entries = arena_alloc(arena, count * sizeof(*labels.entries));
    size_t index = 0;
    uint64_t position = 0;
    for (EntityList const* link = list; link != &entity_list_dummy; link = link->link) {
        EntityList const* instruction = universe->expressions[link->entity].entities;
        if (named(validation, instruction->entity, "instr.bind")) {
            EntityList const* operand = universe->expressions[instruction->link->entity].entities;
            labels.entries[index++] = (LabelPosition){operand->link->entity, position};
        } else {
            position++;
        }
    }
    qsort(labels.entries, count, sizeof(*labels.entries), compare_label_positions);
    for (index = 1; index < count; index++) {
        if (labels.entries[index - 1].name == labels.entries[index].name) {
            location.entity = labels.entries[index].name;
            report(validation, location, CBC_DUPLICATE_LABEL);
            break;
        }
    }
    return labels;
}

static uint64_t label_position(Validation* validation, LabelPositions const* labels, Entity name,
                               CbcValidationLocation location) {
    LabelPosition key = {.name = name};
    LabelPosition const* found = labels->count
        ? bsearch(&key, labels->entries, labels->count, sizeof(*labels->entries), compare_label_positions)
        : NULL;
    if (found) {
        return found->position;
    }
    location.entity = name;
    report(validation, location, CBC_UNBOUND_LABEL);
    return UINT64_MAX;
}

static int contains_number(Validation const* validation, Entity list, uint64_t number) {
    if (list == ILLEGAL_ENTITY) {
        return 0;
    }
    for (EntityList const* link = validation->universe->expressions[list].entities; link != &entity_list_dummy;
         link = link->link) {
        if (validation->universe->expressions[link->entity].inum == number) {
            return 1;
        }
    }
    return 0;
}

static void verify_method_metadata(Validation* validation, CbcValidationLocation location, Arena* arena) {
    ExprUniverse const* universe = validation->universe;
    Entity code = location.entity;
    Entity segment = metadata_field(validation, code, CBC_PROP_SEGMENT);
    Entity instructions = metadata_field(validation, segment, CBC_PROP_INSTRUCTIONS);
    LabelPositions labels = collect_label_positions(validation, instructions, arena, location);
    uint64_t slots = universe->expressions[metadata_field(validation, code, CBC_PROP_UNTYPED_STACK_SLOTS)].inum;
    Entity exceptions = metadata_field(validation, code, CBC_PROP_EXCEPTIONS);
    CbcValidationLocation exception_list = child_location(location, exceptions);
    for (EntityList const* link = universe->expressions[exceptions].entities;
         validation->status == CBC_VALID && (link != &entity_list_dummy); link = link->link) {
        CbcValidationLocation entry = child_location(exception_list, link->entity);
        Entity start = metadata_field(validation, link->entity, CBC_PROP_START);
        Entity end = metadata_field(validation, link->entity, CBC_PROP_END);
        Entity target = metadata_field(validation, link->entity, CBC_PROP_TARGET);
        uint64_t first = label_position(validation, &labels, start, entry);
        uint64_t last = label_position(validation, &labels, end, entry);
        uint64_t handler = label_position(validation, &labels, target, entry);
        if (first == UINT64_MAX || last == UINT64_MAX || handler == UINT64_MAX) {
            continue;
        }
        if (first > last || (first != last && first == handler)) {
            report(validation, entry, CBC_INVALID_COMBINATION);
        }
        for (EntityList const* previous = universe->expressions[exceptions].entities;
             validation->status == CBC_VALID && (previous != link); previous = previous->link) {
            Entity prior = previous->entity;
            uint64_t prior_start =
                label_position(validation, &labels, metadata_field(validation, prior, CBC_PROP_START), entry);
            uint64_t prior_end =
                label_position(validation, &labels, metadata_field(validation, prior, CBC_PROP_END), entry);
            uint64_t prior_target =
                label_position(validation, &labels, metadata_field(validation, prior, CBC_PROP_TARGET), entry);
            if (prior_start == UINT64_MAX || prior_end == UINT64_MAX || prior_target == UINT64_MAX) {
                continue;
            }
            if (handler != prior_target && first < prior_end && last > prior_start &&
                !(prior_start <= first && last <= prior_end) && !(first <= prior_start && prior_end <= last)) {
                report(validation, entry, CBC_INVALID_COMBINATION);
            }
        }
    }
    if (validation->status != CBC_VALID) {
        return;
    }
    Entity maps = metadata_field(validation, code, CBC_PROP_CODE_METADATA);
    CbcValidationLocation map_list = child_location(location, maps);
    for (EntityList const* link = universe->expressions[maps].entities;
         validation->status == CBC_VALID && (link != &entity_list_dummy); link = link->link) {
        CbcValidationLocation entry = child_location(map_list, link->entity);
        Entity name = metadata_field(validation, link->entity, CBC_PROP_POSITION);
        uint64_t position = label_position(validation, &labels, name, entry);
        for (EntityList const* previous = universe->expressions[maps].entities;
             validation->status == CBC_VALID && (previous != link); previous = previous->link) {
            Entity prior_name = metadata_field(validation, previous->entity, CBC_PROP_POSITION);
            if (position != UINT64_MAX && position == label_position(validation, &labels, prior_name, entry)) {
                report(validation, entry, CBC_INVALID_COMBINATION);
            }
        }
        Tag slot_fields[] = {CBC_PROP_LIVE_REFS_SLOTS, CBC_PROP_LIVE_STACK_SLOTS};
        for (size_t field = 0; validation->status == CBC_VALID && (field < 2); field++) {
            Entity resources = metadata_field(validation, link->entity, slot_fields[field]);
            if (resources == ILLEGAL_ENTITY) {
                continue;
            }
            for (EntityList const* resource = universe->expressions[resources].entities;
                 validation->status == CBC_VALID && (resource != &entity_list_dummy); resource = resource->link) {
                if (universe->expressions[resource->entity].inum >= slots) {
                    report(validation, child_location(entry, resource->entity), CBC_INVALID_VALUE);
                }
            }
        }
        Entity mask_value = metadata_field(validation, link->entity, CBC_PROP_LIVE_REFS_MASK);
        uint64_t mask = mask_value == ILLEGAL_ENTITY ? 0 : universe->expressions[mask_value].inum;
        Entity resources = metadata_field(validation, link->entity, CBC_PROP_LIVE_REFS_SLOTS);
        Entity pairs = metadata_field(validation, link->entity, CBC_PROP_DERIVED_POINTERS);
        if (pairs == ILLEGAL_ENTITY) {
            continue;
        }
        for (EntityList const* pair = universe->expressions[pairs].entities;
             validation->status == CBC_VALID && (pair != &entity_list_dummy); pair = pair->link) {
            CbcValidationLocation pair_location = child_location(entry, pair->entity);
            uint64_t base = universe->expressions[metadata_field(validation, pair->entity, CBC_PROP_BASE)].inum;
            uint64_t derived = universe->expressions[metadata_field(validation, pair->entity, CBC_PROP_DERIVED)].inum;
            int base_root =
                base < 14 ? (mask & (UINT64_C(1) << base)) != 0 : contains_number(validation, resources, base - 14);
            int derived_root = derived < 14 ? (mask & (UINT64_C(1) << derived)) != 0
                                            : contains_number(validation, resources, derived - 14);
            if ((base >= 14 && base - 14 >= slots) || (derived >= 14 && derived - 14 >= slots)) {
                report(validation, pair_location, CBC_INVALID_VALUE);
            }
            if (base == derived || !base_root || derived_root) {
                report(validation, pair_location, CBC_INVALID_COMBINATION);
            }
            for (EntityList const* previous = universe->expressions[pairs].entities;
                 validation->status == CBC_VALID && (previous != pair); previous = previous->link) {
                Entity prior = metadata_field(validation, previous->entity, CBC_PROP_DERIVED);
                if (universe->expressions[prior].inum == derived) {
                    report(validation, pair_location, CBC_INVALID_COMBINATION);
                }
            }
        }
    }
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
    for (EntityList const* link = list; validation->status == CBC_VALID && (link != &entity_list_dummy);
         link = link->link, index++) {
        CbcValidationLocation child = child_location(location, link->entity);
        if (!pair(validation, link->entity, &properties[index].property, &properties[index].value)) {
            properties[index].property = ILLEGAL_ENTITY;
            report(validation, child, CBC_INVALID_PAIR);
            continue;
        }
        child.property = properties[index].property;
        for (size_t previous = 0; validation->status == CBC_VALID && (previous < index); previous++) {
            if (properties[previous].property != ILLEGAL_ENTITY &&
                properties[previous].property == properties[index].property) {
                report(validation, child, CBC_DUPLICATE_PROPERTY);
                break;
            }
        }
        if (is_tag(validation, properties[index].property, CBC_PROP_ETAG)) {
            etag = properties[index].value;
        }
    }
    if (validation->status != CBC_VALID) {
        arena_free(&arena);
        return;
    }
    if (etag == ILLEGAL_ENTITY || (expected >= 0 && !is_tag(validation, etag, (Tag)expected))) {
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
    for (size_t field = 0; validation->status == CBC_VALID && (field < schema->field_count); field++) {
        int found = 0;
        for (index = 0; validation->status == CBC_VALID && (index < count); index++) {
            if (is_tag(validation, properties[index].property, schema->fields[field].property)) {
                properties[index].schema = &schema->fields[field];
                found = 1;
            }
        }
        int optional_args = schema->etag == CBC_ETAG_TYPESIG && schema->fields[field].property == CBC_PROP_TYPEARGS &&
                            schema->discriminator_value != CBC_TYPE_FUNCTIONAL;
        if (!found && !optional_args && !schema->fields[field].optional) {
            CbcValidationLocation missing = location;
            missing.property = ILLEGAL_ENTITY;
            char const* name = cbc_tag_name(schema->fields[field].property);
            missing.property = expr_find_string(universe, name, (uint32_t)strlen(name));
            report(validation, missing, CBC_MISSING_PROPERTY);
        }
    }
    LabelScope labels = {.arena = &arena};
    labels.reference_tail = &labels.references;
    LabelScope* previous_labels = validation->labels;
    if (schema->etag == CBC_ETAG_SEGMENT) {
        validation->labels = &labels;
    }
    for (index = 0; validation->status == CBC_VALID && (index < count); index++) {
        CbcProperty const* property = &properties[index];
        if (property->property == ILLEGAL_ENTITY) {
            continue;
        }
        if (is_tag(validation, property->property, CBC_PROP_ETAG)) {
            continue;
        }
        CbcValidationLocation child = child_location(location, property->value);
        child.property = property->property;
        if (!property->schema) {
            report(validation, child, CBC_UNKNOWN_PROPERTY);
            continue;
        }
        visit_field(validation, child, schema, property->schema, depth + 1);
    }
    if (schema->etag == CBC_ETAG_SEGMENT) {
        for (LabelOccurrence const* reference = labels.references; validation->status == CBC_VALID && (reference);
             reference = reference->next) {
            int found = 0;
            for (LabelOccurrence const* binding = labels.bindings; validation->status == CBC_VALID && (binding);
                 binding = binding->next) {
                if (reference->name == binding->name) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                report(validation, reference->location, CBC_UNBOUND_LABEL);
            }
        }
    }
    validation->labels = previous_labels;
    if (validation->status == CBC_VALID) {
        verify_record_metadata(validation, location, schema->etag);
    }
    if (schema->etag == CBC_ETAG_METHOD_CODE && validation->status == CBC_VALID) {
        verify_method_metadata(validation, location, &arena);
    }
    arena_free(&arena);
}

static CbcOperandKind operand_kind(Validation const* validation, Entity name) {
    for (CbcOperandKind kind = 0; validation->status == CBC_VALID && (kind < CBC_OPERAND_COUNT); kind++) {
        if (named(validation, name, cbc_operand_name(kind))) {
            return kind;
        }
    }
    return CBC_OPERAND_COUNT;
}

static int visit_operand(Validation* validation, CbcValidationLocation location, CbcOperandKind expected,
                         uint32_t depth, Operand* result) {
    if (!enter(validation, location, depth)) {
        return 0;
    }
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
        for (size_t index = 0; validation->status == CBC_VALID && (index < wanted_schema->alternative_count); index++) {
            matches |= kind == wanted_schema->alternatives[index];
        }
    }
    if (!schema || !matches || schema->payload == CBC_PAYLOAD_ALTERNATIVE) {
        report(validation, location, CBC_INVALID_OPERAND);
        return 0;
    }
    *result = (Operand){.payload = payload, .kind = kind};
    ExprUniverse const* universe = validation->universe;
    Tag tag = universe->tags[payload];
    Expression const* value = &universe->expressions[payload];
    CbcValidationLocation child = child_location(location, payload);
    if (schema->payload != CBC_PAYLOAD_RECORD && !enter(validation, child, depth + 1)) {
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
    case CBC_PAYLOAD_LABEL:
        if (tag != EXPR_STRING || !value->string->size) {
            report(validation, child, CBC_INVALID_VALUE);
        }
        break;
    case CBC_PAYLOAD_FLOAT:
        if (tag != EXPR_FLOAT_NUMBER) {
            report(validation, child, CBC_INVALID_VALUE);
        }
        break;
    case CBC_PAYLOAD_RECORD: visit_record(validation, child, schema->record_tag, depth + 1); break;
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
        for (EntityList const* link = value->entities; validation->status == CBC_VALID && (link != &entity_list_dummy);
             link = link->link, index++) {
            CbcValidationLocation member = child_location(child, link->entity);
            size_t position = schema->repeated ? 0 : index;
            Operand operand;
            if (!visit_operand(validation, member, CBC_OPERAND_COUNT, depth + 2, &operand) ||
                position >= schema->member_count) {
                continue;
            }
            CbcOperandMember const* descriptor = NULL;
            size_t end = schema->repeated ? schema->member_count : position + 1;
            for (size_t candidate = position; validation->status == CBC_VALID && (candidate < end && !descriptor);
                 candidate++) {
                CbcOperandMember const* member_schema = &schema->members[candidate];
                for (size_t choice = 0; validation->status == CBC_VALID && (choice < member_schema->kind_count);
                     choice++) {
                    if (operand.kind == member_schema->kinds[choice]) {
                        descriptor = member_schema;
                        break;
                    }
                }
            }
            if (!descriptor) {
                report(validation, member, CBC_INVALID_OPERAND);
                continue;
            }
            if (universe->tags[operand.payload] == EXPR_INT_NUMBER) {
                uint64_t number = universe->expressions[operand.payload].inum;
                int allowed = !descriptor->value_count;
                for (size_t choice = 0; validation->status == CBC_VALID && (choice < descriptor->value_count);
                     choice++) {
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
    return validation->status == CBC_VALID;
}

static int instruction_semantics(Validation* validation, CbcInstruction kind, Operand const* operands, uint32_t count) {
    if (!count) {
        return 1;
    }
    for (uint32_t index = 0; validation->status == CBC_VALID && (index < count); ++index) {
        if (operands[index].kind != CBC_OPERAND_LOCATION) {
            continue;
        }
        uint32_t member_index = 0;
        for (EntityList const* link = validation->universe->expressions[operands[index].payload].entities;
             link != &entity_list_dummy; link = link->link, ++member_index) {
            EntityList const* member = validation->universe->expressions[link->entity].entities;
            int field = named(validation, member->entity, cbc_operand_name(CBC_OPERAND_FIELD));
            if (field != (kind == CBC_INSTR_CAS && member_index == 1)) {
                return 0;
            }
        }
    }
    if (kind == CBC_INSTR_FPOWI) {
        static char const* const widths[] = {"32", "64"};
        for (size_t index = 0; validation->status == CBC_VALID && (index < sizeof(widths) / sizeof(*widths)); index++) {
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
        return cbc_cast_type_parse(validation->universe->expressions[operands[0].payload].string, &cast.from) &&
               cbc_cast_type_parse(validation->universe->expressions[operands[1].payload].string, &cast.to) &&
               cbc_cast_supported(cast, checked) && kinds[2] == cbc_cast_bank(cast.to) &&
               kinds[3] == cbc_cast_bank(cast.from);
    }
    case CBC_BRANCH_OP: {
        static char const* const unsupported[] = {"GT",       "LE",  "UGT",  "ULE", "TESTBIT",
                                                  "TESTNBIT", "FGT", "FNGT", "FLE", "FNLE"};
        for (size_t index = 0; validation->status == CBC_VALID && (index < sizeof(unsupported) / sizeof(*unsupported));
             ++index) {
            if (named(validation, operands[0].payload, unsupported[index])) {
                return 0;
            }
        }
        uint32_t right = count - 1;
        if (kinds[right] == CBC_OPERAND_LABEL) {
            right--;
        }
        if (kinds[right - 1] != selector->source) {
            return 0;
        }
        if (kinds[right] != CBC_OPERAND_INT_IMMEDIATE) {
            return kinds[right] == selector->source;
        }
        return selector->category != CBC_SELECTOR_FLOAT_COMPARISON &&
               (selector->category != CBC_SELECTOR_REFERENCE_COMPARISON ||
                !validation->universe->expressions[operands[right].payload].inum);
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
    uint32_t index = 0;
    for (EntityList const* link = head->link; validation->status == CBC_VALID && (link != &entity_list_dummy);
         link = link->link, index++) {
        visit_operand(validation, child_location(location, link->entity), cbc_instruction_operand_kind(kind, index),
                      depth + 1, &operands[index]);
    }
    if (validation->status == CBC_VALID && !instruction_semantics(validation, kind, operands, arity)) {
        report(validation, location, CBC_INVALID_COMBINATION);
    }
    if (validation->status != CBC_VALID || !validation->labels) {
        return;
    }
    LabelScope* labels = validation->labels;
    EntityList const* link = head->link;
    for (index = 0; validation->status == CBC_VALID && (index < arity); index++, link = link->link) {
        if (operands[index].kind != CBC_OPERAND_LABEL) {
            continue;
        }
        CbcValidationLocation operand = child_location(location, link->entity);
        CbcValidationLocation label = child_location(operand, operands[index].payload);
        if (kind == CBC_INSTR_BIND) {
            for (LabelOccurrence const* binding = labels->bindings; validation->status == CBC_VALID && (binding);
                 binding = binding->next) {
                if (binding->name == operands[index].payload) {
                    report(validation, label, CBC_DUPLICATE_LABEL);
                    return;
                }
            }
        }
        LabelOccurrence* occurrence = arena_alloc(labels->arena, sizeof(*occurrence));
        *occurrence = (LabelOccurrence){operands[index].payload, label, NULL};
        if (kind == CBC_INSTR_BIND) {
            occurrence->next = labels->bindings;
            labels->bindings = occurrence;
        } else {
            *labels->reference_tail = occurrence;
            labels->reference_tail = &occurrence->next;
        }
    }
}

static void visit_generic(Validation* validation, CbcValidationLocation location, uint32_t depth) {
    if (!enter(validation, location, depth)) {
        return;
    }
    if (validation->universe->tags[location.entity] == EXPR_LIST) {
        for (EntityList const* link = validation->universe->expressions[location.entity].entities;
             link != &entity_list_dummy && validation->status == CBC_VALID; link = link->link) {
            visit_generic(validation, child_location(location, link->entity), depth + 1);
        }
    }
}

CbcValidationStatus cbc_validate_file(ExprUniverse const* universe, Entity root, CbcValidationError* error) {
    if (error) {
        *error = (CbcValidationError){CBC_VALID, ILLEGAL_ENTITY, ILLEGAL_ENTITY};
    }
    if (!universe) {
        if (error) {
            error->code = CBC_INVALID_ARGUMENT;
        }
        return CBC_INVALID_ARGUMENT;
    }
    Validation validation = {.universe = universe, .error = error};
    CbcValidationLocation location = {root, ILLEGAL_ENTITY};
    visit_record(&validation, location, CBC_ETAG_FILE, 0);
    return validation.status;
}
