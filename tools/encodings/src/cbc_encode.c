#include "cbc_encode.h"
#include "alloc.h"
#include "errors.h"
#include "expressions.h"
#include <stdint.h>
#include <string.h>

#define NAMES_DEF(v, n, ...) [v] = n,
#define PROP_NAMES_DEF(v, n, ...) [v] = "prop." n,

#define lengthof(v) sizeof(v) / sizeof(v[0])

typedef uint8_t Tag;

char const* tag_names[] = {TAGS(NAMES_DEF, PROP_NAMES_DEF, NAMES_DEF)};

struct EntityLink {
    Entity entity;
    struct EntityLink* next;
};

typedef struct EntityLink EntityLink;

static EntityList* cons_intern(CbcEncoder* encoder, EntityList* list, Entity entity) {
    return entity_cons_intern(&encoder->exprs_universe.entity_list_table, entity, list);
}

static EntityList* cons_intern0(CbcEncoder* encoder, Entity entity) {
    return cons_intern(encoder, &entity_list_dummy, entity);
}

static Entity intern_string(CbcEncoder* encoder, char const* string, uint32_t size) {
    return expr_intern_string(&encoder->exprs_universe, string, (uint32_t)size);
}
static Entity intern_inum(CbcEncoder* encoder, uint64_t inum) {
    return expr_intern_inum(&encoder->exprs_universe, inum);
}
static Entity intern_fnum(CbcEncoder* encoder, double fnum) {
    return expr_intern_fnum(&encoder->exprs_universe, fnum);
}
static Entity intern_list(CbcEncoder* encoder, EntityList* list) {
    return expr_intern_list(&encoder->exprs_universe, list);
}

static Entity new_list(CbcEncoder* encoder, Entity* entities, uint32_t count) {
    EntityList* list = &entity_list_dummy;
    for (uint32_t index = count; index > 0; index--) {
        list = cons_intern(encoder, list, entities[index - 1]);
    }
    return intern_list(encoder, list);
}

void cbc_encode_sort_entities(Entity* entities, uint32_t count) {
    int changed;
    do {
        changed = 0;
        for (uint32_t i = 1; i < count; i++) {
            if (entities[i - 1] > entities[i]) {
                Entity tmp = entities[i];
                entities[i] = entities[i - 1];
                entities[i - 1] = tmp;
                changed = 1;
            }
        }
    } while (changed);
}

#define NEW_LIST(encoder, ...)                                                                                         \
    ({                                                                                                                 \
        Entity entities[] = {__VA_ARGS__};                                                                             \
        new_list(encoder, entities, sizeof(entities) / sizeof(entities[0]));                                           \
    })

#define NEW_SORTED_LIST(encoder, ...)                                                                                  \
    ({                                                                                                                 \
        Entity entities[] = {__VA_ARGS__};                                                                             \
        uint32_t count = sizeof(entities) / sizeof(entities[0]);                                                       \
        cbc_encode_sort_entities(entities, count);                                                                     \
        new_list(encoder, entities, count);                                                                            \
    })

static Entity field(CbcEncoder* encoder, Tag tag, Entity entity) {
    return NEW_LIST(encoder, encoder->tags[tag], entity);
}

void cbc_encoder_init(CbcEncoder* encoder, Arena* arena) {
    expr_universe_init(&encoder->exprs_universe, arena);
    encoder->arena = arena;
    entity_buffer_init(&encoder->buffer, arena);
    memset(encoder->tag_counters, 0, sizeof(encoder->tag_counters));

    for (int i = 0; i < TAG_COUNT; i++) {
        encoder->tags[i] = intern_string(encoder, tag_names[i], strlen(tag_names[i]));
    }
    encoder->types_top = NULL;
    encoder->extensions_top = NULL;
    encoder->file_version = intern_inum(encoder, 0);

    encoder->main_type_name = cbc_none(encoder);
    encoder->deps = cbc_none(encoder);
    encoder->aot_deps = cbc_none(encoder);
    encoder->foreign_libs = cbc_none(encoder);
}

Entity cbc_none(CbcEncoder* encoder) {
    return encoder->tags[CBC_NONE];
}

void cbc_encode_main_type_name(CbcEncoder* encoder, char const* name) {
    encoder->main_type_name = intern_string(encoder, name, strlen(name));
}

void cbc_encode_deps(CbcEncoder* encoder, char const* name) {
    encoder->deps = intern_string(encoder, name, strlen(name));
}

void cbc_encode_aot_deps(CbcEncoder* encoder, char const* name) {
    encoder->aot_deps = intern_string(encoder, name, strlen(name));
}

void cbc_encode_foreign_libs(CbcEncoder* encoder, char const* name) {
    encoder->foreign_libs = intern_string(encoder, name, strlen(name));
}

static Entity collected_list(CbcEncoder* encoder, EntityLink* links) {
    EntityList* list = &entity_list_dummy;
    for (; links; links = links->next) {
        list = cons_intern(encoder, list, links->entity);
    }
    return intern_list(encoder, list);
}

static void collect(CbcEncoder* encoder, EntityLink** top, Entity entity) {
    EntityLink* link = arena_alloc(encoder->arena, sizeof(*link));
    *link = (EntityLink){.entity = entity, .next = *top};
    *top = link;
}

Entity cbc_encode_file(CbcEncoder* encoder) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_FILE]),
                           field(encoder, CBC_PROP_FILE_VERSION, encoder->file_version),
                           field(encoder, CBC_PROP_TYPES, collected_list(encoder, encoder->types_top)),
                           field(encoder, CBC_PROP_EXTENSIONS, collected_list(encoder, encoder->extensions_top)),
                           field(encoder, CBC_PROP_MAIN_TYPE_NAME, encoder->main_type_name),
                           field(encoder, CBC_PROP_AOT_DEPS, encoder->aot_deps),
                           field(encoder, CBC_PROP_FOREIGN_LIBS, encoder->foreign_libs),
                           field(encoder, CBC_PROP_DEPS, encoder->deps));
}

Entity cbc_encode_cons_type_def(CbcEncoder* encoder, Entity name, Entity super, Entity methods, Entity fields,
                                Entity interfaces, Entity arity, Entity enum_kind, Entity union_fields, Entity flags) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPE_DEF]),
                           field(encoder, CBC_PROP_NAME, name), field(encoder, CBC_PROP_SUPER, super),
                           field(encoder, CBC_PROP_METHODS, methods), field(encoder, CBC_PROP_FIELDS, fields),
                           field(encoder, CBC_PROP_INTERFACES, interfaces), field(encoder, CBC_PROP_ARITY, arity),
                           field(encoder, CBC_PROP_FLAGS, flags), field(encoder, CBC_PROP_ENUM_KIND, enum_kind),
                           field(encoder, CBC_PROP_UNION_FIELDS, union_fields));
}

void cbc_encode_new_type_def(CbcEncoder* encoder, Entity name, Entity super, Entity methods, Entity fields,
                             Entity interfaces, Entity arity, Entity enum_kind, Entity union_fields, Entity flags) {
    collect(encoder, &encoder->types_top,
            cbc_encode_cons_type_def(encoder, name, super, methods, fields, interfaces, arity, enum_kind, union_fields,
                                     flags));
}

Entity cbc_encode_cons_typesig(CbcEncoder* encoder, Tag type, Entity typeargs) {
    ExprUniverse* universe = &encoder->exprs_universe;
    if (universe->expressions[typeargs].entities != &entity_list_dummy) {
        return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                               field(encoder, CBC_PROP_TYPE, encoder->tags[type]),
                               field(encoder, CBC_PROP_TYPEARGS, typeargs));
    } else {
        return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                               field(encoder, CBC_PROP_TYPE, encoder->tags[type]));
    }
}

// If aot_data not present expects `None` as entity.
Entity cbc_encode_cons_method_ref(CbcEncoder* encoder, Entity refType, Entity name, Entity signature, Entity flags,
                                  Entity aot_data, Entity typevars) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_METHOD_REF]),
                           field(encoder, CBC_PROP_REF_TYPE, refType), field(encoder, CBC_PROP_NAME, name),
                           field(encoder, CBC_PROP_SIGNATURE, signature), field(encoder, CBC_PROP_FLAGS, flags),
                           field(encoder, CBC_PROP_AOT_DATA, aot_data), field(encoder, CBC_PROP_TYPEVARS, typevars), );
}

// If aot_data not present expects `None` as entity.
Entity cbc_encode_cons_field_ref_single(CbcEncoder* encoder, Entity refType, Entity name, Entity fieldType,
                                        Entity aot_data) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_FIELD_REF]),
                           field(encoder, CBC_PROP_KIND, encoder->tags[CBC_FIELD_REF_SINGLE]),
                           field(encoder, CBC_PROP_REF_TYPE, refType), field(encoder, CBC_PROP_NAME, name),
                           field(encoder, CBC_PROP_TYPE, fieldType), field(encoder, CBC_PROP_AOT_DATA, aot_data));
}

Entity cbc_encode_cons_field_ref_const_index(CbcEncoder* encoder, Entity refType, Entity idx, Entity fieldType) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_FIELD_REF]),
                           field(encoder, CBC_PROP_KIND, encoder->tags[CBC_FIELD_REF_CONST_INDEX]),
                           field(encoder, CBC_PROP_REF_TYPE, refType), field(encoder, CBC_PROP_INDEX, idx),
                           field(encoder, CBC_PROP_TYPE, fieldType));
}

Entity cbc_encode_intern_string(CbcEncoder* encoder, char const* string, uint32_t size) {
    return intern_string(encoder, string, size);
}

Entity cbc_encode_intern_inum(CbcEncoder* encoder, uint64_t value) {
    return intern_inum(encoder, value);
}

Entity cbc_encode_intern_fnum(CbcEncoder* encoder, double value) {
    return intern_fnum(encoder, value);
}

Entity cbc_encode_list(CbcEncoder* encoder, Entity const* entities, uint32_t count) {
    EntityList* list = &entity_list_dummy;
    for (uint32_t index = count; index > 0; index--) {
        list = cons_intern(encoder, list, entities[index - 1]);
    }
    return intern_list(encoder, list);
}

char const* cbc_tag_name(Tag tag) {
    return tag < TAG_COUNT ? tag_names[tag] : NULL;
}

Entity cbc_encode_tag(CbcEncoder* encoder, Tag tag) {
    if (tag >= TAG_COUNT) {
        xdie("invalid CBC tag %u", tag);
    }
    return encoder->tags[tag];
}

void cbc_encode_file_version(CbcEncoder* encoder, uint32_t version) {
    encoder->file_version = intern_inum(encoder, version);
}

static Entity cbc_encode_cons_extension(CbcEncoder* encoder, Entity extended_type, Entity methods, Entity interfaces,
                                        Entity arity, Entity constraints) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_EXTENSION]),
                           field(encoder, CBC_PROP_EXTENDED_TYPE, extended_type),
                           field(encoder, CBC_PROP_METHODS, methods), field(encoder, CBC_PROP_INTERFACES, interfaces),
                           field(encoder, CBC_PROP_ARITY, arity), field(encoder, CBC_PROP_CONSTRAINTS, constraints));
}

void cbc_encode_new_extension(CbcEncoder* encoder, Entity extended_type, Entity methods, Entity interfaces,
                              Entity arity, Entity constraints) {
    collect(encoder, &encoder->extensions_top,
            cbc_encode_cons_extension(encoder, extended_type, methods, interfaces, arity, constraints));
}

Entity cbc_encode_cons_method_def(CbcEncoder* encoder, Entity name, Entity type_name, Entity signature, Entity code,
                                  Entity flags, Entity source_full_name, Entity source_file_name, Entity linkage_name,
                                  Entity generic_parameters) {
    return NEW_SORTED_LIST(
        encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_METHOD_DEF]), field(encoder, CBC_PROP_NAME, name),
        field(encoder, CBC_PROP_TYPE_NAME, type_name), field(encoder, CBC_PROP_SIGNATURE, signature),
        field(encoder, CBC_PROP_CODE, code), field(encoder, CBC_PROP_FLAGS, flags),
        field(encoder, CBC_PROP_SOURCE_FULL_NAME, source_full_name),
        field(encoder, CBC_PROP_SOURCE_FILE_NAME, source_file_name),
        field(encoder, CBC_PROP_LINKAGE_NAME, linkage_name), field(encoder, CBC_PROP_ARITY, generic_parameters));
}

Entity cbc_encode_cons_field_def(CbcEncoder* encoder, Entity name, Entity field_type, Entity flags, Entity constant) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_FIELD_DEF]),
                           field(encoder, CBC_PROP_NAME, name), field(encoder, CBC_PROP_TYPE, field_type),
                           field(encoder, CBC_PROP_FLAGS, flags), field(encoder, CBC_PROP_VALUE, constant));
}

Entity cbc_encode_cons_method_code(CbcEncoder* encoder, Entity segment, Entity untyped_stack_slots,
                                   Entity nonvol_i_regs, Entity nonvol_f_regs, Entity max_callee_stack_args,
                                   Entity native_calls, Entity stack_allocated_types, Entity variable_size_types) {
    Entity empty = cbc_encode_list(encoder, NULL, 0);
    return cbc_encode_cons_method_code_with_metadata(encoder, segment, untyped_stack_slots, nonvol_i_regs,
                                                     nonvol_f_regs, max_callee_stack_args, native_calls,
                                                     stack_allocated_types, variable_size_types, empty, empty);
}

Entity cbc_encode_cons_method_code_with_metadata(CbcEncoder* encoder, Entity segment, Entity untyped_stack_slots,
                                                 Entity nonvol_i_regs, Entity nonvol_f_regs,
                                                 Entity max_callee_stack_args, Entity native_calls,
                                                 Entity stack_allocated_types, Entity variable_size_types,
                                                 Entity exceptions, Entity metadata) {
    return NEW_SORTED_LIST(
        encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_METHOD_CODE]),
        field(encoder, CBC_PROP_SEGMENT, segment), field(encoder, CBC_PROP_UNTYPED_STACK_SLOTS, untyped_stack_slots),
        field(encoder, CBC_PROP_NONVOL_I_REGS, nonvol_i_regs), field(encoder, CBC_PROP_NONVOL_F_REGS, nonvol_f_regs),
        field(encoder, CBC_PROP_MAX_CALLEE_STACK_ARGS, max_callee_stack_args),
        field(encoder, CBC_PROP_NATIVE_CALLS, native_calls),
        field(encoder, CBC_PROP_STACK_ALLOCATED_TYPES, stack_allocated_types),
        field(encoder, CBC_PROP_VARIABLE_SIZE_TYPES, variable_size_types),
        field(encoder, CBC_PROP_EXCEPTIONS, exceptions), field(encoder, CBC_PROP_CODE_METADATA, metadata));
}

Entity cbc_encode_cons_constant(CbcEncoder* encoder, Tag kind, uint64_t value) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_CONSTANT]),
                           field(encoder, CBC_PROP_KIND, encoder->tags[kind]),
                           field(encoder, CBC_PROP_VALUE, intern_inum(encoder, value)));
}

Entity cbc_encode_cons_named_typesig(CbcEncoder* encoder, Tag kind, Entity name, Entity typeargs) {
    ExprUniverse* universe = &encoder->exprs_universe;
    if (universe->expressions[typeargs].entities != &entity_list_dummy) {
        return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                               field(encoder, CBC_PROP_TYPE, encoder->tags[kind]), field(encoder, CBC_PROP_NAME, name),
                               field(encoder, CBC_PROP_TYPEARGS, typeargs));
    } else {
        return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                               field(encoder, CBC_PROP_TYPE, encoder->tags[kind]), field(encoder, CBC_PROP_NAME, name));
    }
}

Entity cbc_encode_cons_functional_typesig(CbcEncoder* encoder, Entity args, Entity result) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                           field(encoder, CBC_PROP_TYPE, encoder->tags[CBC_TYPE_FUNCTIONAL]),
                           field(encoder, CBC_PROP_TYPEARGS, args), field(encoder, CBC_PROP_RESULT, result));
}

Entity cbc_encode_cons_unary_typesig(CbcEncoder* encoder, Tag kind, Entity signature) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                           field(encoder, CBC_PROP_TYPE, encoder->tags[kind]),
                           field(encoder, CBC_PROP_SIGNATURE, signature));
}

Entity cbc_encode_cons_varray_typesig(CbcEncoder* encoder, Entity signature, Entity length) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                           field(encoder, CBC_PROP_TYPE, encoder->tags[CBC_TYPE_VARRAY]),
                           field(encoder, CBC_PROP_SIGNATURE, signature), field(encoder, CBC_PROP_LENGTH, length));
}

Entity cbc_encode_cons_type_variable(CbcEncoder* encoder, Tag kind, Entity id) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_TYPESIG]),
                           field(encoder, CBC_PROP_TYPE, encoder->tags[kind]), field(encoder, CBC_PROP_ID, id));
}

Entity cbc_encode_cons_field_ref_multi(CbcEncoder* encoder, Entity list) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_FIELD_REF]),
                           field(encoder, CBC_PROP_KIND, encoder->tags[CBC_FIELD_REF_MULTI]),
                           field(encoder, CBC_PROP_SUBREFS, list));
}

Entity cbc_encode_cons_field_ref_none(CbcEncoder* encoder, Entity signature) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_FIELD_REF]),
                           field(encoder, CBC_PROP_KIND, encoder->tags[CBC_FIELD_REF_NONE]),
                           field(encoder, CBC_PROP_SIGNATURE, signature));
}

static Entity aot_value(CbcEncoder* encoder, Tag kind, Tag prop, Entity value) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_AOT_DATA]),
                           field(encoder, CBC_PROP_KIND, encoder->tags[kind]), field(encoder, prop, value));
}

Entity cbc_encode_aot_direct_call(CbcEncoder* encoder, Entity linkageName) {
    return aot_value(encoder, CBC_AOT_DIRECT_CALL, CBC_PROP_LINKAGE_NAME, linkageName);
}

Entity cbc_encode_aot_virtual_call(CbcEncoder* encoder, Entity virtual_number, Entity extension_number) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_AOT_DATA]),
                           field(encoder, CBC_PROP_KIND, encoder->tags[CBC_AOT_VIRTUAL_CALL]),
                           field(encoder, CBC_PROP_VIRTUAL_NUMBER, virtual_number),
                           field(encoder, CBC_PROP_EXTENSION_NUMBER, extension_number));
}

Entity cbc_encode_aot_interface_call(CbcEncoder* encoder, Entity inum) {
    return aot_value(encoder, CBC_AOT_INTERFACE_CALL, CBC_PROP_INTERFACE_NUMBER, inum);
}

Entity cbc_encode_aot_static_field(CbcEncoder* encoder, Entity linkageName) {
    return aot_value(encoder, CBC_AOT_STATIC_FIELD, CBC_PROP_LINKAGE_NAME, linkageName);
}

Entity cbc_encode_aot_instance_field_aot(CbcEncoder* encoder, Entity ordinal) {
    return aot_value(encoder, CBC_AOT_INSTANCE_FIELD, CBC_PROP_ORDINAL, ordinal);
}

Entity cbc_encode_cons_indexed_aot_data(CbcEncoder* encoder, Entity index, Entity aot_data) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_INDEXED_AOT_DATA]),
                           field(encoder, CBC_PROP_INDEX, index), field(encoder, CBC_PROP_AOT_DATA, aot_data));
}

Entity cbc_encode_cons_string_literal(CbcEncoder* encoder, Entity string) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_STRING_LITERAL]),
                           field(encoder, CBC_PROP_VALUE, string));
}

Entity cbc_encode_cons_raw_data(CbcEncoder* encoder, uint8_t const* bytes, uint32_t count) {
    Entity string = expr_intern_string(&encoder->exprs_universe, (char const*)bytes, count);
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_RAW_DATA]),
                           field(encoder, CBC_PROP_VALUE, string));
}

Entity cbc_encode_cons_segment(CbcEncoder* encoder, Entity instructions) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_SEGMENT]),
                           field(encoder, CBC_PROP_INSTRUCTIONS, instructions));
}

Entity cbc_encode_exception_region(CbcEncoder* encoder, char const* start, char const* end, char const* target) {
    return NEW_SORTED_LIST(
        encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_EXCEPTION_REGION]),
        field(encoder, CBC_PROP_START, expr_intern_string(&encoder->exprs_universe, start, (uint32_t)strlen(start))),
        field(encoder, CBC_PROP_END, expr_intern_string(&encoder->exprs_universe, end, (uint32_t)strlen(end))),
        field(encoder, CBC_PROP_TARGET,
              expr_intern_string(&encoder->exprs_universe, target, (uint32_t)strlen(target))));
}

Entity cbc_encode_code_metadata(CbcEncoder* encoder, char const* position, Entity live_refs_mask,
                                Entity live_refs_slots, Entity live_stack_mask, Entity live_stack_slots,
                                Entity derived_pointers, Entity source_line) {
    Entity fields[8];
    uint32_t count = 0;
    fields[count++] = field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_CODE_METADATA]);
    fields[count++] = field(encoder, CBC_PROP_POSITION,
                            expr_intern_string(&encoder->exprs_universe, position, (uint32_t)strlen(position)));
    Tag properties[] = {CBC_PROP_LIVE_REFS_MASK,   CBC_PROP_LIVE_REFS_SLOTS,  CBC_PROP_LIVE_STACK_MASK,
                        CBC_PROP_LIVE_STACK_SLOTS, CBC_PROP_DERIVED_POINTERS, CBC_PROP_SOURCE_LINE};
    Entity values[] = {live_refs_mask,   live_refs_slots,  live_stack_mask,
                       live_stack_slots, derived_pointers, source_line};
    for (uint32_t index = 0; index < 6; index++) {
        if (values[index] != ILLEGAL_ENTITY) {
            fields[count++] = field(encoder, properties[index], values[index]);
        }
    }
    cbc_encode_sort_entities(fields, count);
    return cbc_encode_list(encoder, fields, count);
}

Entity cbc_encode_derived_pointer(CbcEncoder* encoder, uint32_t base, uint32_t derived) {
    return NEW_SORTED_LIST(encoder, field(encoder, CBC_PROP_ETAG, encoder->tags[CBC_ETAG_DERIVED_POINTER]),
                           field(encoder, CBC_PROP_BASE, intern_inum(encoder, base)),
                           field(encoder, CBC_PROP_DERIVED, intern_inum(encoder, derived)));
}