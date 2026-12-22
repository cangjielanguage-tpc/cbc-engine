#ifndef CBC_ENCODE_H
#define CBC_ENCODE_H

#include "alloc.h"
#include "expressions.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TAGS(ETAG, PROP, X)                                                                                            \
    ETAG(CBC_ETAG_TYPE_DEF, "type.def")                                                                                \
    ETAG(CBC_ETAG_FIELD_DEF, "field.def")                                                                              \
    ETAG(CBC_ETAG_METHOD_DEF, "method.def")                                                                            \
    ETAG(CBC_ETAG_EXTENSION, "extension")                                                                              \
    ETAG(CBC_ETAG_METHOD_REF, "method.ref")                                                                            \
    ETAG(CBC_ETAG_FIELD_REF, "field.ref")                                                                              \
    ETAG(CBC_ETAG_TYPESIG, "type.sig")                                                                                 \
    ETAG(CBC_ETAG_FILE, "cbc.file")                                                                                    \
    ETAG(CBC_ETAG_METHOD_CODE, "method.code")                                                                          \
    ETAG(CBC_ETAG_CONSTANT, "constant")                                                                                \
    ETAG(CBC_ETAG_AOT_DATA, "aot.data")                                                                                \
    ETAG(CBC_ETAG_INDEXED_AOT_DATA, "indexed.aot.data")                                                                \
    ETAG(CBC_ETAG_STRING_LITERAL, "string.literal")                                                                    \
    ETAG(CBC_ETAG_RAW_DATA, "raw.data")                                                                                \
    ETAG(CBC_ETAG_SEGMENT, "segment")                                                                                  \
    ETAG(CBC_ETAG_EXCEPTION_REGION, "exception.region")                                                                \
    ETAG(CBC_ETAG_CODE_METADATA, "code.metadata")                                                                      \
    ETAG(CBC_ETAG_DERIVED_POINTER, "derived.pointer")                                                                  \
    PROP(CBC_PROP_ETAG, "etag")                                                                                        \
    PROP(CBC_PROP_FILE_VERSION, "file.version")                                                                        \
    PROP(CBC_PROP_MAIN_TYPE_NAME, "main.type")                                                                         \
    PROP(CBC_PROP_DEPS, "deps")                                                                                        \
    PROP(CBC_PROP_AOT_DEPS, "aot.deps")                                                                                \
    PROP(CBC_PROP_FOREIGN_LIBS, "foreign.libs")                                                                        \
    PROP(CBC_PROP_NAME, "name")                                                                                        \
    PROP(CBC_PROP_SUPER, "super")                                                                                      \
    PROP(CBC_PROP_FLAGS, "flags")                                                                                      \
    PROP(CBC_PROP_TYPEVARS, "typevars")                                                                                \
    PROP(CBC_PROP_FIELDS, "fields")                                                                                    \
    PROP(CBC_PROP_METHODS, "methods")                                                                                  \
    PROP(CBC_PROP_INTERFACES, "interfaces")                                                                            \
    PROP(CBC_PROP_CONSTRAINTS, "constraints")                                                                          \
    PROP(CBC_PROP_ENUM_KIND, "enum.kind")                                                                              \
    PROP(CBC_PROP_UNION_FIELDS, "union.fields")                                                                        \
    PROP(CBC_PROP_REF_TYPE, "ref.type")                                                                                \
    PROP(CBC_PROP_TYPE_NAME, "type.name")                                                                              \
    PROP(CBC_PROP_SIGNATURE, "signature")                                                                              \
    PROP(CBC_PROP_CODE, "code")                                                                                        \
    PROP(CBC_PROP_SOURCE_FULL_NAME, "source.full.name")                                                                \
    PROP(CBC_PROP_SOURCE_FILE_NAME, "source.file.name")                                                                \
    PROP(CBC_PROP_LINKAGE_NAME, "linkage.name")                                                                        \
    PROP(CBC_PROP_TYPE, "type")                                                                                        \
    PROP(CBC_PROP_TYPEARGS, "type.args")                                                                               \
    PROP(CBC_PROP_ARITY, "arity")                                                                                      \
    PROP(CBC_PROP_VALUE, "value")                                                                                      \
    PROP(CBC_PROP_TYPES, "types")                                                                                      \
    PROP(CBC_PROP_EXTENSIONS, "extensions")                                                                            \
    PROP(CBC_PROP_EXTENDED_TYPE, "extended.type")                                                                      \
    PROP(CBC_PROP_KIND, "kind")                                                                                        \
    PROP(CBC_PROP_RESULT, "result")                                                                                    \
    PROP(CBC_PROP_LENGTH, "length")                                                                                    \
    PROP(CBC_PROP_ID, "id")                                                                                            \
    PROP(CBC_PROP_INDEX, "index")                                                                                      \
    PROP(CBC_PROP_SUBREFS, "subrefs")                                                                                  \
    PROP(CBC_PROP_AOT_DATA, "aot.data")                                                                                \
    PROP(CBC_PROP_VIRTUAL_NUMBER, "virtual.number")                                                                    \
    PROP(CBC_PROP_EXTENSION_NUMBER, "extension.number")                                                                \
    PROP(CBC_PROP_INTERFACE_NUMBER, "interface.number")                                                                \
    PROP(CBC_PROP_ORDINAL, "ordinal")                                                                                  \
    PROP(CBC_PROP_SEGMENT, "segment")                                                                                  \
    PROP(CBC_PROP_INSTRUCTIONS, "instructions")                                                                        \
    PROP(CBC_PROP_UNTYPED_STACK_SLOTS, "untyped.stack.slots")                                                          \
    PROP(CBC_PROP_NONVOL_I_REGS, "nonvol.i.regs")                                                                      \
    PROP(CBC_PROP_NONVOL_F_REGS, "nonvol.f.regs")                                                                      \
    PROP(CBC_PROP_MAX_CALLEE_STACK_ARGS, "max.callee.stack.args")                                                      \
    PROP(CBC_PROP_NATIVE_CALLS, "native.calls")                                                                        \
    PROP(CBC_PROP_STACK_ALLOCATED_TYPES, "stack.allocated.types")                                                      \
    PROP(CBC_PROP_VARIABLE_SIZE_TYPES, "variable.size.types")                                                          \
    PROP(CBC_PROP_EXCEPTIONS, "exceptions")                                                                            \
    PROP(CBC_PROP_CODE_METADATA, "code.metadata")                                                                      \
    PROP(CBC_PROP_START, "start")                                                                                      \
    PROP(CBC_PROP_END, "end")                                                                                          \
    PROP(CBC_PROP_TARGET, "target")                                                                                    \
    PROP(CBC_PROP_POSITION, "position")                                                                                \
    PROP(CBC_PROP_LIVE_REFS_MASK, "live.refs.mask")                                                                    \
    PROP(CBC_PROP_LIVE_REFS_SLOTS, "live.refs.slots")                                                                  \
    PROP(CBC_PROP_LIVE_STACK_MASK, "live.stack.mask")                                                                  \
    PROP(CBC_PROP_LIVE_STACK_SLOTS, "live.stack.slots")                                                                \
    PROP(CBC_PROP_DERIVED_POINTERS, "derived.pointers")                                                                \
    PROP(CBC_PROP_BASE, "base")                                                                                        \
    PROP(CBC_PROP_DERIVED, "derived")                                                                                  \
    PROP(CBC_PROP_SOURCE_LINE, "source.line")                                                                          \
    X(CBC_NONE, "none")                                                                                                \
    X(CBC_ATTACHMENT, "attachment")                                                                                    \
    X(CBC_FLAG_PUBLIC, "PUBLIC")                                                                                       \
    X(CBC_FLAG_PRIVATE, "PRIVATE")                                                                                     \
    X(CBC_FLAG_PROTECTED, "PROTECTED")                                                                                 \
    X(CBC_FLAG_FINAL, "FINAL")                                                                                         \
    X(CBC_FLAG_ABSTRACT, "ABSTRACT")                                                                                   \
    X(CBC_FLAG_SEALED, "SEALED")                                                                                       \
    X(CBC_FLAG_INTERFACE, "INTERFACE")                                                                                 \
    X(CBC_FLAG_LAMBDA, "LAMBDA")                                                                                       \
    X(CBC_FLAG_RECORD, "RECORD")                                                                                       \
    X(CBC_FLAG_CJN_AOT, "CJN_AOT")                                                                                     \
    X(CBC_FLAG_PATCH, "PATCH")                                                                                         \
    X(CBC_FLAG_ENUM, "ENUM")                                                                                           \
    X(CBC_FLAG_SRET, "SRET")                                                                                           \
    X(CBC_FLAG_VIRTUAL, "VIRTUAL")                                                                                     \
    X(CBC_FLAG_PKG_INIT, "PKG_INIT")                                                                                   \
    X(CBC_FLAG_LIT_INIT, "LIT_INIT")                                                                                   \
    X(CBC_FLAG_HAS_OUTER_TI, "HAS_OUTER_TI")                                                                           \
    X(CBC_FLAG_STATIC, "STATIC")                                                                                       \
    X(CBC_FLAG_HAS_THIS_TI, "HAS_THIS_TI")                                                                             \
    X(CBC_FLAG_MUT, "MUT")                                                                                             \
    X(CBC_FLAG_REC_RECEIVER, "REC_RECEIVER")                                                                           \
    X(CBC_FLAG_REF_RECEIVER, "REF_RECEIVER")                                                                           \
    X(CBC_FLAG_FPRIM_RECEIVER, "FPRIM_RECEIVER")                                                                       \
    X(CBC_FLAG_FOREIGN, "FOREIGN")                                                                                     \
    X(CBC_FLAG_PRIM_RECEIVER, "PRIM_RECEIVER")                                                                         \
    X(CBC_FLAG_HAS_FTVARS, "HAS_FTVARS")                                                                               \
    X(CBC_FLAG_VOLATILE, "VOLATILE")                                                                                   \
    X(CBC_FLAGS_TYPE, "flags.type")                                                                                    \
    X(CBC_FLAGS_METHOD, "flags.method")                                                                                \
    X(CBC_FLAGS_METHOD_REF, "flags.method.ref")                                                                        \
    X(CBC_FLAGS_FIELD, "flags.field")                                                                                  \
    X(CBC_ENUM_NOT_ENUM, "enum.none")                                                                                  \
    X(CBC_ENUM_UNION, "enum.union")                                                                                    \
    X(CBC_ENUM_OPTION0, "enum.option0")                                                                                \
    X(CBC_ENUM_OPTION1, "enum.option1")                                                                                \
    X(CBC_ENUM_PRIMITIVE, "enum.primitive")                                                                            \
    X(CBC_TYPE_NAMED, "type.named")                                                                                    \
    X(CBC_TYPE_AOT_NAMED, "type.aot.named")                                                                            \
    X(CBC_TYPE_RECORD, "type.record")                                                                                  \
    X(CBC_TYPE_AOT_RECORD, "type.aot.record")                                                                          \
    X(CBC_TYPE_NULLABLE, "type.nullable")                                                                              \
    X(CBC_TYPE_OPTION, "type.option")                                                                                  \
    X(CBC_TYPE_PRIMITIVE_ENUM, "type.primitive.enum")                                                                  \
    X(CBC_TYPE_UNION_ENUM, "type.union.enum")                                                                          \
    X(CBC_TYPE_ARRAY, "type.array")                                                                                    \
    X(CBC_TYPE_TUPLE, "type.tuple")                                                                                    \
    X(CBC_TYPE_PACKED_TUPLE, "type.packed.tuple")                                                                      \
    X(CBC_TYPE_FUNCTIONAL, "type.functional")                                                                          \
    X(CBC_TYPE_VARRAY, "type.varray")                                                                                  \
    X(CBC_TYPE_CPOINTER, "type.cpointer")                                                                              \
    X(CBC_TYPE_BOX, "type.box")                                                                                        \
    X(CBC_TYPE_FST, "type.fst")                                                                                        \
    X(CBC_TYPE_FUNC_VARIABLE, "type.func.variable")                                                                    \
    X(CBC_TYPE_CLASS_VARIABLE, "type.class.variable")                                                                  \
    X(CBC_FIELD_REF_SINGLE, "field.ref.single")                                                                        \
    X(CBC_FIELD_REF_CONST_INDEX, "field.ref.const.index")                                                              \
    X(CBC_FIELD_REF_MULTI, "field.ref.multi")                                                                          \
    X(CBC_FIELD_REF_NONE, "field.ref.none")                                                                            \
    X(CBC_CONST_SIGNED, "constant.signed")                                                                             \
    X(CBC_CONST_UNSIGNED, "constant.unsigned")                                                                         \
    X(CBC_AOT_DIRECT_CALL, "aot.direct.call")                                                                          \
    X(CBC_AOT_VIRTUAL_CALL, "aot.virtual.call")                                                                        \
    X(CBC_AOT_INTERFACE_CALL, "aot.interface.call")                                                                    \
    X(CBC_AOT_STATIC_FIELD, "aot.static.field")                                                                        \
    X(CBC_AOT_INSTANCE_FIELD, "aot.instance.field")                                                                    \
    X(CBC_TYPE_NIL, "TYPE_NIL")                                                                                        \
    X(CBC_TYPE_VOID, "TYPE_VOID")                                                                                      \
    X(CBC_TYPE_UNIT, "TYPE_UNIT")                                                                                      \
    X(CBC_TYPE_NOTHING, "TYPE_NOTHING")                                                                                \
    X(CBC_TYPE_BOOLEAN, "TYPE_BOOLEAN")                                                                                \
    X(CBC_TYPE_I8, "TYPE_I8")                                                                                          \
    X(CBC_TYPE_U8, "TYPE_U8")                                                                                          \
    X(CBC_TYPE_I16, "TYPE_I16")                                                                                        \
    X(CBC_TYPE_U16, "TYPE_U16")                                                                                        \
    X(CBC_TYPE_I32, "TYPE_I32")                                                                                        \
    X(CBC_TYPE_U32, "TYPE_U32")                                                                                        \
    X(CBC_TYPE_UCHAR32, "TYPE_UCHAR32")                                                                                \
    X(CBC_TYPE_I64, "TYPE_I64")                                                                                        \
    X(CBC_TYPE_U64, "TYPE_U64")                                                                                        \
    X(CBC_TYPE_IADDR, "TYPE_IADDR")                                                                                    \
    X(CBC_TYPE_UADDR, "TYPE_UADDR")                                                                                    \
    X(CBC_TYPE_BSTRING, "TYPE_BSTRING")                                                                                \
    X(CBC_TYPE_F16, "TYPE_F16")                                                                                        \
    X(CBC_TYPE_F32, "TYPE_F32")                                                                                        \
    X(CBC_TYPE_F64, "TYPE_F64")                                                                                        \
    X(CBC_TYPE_VAR_ARG_LABEL, "TYPE_VAR_ARG_LABEL")

#define ANY_TAGS(X) TAGS(X, X, X)

#define _CBC_ENUM_DEF(v, n) v,
enum { ANY_TAGS(_CBC_ENUM_DEF) TAG_COUNT };
#undef _CBC_ENUM_DEF

struct EntityLink;

typedef struct CbcEncoder {
    ExprUniverse exprs_universe;
    EntityBuffer buffer;

    // Dedicated entities for tags (their strings) and cbc file (root)
    Entity tags[TAG_COUNT];

    uint32_t tag_counters[TAG_COUNT];

    struct EntityLink* types_top;
    struct EntityLink* extensions_top;
    Entity file_version;
    Entity main_type_name;
    Entity deps;
    Entity aot_deps;
    Entity foreign_libs;

    Arena* arena;
} CbcEncoder;

typedef uint8_t Tag;

typedef void (*PropSetter)(CbcEncoder*, Entity denotation, Entity e);

void cbc_encoder_init(CbcEncoder* encoder, Arena* arena);
Entity cbc_none(CbcEncoder* encoder);
Entity cbc_encode_file(CbcEncoder* encoder);
Entity cbc_encode_tag(CbcEncoder* encoder, Tag tag);
char const* cbc_tag_name(Tag tag);

void cbc_encode_main_type_name(CbcEncoder* encoder, char const* name);
void cbc_encode_deps(CbcEncoder* encoder, char const* name);
void cbc_encode_aot_deps(CbcEncoder* encoder, char const* name);
void cbc_encode_foreign_libs(CbcEncoder* encoder, char const* name);

void cbc_encode_new_type_def(CbcEncoder* encoder, Entity name, Entity super, Entity methods, Entity fields,
                             Entity interfaces, Entity arity, Entity enum_kind, Entity union_fields, Entity flags);

// Expects typeargs as list.
Entity cbc_encode_cons_typesig(CbcEncoder* encoder, Tag type, Entity typeargs);

// If aot_data not present expects `None` as entity.
Entity cbc_encode_cons_method_ref(CbcEncoder* encoder, Entity refType, Entity name, Entity signature, Entity flags,
                                  Entity aot_data, Entity typevars);

// If aot_data not present expects `None` as entity.
Entity cbc_encode_cons_field_ref_single(CbcEncoder* encoder, Entity refType, Entity name, Entity fieldType,
                                        Entity aot_data);

Entity cbc_encode_cons_field_ref_const_index(CbcEncoder* encoder, Entity refType, Entity idx, Entity fieldType);

Entity cbc_encode_aot_direct_call(CbcEncoder* encoder, Entity linkageName);
Entity cbc_encode_aot_interface_call(CbcEncoder* encoder, Entity inum);
Entity cbc_encode_aot_static_field(CbcEncoder* encode, Entity linkageName);
Entity cbc_encode_aot_instance_field_aot(CbcEncoder* encode, Entity ordinal);

// Expects list of references.
Entity cbc_encode_cons_field_ref_multi(CbcEncoder* encoder, Entity list);

Entity cbc_encode_intern_string(CbcEncoder* encoder, char const* string, uint32_t size);
Entity cbc_encode_intern_inum(CbcEncoder* encoder, uint64_t value);
Entity cbc_encode_intern_fnum(CbcEncoder* encoder, double value);
Entity cbc_encode_list(CbcEncoder* encoder, Entity const* entities, uint32_t count);
void cbc_encode_file_version(CbcEncoder* encoder, uint32_t version);

// Expects flags to be list of sorted entities.
Entity cbc_encode_cons_type_def(CbcEncoder* encoder, Entity name, Entity super, Entity methods, Entity fields,
                                Entity interfaces, Entity arity, Entity enum_kind, Entity union_fields, Entity flags);

// Expects flags to be list of sorted entities.
Entity cbc_encode_cons_method_def(CbcEncoder* encoder, Entity name, Entity type_name, Entity signature, Entity code,
                                  Entity flags, Entity source_full_name, Entity source_file_name, Entity linkage_name,
                                  Entity generic_parameters);

// Expects flags to be list of sorted entities.
Entity cbc_encode_cons_field_def(CbcEncoder* encoder, Entity name, Entity field_type, Entity flags, Entity constant);

void cbc_encode_new_extension(CbcEncoder* encoder, Entity extended_type, Entity methods, Entity interfaces,
                              Entity arity, Entity constraints);
Entity cbc_encode_cons_method_code(CbcEncoder* encoder, Entity segment, Entity untyped_stack_slots,
                                   Entity nonvol_i_regs, Entity nonvol_f_regs, Entity max_callee_stack_args,
                                   Entity native_calls, Entity stack_allocated_types, Entity variable_size_types);
Entity cbc_encode_cons_constant(CbcEncoder* encoder, Tag kind, uint64_t value);
Entity cbc_encode_cons_method_code_with_metadata(CbcEncoder* encoder, Entity segment, Entity untyped_stack_slots,
                                                 Entity nonvol_i_regs, Entity nonvol_f_regs,
                                                 Entity max_callee_stack_args, Entity native_calls,
                                                 Entity stack_allocated_types, Entity variable_size_types,
                                                 Entity exceptions, Entity metadata);
Entity cbc_encode_exception_region(CbcEncoder* encoder, char const* start, char const* end, char const* target);
Entity cbc_encode_code_metadata(CbcEncoder* encoder, char const* position, Entity live_refs_mask,
                                Entity live_refs_slots, Entity live_stack_mask, Entity live_stack_slots,
                                Entity derived_pointers, Entity source_line);
Entity cbc_encode_derived_pointer(CbcEncoder* encoder, uint32_t base, uint32_t derived);

Entity cbc_encode_cons_named_typesig(CbcEncoder* encoder, Tag kind, Entity name, Entity typeargs);
Entity cbc_encode_cons_functional_typesig(CbcEncoder* encoder, Entity args, Entity result);
Entity cbc_encode_cons_unary_typesig(CbcEncoder* encoder, Tag kind, Entity signature);
Entity cbc_encode_cons_varray_typesig(CbcEncoder* encoder, Entity signature, Entity length);
Entity cbc_encode_cons_type_variable(CbcEncoder* encoder, Tag kind, Entity id);
Entity cbc_encode_cons_field_ref_none(CbcEncoder* encoder, Entity signature);
Entity cbc_encode_aot_virtual_call(CbcEncoder* encoder, Entity virtual_number, Entity extension_number);
Entity cbc_encode_cons_indexed_aot_data(CbcEncoder* encoder, Entity index, Entity aot_data);
Entity cbc_encode_cons_string_literal(CbcEncoder* encoder, Entity string);
Entity cbc_encode_cons_raw_data(CbcEncoder* encoder, uint8_t const* bytes, uint32_t count);
Entity cbc_encode_cons_segment(CbcEncoder* encoder, Entity instructions);

// In-place sort of entities.
void cbc_encode_sort_entities(Entity* entities, uint32_t count);

#ifdef __cplusplus
}
#endif

#endif // CBC_ENCODE_H
