#include "cbc_validate.h"
#include "cbc_instruction_schema.h"
#include "cbc_labels.h"
#include "cbc_records.h"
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
    CbcLabels bindings;
    uint32_t position;
    LabelOccurrence* references;
    LabelOccurrence** reference_tail;
} LabelScope;

typedef struct {
    ExprUniverse const* universe;
    CbcVocabulary vocabulary;
    CbcValidationError* error;
    CbcValidationStatus status;
    LabelScope* labels;
} Validation;

typedef struct {
    Entity payload;
    CbcOperandKind kind;
    CbcSelector selector;
} Operand;

// Retains the first validation failure and its entity/property location.
static void report(Validation* validation, CbcValidationLocation location, CbcValidationStatus status) {
    if (validation->status != CBC_VALID) {
        return;
    }
    validation->status = status;
    if (validation->error) {
        *validation->error = (CbcValidationError){status, location.entity, location.property};
    }
}

// Checks handle bounds, recognized expression kind and nonnull string storage; not allocation provenance.
static int valid_entity(Validation const* validation, Entity entity) {
    ExprUniverse const* universe = validation->universe;
    return entity < universe->expr_count && universe->tags && universe->expressions &&
           universe->tags[entity] >= EXPR_STRING && universe->tags[entity] <= EXPR_MAP &&
           (universe->tags[entity] != EXPR_STRING || universe->expressions[entity].string);
}

// Checks depth, entity and immediate child handles, collection storage and strict map-key ordering before access.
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
    if (universe->tags[location.entity] == EXPR_LIST || universe->tags[location.entity] == EXPR_MAP) {
        EntityArray const* list = universe->expressions[location.entity].entities;
        if (!list) {
            report(validation, location, CBC_INVALID_VALUE);
            return 0;
        }
        for (uint32_t index = 0; index < list->count; index++) {
            if (!valid_entity(validation, list->items[index])) {
                location.entity = list->items[index];
                report(validation, location, CBC_INVALID_VALUE);
                return 0;
            }
        }
        if (universe->tags[location.entity] == EXPR_MAP && !expr_map_valid(universe, list->items, list->count)) {
            report(validation, location, CBC_INVALID_VALUE);
            return 0;
        }
    }
    return 1;
}

// Tests whether an entity denotes the requested prepared CBC symbol; does not report errors.
static int is_tag(Validation const* validation, Entity entity, Tag tag) {
    return cbc_vocabulary_symbol(&validation->vocabulary, entity) == tag;
}

// Preserves the containing property when attributing a failure to a child entity.
static CbcValidationLocation child_location(CbcValidationLocation parent, Entity entity) {
    return (CbcValidationLocation){entity, parent.property};
}

// Checks a structurally readable two-element list with a string name, then extracts its name and payload.
static int pair(Validation* validation, Entity entity, Entity* name, Entity* value) {
    ExprUniverse const* universe = validation->universe;
    if (!enter(validation, (CbcValidationLocation){.entity = entity, .property = ILLEGAL_ENTITY}, 0) ||
        universe->tags[entity] != EXPR_LIST) {
        return 0;
    }
    EntityArray const* list = universe->expressions[entity].entities;
    if (!(list->count == 2) || universe->tags[list->items[0]] != EXPR_STRING) {
        return 0;
    }
    *name = list->items[0];
    *value = list->items[1];
    return 1;
}

// Checks that an entity is a valid string with exactly the requested bytes.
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

// Selects the required nested record kind for a property; returns -1 when no kind is prescribed.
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

// Tests whether a flag belongs to the permitted set for this record kind.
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

// Validates field kind, optional none, scalar bounds, reserved bits, sequence members and nested record kinds.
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
        EntityArray const* list = universe->expressions[entity].entities;
        for (index = 0; validation->status == CBC_VALID && (index < list->count); ++index) {
            CbcValidationLocation child = child_location(location, list->items[index]);
            if (field->property == CBC_PROP_INSTRUCTIONS) {
                visit_instruction(validation, child, depth + 1);
            } else if (field->property == CBC_PROP_LIVE_REFS_SLOTS || field->property == CBC_PROP_LIVE_STACK_SLOTS) {
                if (universe->tags[list->items[index]] != EXPR_INT_NUMBER ||
                    universe->expressions[list->items[index]].inum > UINT16_MAX) {
                    report(validation, child, CBC_INVALID_VALUE);
                }
                for (uint32_t previous_index = 0; validation->status == CBC_VALID && (previous_index < index);
                     ++previous_index) {
                    if (list->items[previous_index] == list->items[index]) {
                        report(validation, child, CBC_INVALID_COMBINATION);
                        break;
                    }
                }
                enter(validation, child, depth + 1);
            } else if (field->property == CBC_PROP_FLAGS) {
                int found = 0;
                for (Tag flag = CBC_FLAG_PUBLIC; validation->status == CBC_VALID && (flag <= CBC_FLAG_VOLATILE);
                     flag++) {
                    found |= flag_allowed(record->etag, flag) && is_tag(validation, list->items[index], flag);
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

// Looks up a property in an already structurally validated record; missing properties remain ILLEGAL_ENTITY.
static Entity metadata_field(Validation const* validation, Entity record, Tag property) {
    return cbc_record_property(&validation->vocabulary, record, property);
}

// Tests flag membership in an already validated record; does not validate the flag list itself.
static int record_has_flag(Validation const* validation, Entity record, Tag flag) {
    Entity flags = metadata_field(validation, record, CBC_PROP_FLAGS);
    if (flags == ILLEGAL_ENTITY) {
        return 0;
    }
    EntityArray const* flags_array = validation->universe->expressions[flags].entities;
    for (uint32_t index = 0; index < flags_array->count; ++index) {
        if (is_tag(validation, flags_array->items[index], flag)) {
            return 1;
        }
    }
    return 0;
}

// Rejects conflicting visibility flags and multiple mutually exclusive method ABI flags.
static void validate_record_flags(Validation* validation, CbcValidationLocation location, Tag tag) {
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
}

// Checks AOT presence/kind and method type-variable flags agree with the reference convention.
static void validate_reference_metadata(Validation* validation, CbcValidationLocation location, Tag tag) {
    Entity record = location.entity;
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
        if (typevars != ILLEGAL_ENTITY && validation->universe->expressions[typevars].entities->count != 0 &&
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

// Validates record flag combinations before reference-specific consistency checks.
static void verify_record_metadata(Validation* validation, CbcValidationLocation location, Tag tag) {
    validate_record_flags(validation, location, tag);
    if (validation->status != CBC_VALID) {
        return;
    }
    validate_reference_metadata(validation, location, tag);
}

// Requires a bound method-local label and returns its logical position; reports unbound labels.
static uint64_t label_position(Validation* validation, CbcLabels const* labels, Entity name,
                               CbcValidationLocation location) {
    CbcLabelEntry const* found = cbc_labels_find(labels, name);
    if (found) {
        return found->position;
    }
    location.entity = name;
    report(validation, location, CBC_UNBOUND_LABEL);
    return UINT64_MAX;
}

// Tests numeric membership in an already validated slot list; missing lists contain no numbers.
static int contains_number(Validation const* validation, Entity list, uint64_t number) {
    if (list == ILLEGAL_ENTITY) {
        return 0;
    }
    EntityArray const* elements = validation->universe->expressions[list].entities;
    for (uint32_t index = 0; index < elements->count; ++index) {
        if (validation->universe->expressions[elements->items[index]].inum == number) {
            return 1;
        }
    }
    return 0;
}

typedef struct {
    CbcLabels const* labels;
    uint64_t slots;
    EntityArray const* entries;
    unsigned char* seen_positions;
} MethodMetadata;

// Borrows validated metadata and label indexes, reads slot limits and allocates the position bytemap.
static MethodMetadata prepare_method_metadata(Validation* validation, Entity code, Arena* arena) {
    Entity maps = metadata_field(validation, code, CBC_PROP_CODE_METADATA);
    EntityArray const* entries = validation->universe->expressions[maps].entities;
    LabelScope const* scope = validation->labels;
    return (MethodMetadata){
        .labels = &scope->bindings,
        .slots = validation->universe->expressions[metadata_field(validation, code, CBC_PROP_UNTYPED_STACK_SLOTS)].inum,
        .entries = entries,
        .seen_positions = entries->count ? arena_zalloc(arena, (size_t)scope->position + 1) : NULL};
}

// Checks bound endpoints/handlers, ordered bounds, handler/start restrictions and crossing-region compatibility.
static void validate_exception_regions(Validation* validation, CbcValidationLocation location,
                                       CbcLabels const* labels) {
    ExprUniverse const* universe = validation->universe;
    Entity exceptions = metadata_field(validation, location.entity, CBC_PROP_EXCEPTIONS);
    CbcValidationLocation exception_list = child_location(location, exceptions);
    EntityArray const* exceptions_array = universe->expressions[exceptions].entities;
    for (uint32_t exception_index = 0; validation->status == CBC_VALID && (exception_index < exceptions_array->count);
         ++exception_index) {
        CbcValidationLocation entry = child_location(exception_list, exceptions_array->items[exception_index]);
        Entity start = metadata_field(validation, exceptions_array->items[exception_index], CBC_PROP_START);
        Entity end = metadata_field(validation, exceptions_array->items[exception_index], CBC_PROP_END);
        Entity target = metadata_field(validation, exceptions_array->items[exception_index], CBC_PROP_TARGET);
        uint64_t first = label_position(validation, labels, start, entry);
        uint64_t last = label_position(validation, labels, end, entry);
        uint64_t handler = label_position(validation, labels, target, entry);
        if (first == UINT64_MAX || last == UINT64_MAX || handler == UINT64_MAX) {
            continue;
        }
        if (first > last || (first != last && first == handler)) {
            report(validation, entry, CBC_INVALID_COMBINATION);
        }

        for (uint32_t previous_index = 0; validation->status == CBC_VALID && (previous_index < exception_index);
             ++previous_index) {
            Entity prior = exceptions_array->items[previous_index];
            uint64_t prior_start =
                label_position(validation, labels, metadata_field(validation, prior, CBC_PROP_START), entry);
            uint64_t prior_end =
                label_position(validation, labels, metadata_field(validation, prior, CBC_PROP_END), entry);
            uint64_t prior_target =
                label_position(validation, labels, metadata_field(validation, prior, CBC_PROP_TARGET), entry);
            if (prior_start == UINT64_MAX || prior_end == UINT64_MAX || prior_target == UINT64_MAX) {
                continue;
            }
            if (handler != prior_target && first < prior_end && last > prior_start &&
                !(prior_start <= first && last <= prior_end) && !(first <= prior_start && prior_end <= last)) {
                report(validation, entry, CBC_INVALID_COMBINATION);
            }
        }
    }
}

// Requires a bound position and rejects repeated logical positions, including terminal-label aliases.
static void validate_metadata_position(Validation* validation, CbcValidationLocation entry,
                                       MethodMetadata const* metadata) {
    Entity name = metadata_field(validation, entry.entity, CBC_PROP_POSITION);
    uint64_t position = label_position(validation, metadata->labels, name, entry);
    if (position == UINT64_MAX) {
        return;
    }
    if (metadata->seen_positions[position]) {
        report(validation, entry, CBC_INVALID_COMBINATION);
        return;
    }
    metadata->seen_positions[position] = 1;
}

// Checks live-reference and live-stack slot indices against the enclosing method slot count.
static void validate_metadata_slots(Validation* validation, CbcValidationLocation entry, uint64_t slots) {
    ExprUniverse const* universe = validation->universe;
    Tag slot_fields[] = {CBC_PROP_LIVE_REFS_SLOTS, CBC_PROP_LIVE_STACK_SLOTS};
    for (size_t field = 0; validation->status == CBC_VALID && (field < 2); field++) {
        Entity resources = metadata_field(validation, entry.entity, slot_fields[field]);
        if (resources == ILLEGAL_ENTITY) {
            continue;
        }
        EntityArray const* resources_array = universe->expressions[resources].entities;
        for (uint32_t resource_index = 0; validation->status == CBC_VALID && (resource_index < resources_array->count);
             ++resource_index) {
            if (universe->expressions[resources_array->items[resource_index]].inum >= slots) {
                report(validation, child_location(entry, resources_array->items[resource_index]), CBC_INVALID_VALUE);
            }
        }
    }
}

// Checks resource bounds, distinct base/derived values, root membership and unique derived resources.
static void validate_derived_pointers(Validation* validation, CbcValidationLocation entry, uint64_t slots) {
    ExprUniverse const* universe = validation->universe;
    Entity mask_value = metadata_field(validation, entry.entity, CBC_PROP_LIVE_REFS_MASK);
    uint64_t mask = mask_value == ILLEGAL_ENTITY ? 0 : universe->expressions[mask_value].inum;
    Entity resources = metadata_field(validation, entry.entity, CBC_PROP_LIVE_REFS_SLOTS);
    Entity pairs = metadata_field(validation, entry.entity, CBC_PROP_DERIVED_POINTERS);
    if (pairs == ILLEGAL_ENTITY) {
        return;
    }
    EntityArray const* pairs_array = universe->expressions[pairs].entities;
    for (uint32_t pair_index = 0; validation->status == CBC_VALID && (pair_index < pairs_array->count); ++pair_index) {
        CbcValidationLocation pair_location = child_location(entry, pairs_array->items[pair_index]);
        uint64_t base =
            universe->expressions[metadata_field(validation, pairs_array->items[pair_index], CBC_PROP_BASE)].inum;
        uint64_t derived =
            universe->expressions[metadata_field(validation, pairs_array->items[pair_index], CBC_PROP_DERIVED)].inum;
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

        for (uint32_t previous_index = 0; validation->status == CBC_VALID && (previous_index < pair_index);
             ++previous_index) {
            Entity prior = metadata_field(validation, pairs_array->items[previous_index], CBC_PROP_DERIVED);
            if (universe->expressions[prior].inum == derived) {
                report(validation, pair_location, CBC_INVALID_COMBINATION);
            }
        }
    }
}

// Validates position, slots and derived pointers in that order, retaining the earliest entry failure.
static void validate_metadata_entry(Validation* validation, CbcValidationLocation entry,
                                    MethodMetadata const* metadata) {
    validate_metadata_position(validation, entry, metadata);
    if (validation->status != CBC_VALID) {
        return;
    }
    validate_metadata_slots(validation, entry, metadata->slots);
    if (validation->status != CBC_VALID) {
        return;
    }
    validate_derived_pointers(validation, entry, metadata->slots);
}

// Prepares method metadata, validates exception regions, then validates metadata entries in source order.
static void verify_method_metadata(Validation* validation, CbcValidationLocation location, Arena* arena) {
    MethodMetadata metadata = prepare_method_metadata(validation, location.entity, arena);
    validate_exception_regions(validation, location, metadata.labels);
    for (uint32_t index = 0; validation->status == CBC_VALID && index < metadata.entries->count; index++) {
        validate_metadata_entry(validation, child_location(location, metadata.entries->items[index]), &metadata);
    }
}

// Checks record structure, expected etag and schema discriminator before typed property access.
static CbcRecordSchema const* prepare_record(Validation* validation, CbcValidationLocation location, int expected,
                                             uint32_t depth) {
    if (!enter(validation, location, depth)) {
        return NULL;
    }
    if (validation->universe->tags[location.entity] != EXPR_MAP) {
        report(validation, location, CBC_INVALID_RECORD);
        return NULL;
    }
    Entity etag = cbc_record_property(&validation->vocabulary, location.entity, CBC_PROP_ETAG);
    if (etag == ILLEGAL_ENTITY || (expected >= 0 && !is_tag(validation, etag, (Tag)expected))) {
        report(validation, location, CBC_INVALID_RECORD);
        return NULL;
    }
    CbcRecordSchema const* schema = cbc_record_schema(&validation->vocabulary, location.entity);
    if (!schema) {
        report(validation, location, CBC_INVALID_RECORD);
    }
    return schema;
}

// Checks required fields in schema order, including the nonfunctional typesig type-argument exception.
static void validate_required_properties(Validation* validation, CbcValidationLocation location,
                                         CbcRecordSchema const* schema) {
    for (size_t field = 0; validation->status == CBC_VALID && (field < schema->field_count); field++) {
        int found = cbc_record_property(&validation->vocabulary, location.entity, schema->fields[field].property) !=
                    ILLEGAL_ENTITY;
        int optional_args = schema->etag == CBC_ETAG_TYPESIG && schema->fields[field].property == CBC_PROP_TYPEARGS &&
                            schema->discriminator_value != CBC_TYPE_FUNCTIONAL;
        if (!found && !optional_args && !schema->fields[field].optional) {
            CbcValidationLocation missing = location;
            missing.property = validation->vocabulary.tags[schema->fields[field].property];
            report(validation, missing, CBC_MISSING_PROPERTY);
        }
    }
}

// Rejects unknown properties and recursively validates present fields in sorted map-key order.
static void validate_record_properties(Validation* validation, CbcValidationLocation location,
                                       CbcRecordSchema const* schema, uint32_t depth) {
    EntityArray const* list = cbc_record_entries(&validation->vocabulary, location.entity);
    size_t count = list->count / 2;
    for (size_t index = 0; validation->status == CBC_VALID && (index < count); index++) {
        Entity property = list->items[index * 2];
        unsigned tag = cbc_vocabulary_symbol(&validation->vocabulary, property);
        if (tag == CBC_PROP_ETAG) {
            continue;
        }
        CbcValidationLocation child = child_location(location, list->items[index * 2 + 1]);
        child.property = property;
        CbcFieldSchema const* field = cbc_record_field(schema, tag);
        if (!field) {
            report(validation, child, CBC_UNKNOWN_PROPERTY);
            continue;
        }
        visit_field(validation, child, schema, field, depth + 1);
    }
}

// Traverses already validated instructions to collect logical bindings/references and sort the label index.
static void prepare_segment_labels(Validation* validation, CbcValidationLocation location) {
    LabelScope* scope = validation->labels;
    Entity instructions = metadata_field(validation, location.entity, CBC_PROP_INSTRUCTIONS);
    EntityArray const* list = validation->universe->expressions[instructions].entities;
    scope->bindings.entries = arena_alloc(scope->arena, (size_t)list->count * sizeof(CbcLabelEntry));
    for (uint32_t index = 0; index < list->count; index++) {
        EntityArray const* instruction = validation->universe->expressions[list->items[index]].entities;
        CbcInstruction kind = cbc_vocabulary_instruction(&validation->vocabulary, instruction->items[0]);
        for (uint32_t operand_index = 1; operand_index < instruction->count; operand_index++) {
            Entity operand_entity = instruction->items[operand_index];
            EntityArray const* operand = validation->universe->expressions[operand_entity].entities;
            if (cbc_vocabulary_operand(&validation->vocabulary, operand->items[0]) != CBC_OPERAND_LABEL) {
                continue;
            }
            Entity name = operand->items[1];
            if (kind == CBC_INSTR_BIND) {
                scope->bindings.entries[scope->bindings.count++] = (CbcLabelEntry){name, scope->position};
            } else {
                LabelOccurrence* reference = arena_alloc(scope->arena, sizeof(*reference));
                CbcValidationLocation label = child_location(location, name);
                label.property = validation->vocabulary.tags[CBC_PROP_INSTRUCTIONS];
                *reference = (LabelOccurrence){name, label, NULL};
                *scope->reference_tail = reference;
                scope->reference_tail = &reference->next;
            }
        }
        scope->position += kind != CBC_INSTR_BIND;
    }
    cbc_labels_sort(&scope->bindings);
}

// Rejects duplicate bindings, then checks references resolve within the current method/segment scope.
static void validate_segment_labels(Validation* validation, CbcValidationLocation location) {
    LabelScope* scope = validation->labels;
    Entity duplicate = cbc_labels_find_duplicate(&scope->bindings);
    if (duplicate != ILLEGAL_ENTITY) {
        report(validation, child_location(location, duplicate), CBC_DUPLICATE_LABEL);
    }
    for (LabelOccurrence const* reference = scope->references; validation->status == CBC_VALID && reference;
         reference = reference->next) {
        if (!cbc_labels_find(&scope->bindings, reference->name)) {
            report(validation, reference->location, CBC_UNBOUND_LABEL);
        }
    }
}

// Validates fields before label preparation/resolution and record/method metadata consistency.
static void validate_record_contents(Validation* validation, CbcValidationLocation location,
                                     CbcRecordSchema const* schema, uint32_t depth, Arena* arena) {
    validate_record_properties(validation, location, schema, depth);
    if (validation->status != CBC_VALID) {
        return;
    }
    if (schema->etag == CBC_ETAG_SEGMENT) {
        prepare_segment_labels(validation, location);
        validate_segment_labels(validation, location);
    }
    if (validation->status != CBC_VALID) {
        return;
    }
    verify_record_metadata(validation, location, schema->etag);
    if (schema->etag == CBC_ETAG_METHOD_CODE && validation->status == CBC_VALID) {
        verify_method_metadata(validation, location, arena);
    }
}

// Validates a record within its expected kind/depth and owns temporary method-local label scope storage.
static void visit_record(Validation* validation, CbcValidationLocation location, int expected, uint32_t depth) {
    CbcRecordSchema const* schema = prepare_record(validation, location, expected, depth);
    if (!schema) {
        return;
    }
    validate_required_properties(validation, location, schema);
    if (validation->status != CBC_VALID) {
        return;
    }
    Arena arena = ARENA_INITIALIZER;
    LabelScope labels = {.arena = &arena};
    labels.reference_tail = &labels.references;
    LabelScope* previous_labels = validation->labels;
    if (schema->etag == CBC_ETAG_METHOD_CODE || (schema->etag == CBC_ETAG_SEGMENT && !previous_labels)) {
        validation->labels = &labels;
    }
    validate_record_contents(validation, location, schema, depth, &arena);
    validation->labels = previous_labels;
    arena_free(&arena);
}

// Classifies an operand name through the prepared vocabulary; unknown names return CBC_OPERAND_COUNT.
static CbcOperandKind operand_kind(Validation const* validation, Entity name) {
    return cbc_vocabulary_operand(&validation->vocabulary, name);
}

// Checks named-pair shape, allowed operand alternatives, payload type/range, selectors and group members.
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
        size_t count = (value->entities)->count;
        if (count < schema->minimum_count || count > schema->maximum_count) {
            report(validation, child, CBC_INVALID_ARITY);
        }
        size_t index = 0;
        EntityArray const* members = value->entities;
        for (index = 0; validation->status == CBC_VALID && (index < members->count); ++index) {
            CbcValidationLocation member = child_location(child, members->items[index]);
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

// Checks operand-bank/selector agreement, supported casts/branches, location restrictions and FPOWI widths.
static int instruction_semantics(Validation* validation, CbcInstruction kind, Operand const* operands, uint32_t count) {
    if (!count) {
        return 1;
    }
    for (uint32_t index = 0; validation->status == CBC_VALID && (index < count); ++index) {
        if (operands[index].kind != CBC_OPERAND_LOCATION) {
            continue;
        }
        uint32_t member_index = 0;
        EntityArray const* members_array = validation->universe->expressions[operands[index].payload].entities;
        for (member_index = 0; member_index < members_array->count; ++member_index) {
            EntityArray const* member = validation->universe->expressions[members_array->items[member_index]].entities;
            int field = named(validation, member->items[0], cbc_operand_name(CBC_OPERAND_FIELD));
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

// Checks instruction list structure, known name and exact arity before operand access.
static CbcInstruction prepare_instruction(Validation* validation, CbcValidationLocation location, uint32_t depth) {
    if (!enter(validation, location, depth)) {
        return CBC_INSTR_COUNT;
    }
    ExprUniverse const* universe = validation->universe;
    if (universe->tags[location.entity] != EXPR_LIST) {
        report(validation, location, CBC_INVALID_INSTRUCTION);
        return CBC_INSTR_COUNT;
    }
    EntityArray const* head = universe->expressions[location.entity].entities;
    CbcInstruction kind =
        cbc_vocabulary_instruction(&validation->vocabulary, head->count ? head->items[0] : ILLEGAL_ENTITY);
    if (kind == CBC_INSTR_COUNT) {
        report(validation, location, CBC_INVALID_INSTRUCTION);
        return CBC_INSTR_COUNT;
    }
    uint32_t arity = cbc_instruction_arity(kind);
    if (head->count != arity + 1) {
        report(validation, location, CBC_INVALID_ARITY);
        return CBC_INSTR_COUNT;
    }
    return kind;
}

// Validates each operand against the instruction schema in operand order.
static void validate_instruction_operands(Validation* validation, CbcValidationLocation location, CbcInstruction kind,
                                          uint32_t depth, Operand* operands) {
    EntityArray const* head = validation->universe->expressions[location.entity].entities;
    uint32_t arity = cbc_instruction_arity(kind);
    for (uint32_t index = 0; validation->status == CBC_VALID && index < arity; index++) {
        visit_operand(validation, child_location(location, head->items[index + 1]),
                      cbc_instruction_operand_kind(kind, index), depth + 1, &operands[index]);
    }
}

// Validates instruction structure, operands and cross-operand semantic combinations in sequence.
static void visit_instruction(Validation* validation, CbcValidationLocation location, uint32_t depth) {
    CbcInstruction kind = prepare_instruction(validation, location, depth);
    if (validation->status != CBC_VALID) {
        return;
    }
    Operand operands[CBC_MAX_INSTRUCTION_OPERANDS] = {0};
    validate_instruction_operands(validation, location, kind, depth, operands);
    if (validation->status != CBC_VALID) {
        return;
    }
    if (!instruction_semantics(validation, kind, operands, cbc_instruction_arity(kind))) {
        report(validation, location, CBC_INVALID_COMBINATION);
        return;
    }
}

// Recursively checks generic expression structure and depth without imposing a CBC record schema.
static void visit_generic(Validation* validation, CbcValidationLocation location, uint32_t depth) {
    if (!enter(validation, location, depth)) {
        return;
    }
    if (validation->universe->tags[location.entity] == EXPR_LIST ||
        validation->universe->tags[location.entity] == EXPR_MAP) {
        EntityArray const* list = validation->universe->expressions[location.entity].entities;
        for (uint32_t index = 0; index < list->count && validation->status == CBC_VALID; ++index) {
            visit_generic(validation, child_location(location, list->items[index]), depth + 1);
        }
    }
}

// Validates a whole CBC file with prepared vocabulary and a reset optional first-error diagnostic.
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
    Arena arena = ARENA_INITIALIZER;
    Validation validation = {.universe = universe, .error = error};
    cbc_vocabulary_init(&validation.vocabulary, universe, &arena);
    CbcValidationLocation location = {root, ILLEGAL_ENTITY};
    visit_record(&validation, location, CBC_ETAG_FILE, 0);
    arena_free(&arena);
    return validation.status;
}
