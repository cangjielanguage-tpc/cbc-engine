#include "cbc.h"
#ifdef CBC_WIP_ENCODER
#include "cbc_binary_internal.h"
#endif
#include "base64.h"
#include "cbc_encode.h"
#include "cbc_segment.h"
#include "cbc_validate.h"
#include "expr_validate.h"
#include "expr_encodings.h"
#include "errors.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct CbcFile {
    Arena arena;
    CbcEncoder encoder;
    uint32_t next_label;
};

struct CbcCode {
    CbcFile* file;
    CbcSegment segment;
    uint64_t generation;
};

struct CbcLabel {
    CbcCode const* owner;
    uint64_t generation;
    char name[9];
};

/* Private handle checks. */

/* Require a live file before accessing its private encoder. */
static CbcEncoder* encoder_of(CbcFile* file) {
    if (!file) {
        xdie("missing CBC file");
    }
    return &file->encoder;
}

/* Reject handles outside the receiving file universe. */
static void check_value(CbcFile const* file, CbcValue value) {
    if (!file || value >= file->encoder.exprs_universe.expr_count) {
        xdie("invalid CBC value");
    }
}

/* Reject foreign or expired labels before resolving their private names. */
static char const* label_name(CbcCode const* code, CbcLabel const* label) {
    if (!label || label->owner != code || label->generation != code->generation) {
        xdie("foreign or expired CBC label");
    }
    return label->name;
}

/* File lifecycle and properties. */

/* Create a file owning all constructed values, code builders, and labels. */
CbcFile* cbc_file_create(void) {
    CbcFile* file = calloc(1, sizeof(*file));
    if (!file) {
        xdie("out of memory");
    }
    cbc_encoder_init(&file->encoder, &file->arena);
    return file;
}

/* Release the file and all borrowed handles; NULL is accepted. */
void cbc_file_destroy(CbcFile* file) {
    if (!file) {
        return;
    }
    arena_free(&file->arena);
    free(file);
}

/* Snapshot the current file properties and registered definitions. */
#ifdef CBC_WIP_ENCODER
ExprUniverse const* cbc_file_universe(CbcFile const* file) {
    return file ? &file->encoder.exprs_universe : NULL;
}
#endif

CbcValue cbc_file_root(CbcFile* file) {
    return cbc_encode_file(encoder_of(file));
}

/* Set the version used by subsequent file snapshots. */
void cbc_file_set_file_version(CbcFile* file, uint32_t version) {
    cbc_encode_file_version(encoder_of(file), version);
}

/* Set the main type name from a NUL-terminated string. */
void cbc_file_set_main_type_name(CbcFile* file, char const* name) {
    cbc_encode_main_type_name(encoder_of(file), name);
}

/* Set dependency metadata from a NUL-terminated string. */
void cbc_file_set_deps(CbcFile* file, char const* name) {
    cbc_encode_deps(encoder_of(file), name);
}

/* Set AOT dependency metadata from a NUL-terminated string. */
void cbc_file_set_aot_deps(CbcFile* file, char const* name) {
    cbc_encode_aot_deps(encoder_of(file), name);
}

/* Set foreign-library metadata from a NUL-terminated string. */
void cbc_file_set_foreign_libs(CbcFile* file, char const* name) {
    cbc_encode_foreign_libs(encoder_of(file), name);
}

/* Construct and register a type definition in the file. */
void cbc_file_add_type_def(CbcFile* file, CbcValue name, CbcValue super, CbcValue methods, CbcValue fields,
                           CbcValue interfaces, CbcValue arity, CbcValue enum_kind, CbcValue union_fields,
                           CbcValue flags) {
    check_value(file, name);
    check_value(file, super);
    check_value(file, methods);
    check_value(file, fields);
    check_value(file, interfaces);
    check_value(file, arity);
    check_value(file, enum_kind);
    check_value(file, union_fields);
    check_value(file, flags);
    cbc_encode_new_type_def(encoder_of(file), name, super, methods, fields, interfaces, arity, enum_kind, union_fields,
                            flags);
}

/* Construct and register an extension in the file. */
void cbc_file_add_extension(CbcFile* file, CbcValue extended_type, CbcValue methods, CbcValue interfaces,
                            CbcValue arity, CbcValue constraints) {
    check_value(file, extended_type);
    check_value(file, methods);
    check_value(file, interfaces);
    check_value(file, arity);
    check_value(file, constraints);
    cbc_encode_new_extension(encoder_of(file), extended_type, methods, interfaces, arity, constraints);
}

/* Primitive values. */

/* Return semantic none, distinct from an empty list. */
CbcValue cbc_value_none(CbcFile* file) {
    return cbc_none(encoder_of(file));
}

/* Intern a public semantic symbol in this file. */
CbcValue cbc_value_symbol(CbcFile* file, CbcSymbol symbol) {
    static Tag const tags[CBC_SYMBOL_COUNT] = {
        [CBC_SYMBOL_FLAG_PUBLIC] = CBC_FLAG_PUBLIC,
        [CBC_SYMBOL_FLAG_PRIVATE] = CBC_FLAG_PRIVATE,
        [CBC_SYMBOL_FLAG_PROTECTED] = CBC_FLAG_PROTECTED,
        [CBC_SYMBOL_FLAG_FINAL] = CBC_FLAG_FINAL,
        [CBC_SYMBOL_FLAG_ABSTRACT] = CBC_FLAG_ABSTRACT,
        [CBC_SYMBOL_FLAG_SEALED] = CBC_FLAG_SEALED,
        [CBC_SYMBOL_FLAG_INTERFACE] = CBC_FLAG_INTERFACE,
        [CBC_SYMBOL_FLAG_LAMBDA] = CBC_FLAG_LAMBDA,
        [CBC_SYMBOL_FLAG_RECORD] = CBC_FLAG_RECORD,
        [CBC_SYMBOL_FLAG_CJN_AOT] = CBC_FLAG_CJN_AOT,
        [CBC_SYMBOL_FLAG_PATCH] = CBC_FLAG_PATCH,
        [CBC_SYMBOL_FLAG_ENUM] = CBC_FLAG_ENUM,
        [CBC_SYMBOL_FLAG_SRET] = CBC_FLAG_SRET,
        [CBC_SYMBOL_FLAG_VIRTUAL] = CBC_FLAG_VIRTUAL,
        [CBC_SYMBOL_FLAG_PKG_INIT] = CBC_FLAG_PKG_INIT,
        [CBC_SYMBOL_FLAG_LIT_INIT] = CBC_FLAG_LIT_INIT,
        [CBC_SYMBOL_FLAG_HAS_OUTER_TI] = CBC_FLAG_HAS_OUTER_TI,
        [CBC_SYMBOL_FLAG_STATIC] = CBC_FLAG_STATIC,
        [CBC_SYMBOL_FLAG_HAS_THIS_TI] = CBC_FLAG_HAS_THIS_TI,
        [CBC_SYMBOL_FLAG_MUT] = CBC_FLAG_MUT,
        [CBC_SYMBOL_FLAG_REC_RECEIVER] = CBC_FLAG_REC_RECEIVER,
        [CBC_SYMBOL_FLAG_REF_RECEIVER] = CBC_FLAG_REF_RECEIVER,
        [CBC_SYMBOL_FLAG_FPRIM_RECEIVER] = CBC_FLAG_FPRIM_RECEIVER,
        [CBC_SYMBOL_FLAG_FOREIGN] = CBC_FLAG_FOREIGN,
        [CBC_SYMBOL_FLAG_PRIM_RECEIVER] = CBC_FLAG_PRIM_RECEIVER,
        [CBC_SYMBOL_FLAG_HAS_FTVARS] = CBC_FLAG_HAS_FTVARS,
        [CBC_SYMBOL_FLAG_VOLATILE] = CBC_FLAG_VOLATILE,
        [CBC_SYMBOL_FLAGS_TYPE] = CBC_FLAGS_TYPE,
        [CBC_SYMBOL_FLAGS_METHOD] = CBC_FLAGS_METHOD,
        [CBC_SYMBOL_FLAGS_METHOD_REF] = CBC_FLAGS_METHOD_REF,
        [CBC_SYMBOL_FLAGS_FIELD] = CBC_FLAGS_FIELD,
        [CBC_SYMBOL_ENUM_NOT_ENUM] = CBC_ENUM_NOT_ENUM,
        [CBC_SYMBOL_ENUM_UNION] = CBC_ENUM_UNION,
        [CBC_SYMBOL_ENUM_OPTION0] = CBC_ENUM_OPTION0,
        [CBC_SYMBOL_ENUM_OPTION1] = CBC_ENUM_OPTION1,
        [CBC_SYMBOL_ENUM_PRIMITIVE] = CBC_ENUM_PRIMITIVE,
        [CBC_SYMBOL_TYPE_NAMED] = CBC_TYPE_NAMED,
        [CBC_SYMBOL_TYPE_AOT_NAMED] = CBC_TYPE_AOT_NAMED,
        [CBC_SYMBOL_TYPE_RECORD] = CBC_TYPE_RECORD,
        [CBC_SYMBOL_TYPE_AOT_RECORD] = CBC_TYPE_AOT_RECORD,
        [CBC_SYMBOL_TYPE_NULLABLE] = CBC_TYPE_NULLABLE,
        [CBC_SYMBOL_TYPE_OPTION] = CBC_TYPE_OPTION,
        [CBC_SYMBOL_TYPE_PRIMITIVE_ENUM] = CBC_TYPE_PRIMITIVE_ENUM,
        [CBC_SYMBOL_TYPE_UNION_ENUM] = CBC_TYPE_UNION_ENUM,
        [CBC_SYMBOL_TYPE_ARRAY] = CBC_TYPE_ARRAY,
        [CBC_SYMBOL_TYPE_TUPLE] = CBC_TYPE_TUPLE,
        [CBC_SYMBOL_TYPE_PACKED_TUPLE] = CBC_TYPE_PACKED_TUPLE,
        [CBC_SYMBOL_TYPE_FUNCTIONAL] = CBC_TYPE_FUNCTIONAL,
        [CBC_SYMBOL_TYPE_VARRAY] = CBC_TYPE_VARRAY,
        [CBC_SYMBOL_TYPE_CPOINTER] = CBC_TYPE_CPOINTER,
        [CBC_SYMBOL_TYPE_BOX] = CBC_TYPE_BOX,
        [CBC_SYMBOL_TYPE_FST] = CBC_TYPE_FST,
        [CBC_SYMBOL_TYPE_FUNC_VARIABLE] = CBC_TYPE_FUNC_VARIABLE,
        [CBC_SYMBOL_TYPE_CLASS_VARIABLE] = CBC_TYPE_CLASS_VARIABLE,
        [CBC_SYMBOL_FIELD_REF_SINGLE] = CBC_FIELD_REF_SINGLE,
        [CBC_SYMBOL_FIELD_REF_CONST_INDEX] = CBC_FIELD_REF_CONST_INDEX,
        [CBC_SYMBOL_FIELD_REF_MULTI] = CBC_FIELD_REF_MULTI,
        [CBC_SYMBOL_FIELD_REF_NONE] = CBC_FIELD_REF_NONE,
        [CBC_SYMBOL_CONST_SIGNED] = CBC_CONST_SIGNED,
        [CBC_SYMBOL_CONST_UNSIGNED] = CBC_CONST_UNSIGNED,
        [CBC_SYMBOL_AOT_DIRECT_CALL] = CBC_AOT_DIRECT_CALL,
        [CBC_SYMBOL_AOT_VIRTUAL_CALL] = CBC_AOT_VIRTUAL_CALL,
        [CBC_SYMBOL_AOT_INTERFACE_CALL] = CBC_AOT_INTERFACE_CALL,
        [CBC_SYMBOL_AOT_STATIC_FIELD] = CBC_AOT_STATIC_FIELD,
        [CBC_SYMBOL_AOT_INSTANCE_FIELD] = CBC_AOT_INSTANCE_FIELD,
        [CBC_SYMBOL_TYPE_NIL] = CBC_TYPE_NIL,
        [CBC_SYMBOL_TYPE_VOID] = CBC_TYPE_VOID,
        [CBC_SYMBOL_TYPE_UNIT] = CBC_TYPE_UNIT,
        [CBC_SYMBOL_TYPE_NOTHING] = CBC_TYPE_NOTHING,
        [CBC_SYMBOL_TYPE_BOOLEAN] = CBC_TYPE_BOOLEAN,
        [CBC_SYMBOL_TYPE_I8] = CBC_TYPE_I8,
        [CBC_SYMBOL_TYPE_U8] = CBC_TYPE_U8,
        [CBC_SYMBOL_TYPE_I16] = CBC_TYPE_I16,
        [CBC_SYMBOL_TYPE_U16] = CBC_TYPE_U16,
        [CBC_SYMBOL_TYPE_I32] = CBC_TYPE_I32,
        [CBC_SYMBOL_TYPE_U32] = CBC_TYPE_U32,
        [CBC_SYMBOL_TYPE_UCHAR32] = CBC_TYPE_UCHAR32,
        [CBC_SYMBOL_TYPE_I64] = CBC_TYPE_I64,
        [CBC_SYMBOL_TYPE_U64] = CBC_TYPE_U64,
        [CBC_SYMBOL_TYPE_IADDR] = CBC_TYPE_IADDR,
        [CBC_SYMBOL_TYPE_UADDR] = CBC_TYPE_UADDR,
        [CBC_SYMBOL_TYPE_BSTRING] = CBC_TYPE_BSTRING,
        [CBC_SYMBOL_TYPE_F16] = CBC_TYPE_F16,
        [CBC_SYMBOL_TYPE_F32] = CBC_TYPE_F32,
        [CBC_SYMBOL_TYPE_F64] = CBC_TYPE_F64,
        [CBC_SYMBOL_TYPE_VAR_ARG_LABEL] = CBC_TYPE_VAR_ARG_LABEL,
    };
    if ((unsigned)symbol >= CBC_SYMBOL_COUNT) {
        xdie("invalid CBC symbol");
    }
    return cbc_encode_tag(encoder_of(file), tags[symbol]);
}

/* Copy length-delimited text, preserving embedded NUL bytes. */
CbcValue cbc_value_string(CbcFile* file, char const* text, uint32_t size) {
    if (!text && size) {
        xdie("missing CBC string");
    }
    return cbc_encode_intern_string(encoder_of(file), text, size);
}

/* Intern an unsigned 64-bit integer payload. */
CbcValue cbc_value_integer(CbcFile* file, uint64_t value) {
    return cbc_encode_intern_inum(encoder_of(file), value);
}

/* Intern a floating-point payload. */
CbcValue cbc_value_float(CbcFile* file, double value) {
    return cbc_encode_intern_fnum(encoder_of(file), value);
}

/* Copy an ordered collection of values from this file. */
CbcValue cbc_value_list(CbcFile* file, CbcValue const* values, uint32_t count) {
    if (count && !values) {
        xdie("missing CBC values");
    }
    for (uint32_t index = 0; index < count; index++) {
        check_value(file, values[index]);
    }
    return cbc_encode_list(encoder_of(file), values, count);
}

/* Type signatures. */

/* Construct a type signature with an ordered type-argument list. */
CbcValue cbc_make_typesig(CbcFile* file, CbcSymbol type, CbcValue typeargs) {
    CbcValue symbol = cbc_value_symbol(file, type);
    Tag tag = 0;
    while (tag < TAG_COUNT && file->encoder.tags[tag] != symbol) {
        tag++;
    }
    check_value(file, typeargs);
    return cbc_encode_cons_typesig(encoder_of(file), tag, typeargs);
}

/* Construct a named type signature and its type arguments. */
CbcValue cbc_make_named_typesig(CbcFile* file, CbcSymbol kind, CbcValue name, CbcValue typeargs) {
    CbcValue symbol = cbc_value_symbol(file, kind);
    Tag tag = 0;
    while (tag < TAG_COUNT && file->encoder.tags[tag] != symbol) {
        tag++;
    }
    check_value(file, name);
    check_value(file, typeargs);
    return cbc_encode_cons_named_typesig(encoder_of(file), tag, name, typeargs);
}

/* Construct a function signature from argument and result types. */
CbcValue cbc_make_functional_typesig(CbcFile* file, CbcValue args, CbcValue result) {
    check_value(file, args);
    check_value(file, result);
    return cbc_encode_cons_functional_typesig(encoder_of(file), args, result);
}

/* Construct a type signature wrapping one component type. */
CbcValue cbc_make_unary_typesig(CbcFile* file, CbcSymbol kind, CbcValue signature) {
    CbcValue symbol = cbc_value_symbol(file, kind);
    Tag tag = 0;
    while (tag < TAG_COUNT && file->encoder.tags[tag] != symbol) {
        tag++;
    }
    check_value(file, signature);
    return cbc_encode_cons_unary_typesig(encoder_of(file), tag, signature);
}

/* Construct a fixed-length array signature from type and length values. */
CbcValue cbc_make_varray_typesig(CbcFile* file, CbcValue signature, CbcValue length) {
    check_value(file, signature);
    check_value(file, length);
    return cbc_encode_cons_varray_typesig(encoder_of(file), signature, length);
}

/* Construct a class or function type-variable reference. */
CbcValue cbc_make_type_variable(CbcFile* file, CbcSymbol kind, CbcValue id) {
    CbcValue symbol = cbc_value_symbol(file, kind);
    Tag tag = 0;
    while (tag < TAG_COUNT && file->encoder.tags[tag] != symbol) {
        tag++;
    }
    check_value(file, id);
    return cbc_encode_cons_type_variable(encoder_of(file), tag, id);
}

/* Definitions and method bodies. */

/* Construct a detached type definition without registering it. */
CbcValue cbc_make_type_def(CbcFile* file, CbcValue name, CbcValue super, CbcValue methods, CbcValue fields,
                           CbcValue interfaces, CbcValue arity, CbcValue enum_kind, CbcValue union_fields,
                           CbcValue flags) {
    check_value(file, name);
    check_value(file, super);
    check_value(file, methods);
    check_value(file, fields);
    check_value(file, interfaces);
    check_value(file, arity);
    check_value(file, enum_kind);
    check_value(file, union_fields);
    check_value(file, flags);
    return cbc_encode_cons_type_def(encoder_of(file), name, super, methods, fields, interfaces, arity, enum_kind,
                                    union_fields, flags);
}

/* Construct a method definition with signature, code, and source metadata. */
CbcValue cbc_make_method_def(CbcFile* file, CbcValue name, CbcValue type_name, CbcValue signature, CbcValue code,
                             CbcValue flags, CbcValue source_full_name, CbcValue source_file_name,
                             CbcValue linkage_name, CbcValue generic_parameters) {
    check_value(file, name);
    check_value(file, type_name);
    check_value(file, signature);
    check_value(file, code);
    check_value(file, flags);
    check_value(file, source_full_name);
    check_value(file, source_file_name);
    check_value(file, linkage_name);
    check_value(file, generic_parameters);
    return cbc_encode_cons_method_def(encoder_of(file), name, type_name, signature, code, flags, source_full_name,
                                      source_file_name, linkage_name, generic_parameters);
}

/* Construct a field definition with flags and an optional constant. */
CbcValue cbc_make_field_def(CbcFile* file, CbcValue name, CbcValue field_type, CbcValue flags, CbcValue constant) {
    check_value(file, name);
    check_value(file, field_type);
    check_value(file, flags);
    check_value(file, constant);
    return cbc_encode_cons_field_def(encoder_of(file), name, field_type, flags, constant);
}

/* Construct a method body with empty exceptions and code metadata. */
CbcValue cbc_make_method_code(CbcFile* file, CbcValue segment, CbcValue untyped_stack_slots, CbcValue nonvol_i_regs,
                              CbcValue nonvol_f_regs, CbcValue max_callee_stack_args, CbcValue native_calls,
                              CbcValue stack_allocated_types, CbcValue variable_size_types) {
    check_value(file, segment);
    check_value(file, untyped_stack_slots);
    check_value(file, nonvol_i_regs);
    check_value(file, nonvol_f_regs);
    check_value(file, max_callee_stack_args);
    check_value(file, native_calls);
    check_value(file, stack_allocated_types);
    check_value(file, variable_size_types);
    return cbc_encode_cons_method_code(encoder_of(file), segment, untyped_stack_slots, nonvol_i_regs, nonvol_f_regs,
                                       max_callee_stack_args, native_calls, stack_allocated_types, variable_size_types);
}

/* Construct a method body with explicit exceptions and code metadata. */
CbcValue cbc_make_method_code_with_metadata(CbcFile* file, CbcValue segment, CbcValue untyped_stack_slots,
                                            CbcValue nonvol_i_regs, CbcValue nonvol_f_regs,
                                            CbcValue max_callee_stack_args, CbcValue native_calls,
                                            CbcValue stack_allocated_types, CbcValue variable_size_types,
                                            CbcValue exceptions, CbcValue metadata) {
    check_value(file, segment);
    check_value(file, untyped_stack_slots);
    check_value(file, nonvol_i_regs);
    check_value(file, nonvol_f_regs);
    check_value(file, max_callee_stack_args);
    check_value(file, native_calls);
    check_value(file, stack_allocated_types);
    check_value(file, variable_size_types);
    check_value(file, exceptions);
    check_value(file, metadata);
    return cbc_encode_cons_method_code_with_metadata(encoder_of(file), segment, untyped_stack_slots, nonvol_i_regs,
                                                     nonvol_f_regs, max_callee_stack_args, native_calls,
                                                     stack_allocated_types, variable_size_types, exceptions, metadata);
}

/* Method and field references. */

/* Construct a method reference with optional AOT and type-variable data. */
CbcValue cbc_make_method_ref(CbcFile* file, CbcValue refType, CbcValue name, CbcValue signature, CbcValue flags,
                             CbcValue aot_data, CbcValue typevars) {
    check_value(file, refType);
    check_value(file, name);
    check_value(file, signature);
    check_value(file, flags);
    check_value(file, aot_data);
    check_value(file, typevars);
    return cbc_encode_cons_method_ref(encoder_of(file), refType, name, signature, flags, aot_data, typevars);
}

/* Construct a named field reference within a declaring type. */
CbcValue cbc_make_field_ref_single(CbcFile* file, CbcValue refType, CbcValue name, CbcValue fieldType,
                                   CbcValue aot_data) {
    check_value(file, refType);
    check_value(file, name);
    check_value(file, fieldType);
    check_value(file, aot_data);
    return cbc_encode_cons_field_ref_single(encoder_of(file), refType, name, fieldType, aot_data);
}

/* Construct a field reference using a constant index value. */
CbcValue cbc_make_field_ref_const_index(CbcFile* file, CbcValue refType, CbcValue idx, CbcValue fieldType) {
    check_value(file, refType);
    check_value(file, idx);
    check_value(file, fieldType);
    return cbc_encode_cons_field_ref_const_index(encoder_of(file), refType, idx, fieldType);
}

/* Construct a composed field reference from an ordered reference list. */
CbcValue cbc_make_field_ref_multi(CbcFile* file, CbcValue list) {
    check_value(file, list);
    return cbc_encode_cons_field_ref_multi(encoder_of(file), list);
}

/* Construct a type-only field reference without a field path. */
CbcValue cbc_make_field_ref_none(CbcFile* file, CbcValue signature) {
    check_value(file, signature);
    return cbc_encode_cons_field_ref_none(encoder_of(file), signature);
}

/* AOT data. */

/* Describe a direct AOT call using its linkage-name value. */
CbcValue cbc_make_aot_direct_call(CbcFile* file, CbcValue linkageName) {
    check_value(file, linkageName);
    return cbc_encode_aot_direct_call(encoder_of(file), linkageName);
}

/* Describe an AOT virtual call using virtual and extension numbers. */
CbcValue cbc_make_aot_virtual_call(CbcFile* file, CbcValue virtual_number, CbcValue extension_number) {
    check_value(file, virtual_number);
    check_value(file, extension_number);
    return cbc_encode_aot_virtual_call(encoder_of(file), virtual_number, extension_number);
}

/* Describe an AOT interface call using its numeric identifier value. */
CbcValue cbc_make_aot_interface_call(CbcFile* file, CbcValue inum) {
    check_value(file, inum);
    return cbc_encode_aot_interface_call(encoder_of(file), inum);
}

/* Describe a static AOT field using its linkage-name value. */
CbcValue cbc_make_aot_static_field(CbcFile* file, CbcValue linkageName) {
    check_value(file, linkageName);
    return cbc_encode_aot_static_field(encoder_of(file), linkageName);
}

/* Describe an instance AOT field using its ordinal value. */
CbcValue cbc_make_aot_instance_field_aot(CbcFile* file, CbcValue ordinal) {
    check_value(file, ordinal);
    return cbc_encode_aot_instance_field_aot(encoder_of(file), ordinal);
}

/* Associate AOT data with an index value. */
CbcValue cbc_make_indexed_aot_data(CbcFile* file, CbcValue index, CbcValue aot_data) {
    check_value(file, index);
    check_value(file, aot_data);
    return cbc_encode_cons_indexed_aot_data(encoder_of(file), index, aot_data);
}

/* Constants and literal data. */

/* Construct a signed or unsigned constant from its 64-bit payload. */
CbcValue cbc_make_constant(CbcFile* file, CbcSymbol kind, uint64_t value) {
    CbcValue symbol = cbc_value_symbol(file, kind);
    Tag tag = 0;
    while (tag < TAG_COUNT && file->encoder.tags[tag] != symbol) {
        tag++;
    }
    return cbc_encode_cons_constant(encoder_of(file), tag, value);
}

/* Wrap a string value as a semantic string literal. */
CbcValue cbc_make_string_literal(CbcFile* file, CbcValue string) {
    check_value(file, string);
    return cbc_encode_cons_string_literal(encoder_of(file), string);
}

/* Copy raw bytes into a semantic data record. */
CbcValue cbc_make_raw_data(CbcFile* file, uint8_t const* bytes, uint32_t count) {
    return cbc_encode_cons_raw_data(encoder_of(file), bytes, count);
}

/* Code builders and labels. */

/* Create a file-owned instruction builder with its own label scope. */
CbcCode* cbc_code_create(CbcFile* file) {
    CbcEncoder* encoder = encoder_of(file);
    CbcCode* code = arena_zalloc(&file->arena, sizeof(*code));
    code->file = file;
    cbc_segment_init(&code->segment, encoder);
    return code;
}

/* Reset the builder and expire labels without invalidating snapshots. */
void cbc_code_clear(CbcCode* code) {
    if (code->generation == UINT64_MAX) {
        xdie("CBC label generation exhausted");
    }
    cbc_segment_clear(&code->segment);
    code->generation++;
}

/* Count builder entries, including label bindings. */
uint32_t cbc_code_instruction_count(CbcCode const* code) {
    return cbc_segment_instruction_count(&code->segment);
}

/* Snapshot the segment without clearing the builder. */
CbcValue cbc_code_finish(CbcCode const* code) {
    return cbc_segment_finish(&code->segment);
}

/* Create a segment-owned label with a file-unique private name. */
CbcLabel const* cbc_code_new_label(CbcCode* code) {
    if (code->file->next_label == UINT32_MAX) {
        xdie("CBC labels exhausted");
    }
    CbcLabel* label = arena_zalloc(&code->file->arena, sizeof(*label));
    label->owner = code;
    label->generation = code->generation;
    uint32_t label_id = code->file->next_label++;
    assert(base64_encoded_size(4) <= sizeof(label->name));
    base64_encode((uint8_t*)&label_id, sizeof(label_id), label->name, sizeof(label->name));
    return label;
}

/* Bind an owned label at the current instruction position. */
void cbc_code_bind_label(CbcCode* code, CbcLabel const* label) {
    cbc_emit_bind(&code->segment, label_name(code, label));
}

/* Exception and runtime maps. */

/* Describe a protected interval and handler using owned labels. */
CbcValue cbc_code_exception_region(CbcCode* code, CbcLabel const* start, CbcLabel const* end, CbcLabel const* target) {
    return cbc_encode_exception_region(&code->file->encoder, label_name(code, start), label_name(code, end),
                                       label_name(code, target));
}

/* Describe optional position metadata; invalid handles omit fields. */
CbcValue cbc_code_metadata(CbcCode* code, CbcLabel const* position, CbcValue live_refs_mask, CbcValue live_refs_slots,
                           CbcValue live_stack_mask, CbcValue live_stack_slots, CbcValue derived_pointers,
                           CbcValue source_line) {
    return cbc_encode_code_metadata(&code->file->encoder, label_name(code, position), live_refs_mask, live_refs_slots,
                                    live_stack_mask, live_stack_slots, derived_pointers, source_line);
}

/* Describe derived-pointer resources; slots use resource IDs 14+n. */
CbcValue cbc_make_derived_pointer(CbcFile* file, uint32_t base, uint32_t derived) {
    return cbc_encode_derived_pointer(encoder_of(file), base, derived);
}

/* Compound operand helpers. */

/* Construct a tagged integer-register operand for compound payloads. */
CbcValue cbc_make_ireg(CbcFile* file, uint32_t number) {
    return cbc_encode_ireg(encoder_of(file), number);
}

/* Construct a tagged floating-register operand for compound payloads. */
CbcValue cbc_make_freg(CbcFile* file, uint32_t number) {
    return cbc_encode_freg(encoder_of(file), number);
}

/* Construct a tagged untyped-slot operand for compound payloads. */
CbcValue cbc_make_untyped_slot(CbcFile* file, uint32_t number) {
    return cbc_encode_operand(encoder_of(file), CBC_OPERAND_UNTYPED_SLOT, cbc_value_integer(file, number));
}

/* Wrap a field reference for use inside a location payload. */
CbcValue cbc_make_field_operand(CbcFile* file, CbcValue reference) {
    check_value(file, reference);
    return cbc_encode_operand(encoder_of(file), CBC_OPERAND_FIELD, reference);
}

/* Construct a tagged signed immediate for compound payloads. */
CbcValue cbc_make_int_immediate(CbcFile* file, int64_t value) {
    return cbc_encode_int_immediate(encoder_of(file), value);
}

/* Validation and generation. */

typedef struct {
    CbcReport report;
    void* context;
} ReportContext;

/* Forward structural failures through the public diagnostic callback. */
static void expression_error(void* context, ExprValidationLocation const* location, ExprValidationStatus status) {
    ReportContext* state = context;
    CbcDiagnostic diagnostic = {CBC_EXPRESSION_ERROR, status, location->entity, location->index};
    if (state->report) {
        state->report(state->context, &diagnostic);
    }
}

/* Forward semantic failures through the public diagnostic callback. */
static void semantic_error(void* context, CbcValidationLocation const* location, CbcValidationStatus status) {
    ReportContext* state = context;
    CbcDiagnostic diagnostic = {CBC_SEMANTIC_ERROR, status, location->entity, location->index};
    if (state->report) {
        state->report(state->context, &diagnostic);
    }
}

/* Check expression structure before fragment or complete-file semantics. */
static CbcStatus validate_value(CbcFile const* file, CbcValue root, int complete_file, CbcReport report,
                                void* context) {
    ReportContext state = {report, context};
    ExprValidationVisitor expressions = {.error = expression_error};
    CbcValidationVisitor semantics = {.error = semantic_error};
    ExprUniverse const* universe = &file->encoder.exprs_universe;
    if (expr_validate(universe, root, NULL, &expressions, &state) != EXPR_VALID) {
        return CBC_EXPRESSION_ERROR;
    }
    CbcValidationStatus status = complete_file ? cbc_validate_file(universe, root, &semantics, &state)
                                               : cbc_validate(universe, root, &semantics, &state);
    return status == CBC_VALID ? CBC_SUCCESS : CBC_SEMANTIC_ERROR;
}

/* Validate structure and semantics, requiring a complete file root. */
CbcStatus cbc_file_validate(CbcFile const* file, CbcValue root, CbcReport report, void* context) {
    return validate_value(file, root, 1, report, context);
}

/* Validate a semantic fragment; enclosing context enables additional checks. */
CbcStatus cbc_value_validate(CbcFile const* file, CbcValue value, CbcReport report, void* context) {
    return validate_value(file, value, 0, report, context);
}

/* Validate a file and encode its universe into an initially empty output buffer. */
CbcStatus cbc_generate(CbcFile* file, CbcValue root, CbcBuffer* result, CbcReport report, void* context) {
    *result = (CbcBuffer){0};
    CbcStatus status = cbc_file_validate(file, root, report, context);
    if (status != CBC_SUCCESS) {
        return status;
    }
    ExprUniverse* universe = &file->encoder.exprs_universe;
    char* data = NULL;
    encode_expressions(universe, root, &data, &result->size);
    result->data = (unsigned char*)data;
    return CBC_SUCCESS;
}

/* Free and zero generated output; NULL and repeated release are accepted. */
void cbc_buffer_release(CbcBuffer* buffer) {
    if (!buffer) {
        return;
    }
    free(buffer->data);
    *buffer = (CbcBuffer){0};
}

/* Instruction emitters. */

void cbc_code_emit_mov(CbcCode* code, CbcWidth integer_width, uint32_t ireg1, uint32_t ireg2) {
    cbc_emit_mov(&code->segment, integer_width, ireg1, ireg2);
}

void cbc_code_emit_fmov(CbcCode* code, CbcWidth float_width, uint32_t freg1, uint32_t freg2) {
    cbc_emit_fmov(&code->segment, float_width, freg1, freg2);
}

void cbc_code_emit_i2f(CbcCode* code, CbcWidth float_width, uint32_t freg1, uint32_t ireg2) {
    cbc_emit_i2f(&code->segment, float_width, freg1, ireg2);
}

void cbc_code_emit_f2i(CbcCode* code, CbcWidth float_width, uint32_t ireg1, uint32_t freg2) {
    cbc_emit_f2i(&code->segment, float_width, ireg1, freg2);
}

void cbc_code_emit_movi(CbcCode* code, CbcWidth integer_width, uint32_t ireg1, int64_t value2) {
    cbc_emit_movi(&code->segment, integer_width, ireg1, value2);
}

void cbc_code_emit_fmovi(CbcCode* code, CbcWidth float_width, uint32_t freg1, double value2) {
    cbc_emit_fmovi(&code->segment, float_width, freg1, value2);
}

void cbc_code_emit_fbin(CbcCode* code, CbcFbinOp fbin_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3,
                        uint32_t freg4) {
    cbc_emit_fbin(&code->segment, fbin_op, float_width, freg2, freg3, freg4);
}

void cbc_code_emit_funary(CbcCode* code, CbcFunaryOp funary_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3) {
    cbc_emit_funary(&code->segment, funary_op, float_width, freg2, freg3);
}

void cbc_code_emit_fpowi(CbcCode* code, CbcWidth float_width, uint32_t freg1, uint32_t freg2, uint32_t ireg3) {
    cbc_emit_fpowi(&code->segment, float_width, freg1, freg2, ireg3);
}

void cbc_code_emit_common(CbcCode* code, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2, uint32_t ireg3,
                          uint32_t ireg4) {
    cbc_emit_common(&code->segment, common_op, integer_width, ireg2, ireg3, ireg4);
}

void cbc_code_emit_commoni(CbcCode* code, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2, uint32_t ireg3,
                           int64_t value4) {
    cbc_emit_commoni(&code->segment, common_op, integer_width, ireg2, ireg3, value4);
}

void cbc_code_emit_checked(CbcCode* code, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                           uint32_t ireg3, uint32_t ireg4) {
    cbc_emit_checked(&code->segment, checked_op, arithmetic_width, ireg2, ireg3, ireg4);
}

void cbc_code_emit_checkedi(CbcCode* code, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                            uint32_t ireg3, int64_t value4) {
    cbc_emit_checkedi(&code->segment, checked_op, arithmetic_width, ireg2, ireg3, value4);
}

void cbc_code_emit_saturating(CbcCode* code, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                              uint32_t ireg3, uint32_t ireg4) {
    cbc_emit_saturating(&code->segment, saturating_op, arithmetic_width, ireg2, ireg3, ireg4);
}

void cbc_code_emit_saturatingi(CbcCode* code, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                               uint32_t ireg3, int64_t value4) {
    cbc_emit_saturatingi(&code->segment, saturating_op, arithmetic_width, ireg2, ireg3, value4);
}

void cbc_code_emit_cast_ireg_ireg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                  uint32_t ireg3) {
    cbc_emit_cast_ireg_ireg(&code->segment, cast_from, cast_to, ireg2, ireg3);
}

void cbc_code_emit_cast_freg_ireg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                                  uint32_t ireg3) {
    cbc_emit_cast_freg_ireg(&code->segment, cast_from, cast_to, freg2, ireg3);
}

void cbc_code_emit_cast_ireg_freg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                  uint32_t freg3) {
    cbc_emit_cast_ireg_freg(&code->segment, cast_from, cast_to, ireg2, freg3);
}

void cbc_code_emit_cast_freg_freg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                                  uint32_t freg3) {
    cbc_emit_cast_freg_freg(&code->segment, cast_from, cast_to, freg2, freg3);
}

void cbc_code_emit_checked_cast_ireg_ireg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                          uint32_t ireg3) {
    cbc_emit_checked_cast_ireg_ireg(&code->segment, cast_from, cast_to, ireg2, ireg3);
}

void cbc_code_emit_checked_cast_ireg_freg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                          uint32_t freg3) {
    cbc_emit_checked_cast_ireg_freg(&code->segment, cast_from, cast_to, ireg2, freg3);
}

void cbc_code_emit_bcc32_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                              CbcLabel const* target3) {
    cbc_emit_bcc32_ireg(&code->segment, branch_op, ireg1, ireg2, label_name(code, target3));
}

void cbc_code_emit_bcc32_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                              CbcLabel const* target3) {
    cbc_emit_bcc32_freg(&code->segment, branch_op, freg1, freg2, label_name(code, target3));
}

void cbc_code_emit_scc32_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3) {
    cbc_emit_scc32_ireg(&code->segment, branch_op, ireg1, ireg2, ireg3);
}

void cbc_code_emit_scc32_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3) {
    cbc_emit_scc32_freg(&code->segment, branch_op, ireg1, freg2, freg3);
}

void cbc_code_emit_bcc32i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2,
                          CbcLabel const* target3) {
    cbc_emit_bcc32i(&code->segment, branch_op, ireg1, value2, label_name(code, target3));
}

void cbc_code_emit_scc32i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3) {
    cbc_emit_scc32i(&code->segment, branch_op, ireg1, ireg2, value3);
}

void cbc_code_emit_bcc64_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                              CbcLabel const* target3) {
    cbc_emit_bcc64_ireg(&code->segment, branch_op, ireg1, ireg2, label_name(code, target3));
}

void cbc_code_emit_bcc64_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                              CbcLabel const* target3) {
    cbc_emit_bcc64_freg(&code->segment, branch_op, freg1, freg2, label_name(code, target3));
}

void cbc_code_emit_scc64_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3) {
    cbc_emit_scc64_ireg(&code->segment, branch_op, ireg1, ireg2, ireg3);
}

void cbc_code_emit_scc64_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3) {
    cbc_emit_scc64_freg(&code->segment, branch_op, ireg1, freg2, freg3);
}

void cbc_code_emit_bcc64i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2,
                          CbcLabel const* target3) {
    cbc_emit_bcc64i(&code->segment, branch_op, ireg1, value2, label_name(code, target3));
}

void cbc_code_emit_scc64i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3) {
    cbc_emit_scc64i(&code->segment, branch_op, ireg1, ireg2, value3);
}

void cbc_code_emit_bcc16(CbcCode* code, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                         CbcLabel const* target3) {
    cbc_emit_bcc16(&code->segment, branch_op, freg1, freg2, label_name(code, target3));
}

void cbc_code_emit_scc16(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3) {
    cbc_emit_scc16(&code->segment, branch_op, ireg1, freg2, freg3);
}

void cbc_code_emit_load_array_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1, uint32_t ireg2,
                                   uint32_t ireg3) {
    cbc_emit_load_array_ireg(&code->segment, load_access_kind, ireg1, ireg2, ireg3);
}

void cbc_code_emit_load_array_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1, uint32_t ireg2,
                                   uint32_t ireg3) {
    cbc_emit_load_array_freg(&code->segment, load_access_kind, freg1, ireg2, ireg3);
}

void cbc_code_emit_load_raw_memory_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                        uint32_t ireg2, int64_t value3) {
    cbc_emit_load_raw_memory_ireg(&code->segment, load_access_kind, ireg1, ireg2, value3);
}

void cbc_code_emit_load_raw_memory_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                        uint32_t ireg2, int64_t value3) {
    cbc_emit_load_raw_memory_freg(&code->segment, load_access_kind, freg1, ireg2, value3);
}

void cbc_code_emit_load_tail_param_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                        uint32_t ireg2, int64_t value3) {
    cbc_emit_load_tail_param_ireg(&code->segment, load_access_kind, ireg1, ireg2, value3);
}

void cbc_code_emit_load_tail_param_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                        uint32_t ireg2, int64_t value3) {
    cbc_emit_load_tail_param_freg(&code->segment, load_access_kind, freg1, ireg2, value3);
}

void cbc_code_emit_load_untyped_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                     uint32_t slot2) {
    cbc_emit_load_untyped_ireg(&code->segment, load_access_kind, ireg1, slot2);
}

void cbc_code_emit_load_untyped_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                     uint32_t slot2) {
    cbc_emit_load_untyped_freg(&code->segment, load_access_kind, freg1, slot2);
}

void cbc_code_emit_store_array_ireg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t ireg1, uint32_t ireg2,
                                    uint32_t ireg3) {
    cbc_emit_store_array_ireg(&code->segment, store_access_kind, ireg1, ireg2, ireg3);
}

void cbc_code_emit_store_array_freg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t freg1, uint32_t ireg2,
                                    uint32_t ireg3) {
    cbc_emit_store_array_freg(&code->segment, store_access_kind, freg1, ireg2, ireg3);
}

void cbc_code_emit_store_raw_memory_ireg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                         uint32_t ireg2, int64_t value3) {
    cbc_emit_store_raw_memory_ireg(&code->segment, store_access_kind, ireg1, ireg2, value3);
}

void cbc_code_emit_store_raw_memory_freg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                         uint32_t ireg2, int64_t value3) {
    cbc_emit_store_raw_memory_freg(&code->segment, store_access_kind, freg1, ireg2, value3);
}

void cbc_code_emit_store_untyped_ireg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                      uint32_t slot2) {
    cbc_emit_store_untyped_ireg(&code->segment, store_access_kind, ireg1, slot2);
}

void cbc_code_emit_store_untyped_freg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                      uint32_t slot2) {
    cbc_emit_store_untyped_freg(&code->segment, store_access_kind, freg1, slot2);
}

void cbc_code_emit_return_ireg(CbcCode* code, CbcReturnOp return_op, uint32_t ireg1) {
    cbc_emit_return_ireg(&code->segment, return_op, ireg1);
}

void cbc_code_emit_return_freg(CbcCode* code, CbcReturnOp return_op, uint32_t freg1) {
    cbc_emit_return_freg(&code->segment, return_op, freg1);
}

void cbc_code_emit_nop(CbcCode* code) {
    cbc_emit_nop(&code->segment);
}

void cbc_code_emit_mov_ref(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_mov_ref(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_mov_bp_local(CbcCode* code, uint32_t ireg0) {
    cbc_emit_mov_bp_local(&code->segment, ireg0);
}

void cbc_code_emit_mov_bp(CbcCode* code, uint32_t ireg0) {
    cbc_emit_mov_bp(&code->segment, ireg0);
}

void cbc_code_emit_jump(CbcCode* code, CbcLabel const* target0) {
    cbc_emit_jump(&code->segment, label_name(code, target0));
}

void cbc_code_emit_null_check(CbcCode* code, uint32_t ireg0) {
    cbc_emit_null_check(&code->segment, ireg0);
}

void cbc_code_emit_divisor_check(CbcCode* code, uint32_t ireg0) {
    cbc_emit_divisor_check(&code->segment, ireg0);
}

void cbc_code_emit_catch(CbcCode* code, uint32_t ireg0) {
    cbc_emit_catch(&code->segment, ireg0);
}

void cbc_code_emit_throw(CbcCode* code, uint32_t ireg0) {
    cbc_emit_throw(&code->segment, ireg0);
}

void cbc_code_emit_spawn(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_spawn(&code->segment, ireg0, signature1);
}

void cbc_code_emit_spawn_future(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_spawn_future(&code->segment, ireg0, signature1);
}

void cbc_code_emit_new_obj(CbcCode* code, CbcValue signature0) {
    check_value(code->file, signature0);
    cbc_emit_new_obj(&code->segment, signature0);
}

void cbc_code_emit_new_obj_generic(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_new_obj_generic(&code->segment, ireg0, signature1);
}

void cbc_code_emit_new_closure(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_new_closure(&code->segment, ireg0, signature1);
}

void cbc_code_emit_new_closure_generic(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_new_closure_generic(&code->segment, ireg0, signature1);
}

void cbc_code_emit_load_type_info_sig(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_load_type_info_sig(&code->segment, ireg0, signature1);
}

void cbc_code_emit_load_type_info_generic(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_load_type_info_generic(&code->segment, ireg0, signature1);
}

void cbc_code_emit_type_arg(CbcCode* code, uint32_t ireg0, int64_t value1, uint32_t ireg2) {
    cbc_emit_type_arg(&code->segment, ireg0, value1, ireg2);
}

void cbc_code_emit_box_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_box_ireg(&code->segment, ireg0, ireg1, signature2);
}

void cbc_code_emit_box_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_box_freg(&code->segment, freg0, ireg1, signature2);
}

void cbc_code_emit_box_rec(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_box_rec(&code->segment, ireg0, ireg1, signature2);
}

void cbc_code_emit_box_typed(CbcCode* code, uint32_t slot0, uint32_t ireg1) {
    cbc_emit_box_typed(&code->segment, slot0, ireg1);
}

void cbc_code_emit_box_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    cbc_emit_box_generic(&code->segment, ireg0, ireg1, ireg2);
}

void cbc_code_emit_box_typed_generic(CbcCode* code, uint32_t slot0, uint32_t ireg1, uint32_t ireg2) {
    cbc_emit_box_typed_generic(&code->segment, slot0, ireg1, ireg2);
}

void cbc_code_emit_unbox_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_unbox_ireg(&code->segment, ireg0, ireg1, signature2);
}

void cbc_code_emit_unbox_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_unbox_freg(&code->segment, freg0, ireg1, signature2);
}

void cbc_code_emit_unbox_rec(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_unbox_rec(&code->segment, ireg0, ireg1, signature2);
}

void cbc_code_emit_unbox_typed(CbcCode* code, uint32_t slot0, uint32_t ireg1) {
    cbc_emit_unbox_typed(&code->segment, slot0, ireg1);
}

void cbc_code_emit_offset(CbcCode* code, uint32_t ireg0, CbcValue field1, uint32_t ireg2) {
    check_value(code->file, field1);
    cbc_emit_offset(&code->segment, ireg0, field1, ireg2);
}

void cbc_code_emit_add_offset(CbcCode* code, uint32_t ireg0, CbcValue field1, uint32_t ireg2) {
    check_value(code->file, field1);
    cbc_emit_add_offset(&code->segment, ireg0, field1, ireg2);
}

void cbc_code_emit_tag_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue signature3) {
    check_value(code->file, signature3);
    cbc_emit_tag_generic(&code->segment, ireg0, ireg1, ireg2, signature3);
}

void cbc_code_emit_payload_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue type_infos2,
                                   CbcValue signature3) {
    check_value(code->file, type_infos2);
    check_value(code->file, signature3);
    cbc_emit_payload_generic(&code->segment, ireg0, ireg1, type_infos2, signature3);
}

void cbc_code_emit_new_none_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2,
                                    CbcValue signature3) {
    check_value(code->file, signature3);
    cbc_emit_new_none_generic(&code->segment, ireg0, ireg1, ireg2, signature3);
}

void cbc_code_emit_new_some_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue type_infos2,
                                    CbcValue signature3) {
    check_value(code->file, type_infos2);
    check_value(code->file, signature3);
    cbc_emit_new_some_generic(&code->segment, ireg0, ireg1, type_infos2, signature3);
}

void cbc_code_emit_assign_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    cbc_emit_assign_generic(&code->segment, ireg0, ireg1, ireg2);
}

void cbc_code_emit_instance_of_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    cbc_emit_instance_of_generic(&code->segment, ireg0, ireg1, ireg2);
}

void cbc_code_emit_call_direct(CbcCode* code, CbcValue method0, CbcValue arguments1) {
    check_value(code->file, method0);
    check_value(code->file, arguments1);
    cbc_emit_call_direct(&code->segment, method0, arguments1);
}

void cbc_code_emit_call_virt(CbcCode* code, CbcValue method0, CbcValue arguments1) {
    check_value(code->file, method0);
    check_value(code->file, arguments1);
    cbc_emit_call_virt(&code->segment, method0, arguments1);
}

void cbc_code_emit_call_interf(CbcCode* code, CbcValue method0, CbcValue arguments1) {
    check_value(code->file, method0);
    check_value(code->file, arguments1);
    cbc_emit_call_interf(&code->segment, method0, arguments1);
}

void cbc_code_emit_call_interf_generic(CbcCode* code, CbcValue method0, CbcValue arguments1) {
    check_value(code->file, method0);
    check_value(code->file, arguments1);
    cbc_emit_call_interf_generic(&code->segment, method0, arguments1);
}

void cbc_code_emit_call_closure(CbcCode* code, CbcValue signature0, CbcValue arguments1) {
    check_value(code->file, signature0);
    check_value(code->file, arguments1);
    cbc_emit_call_closure(&code->segment, signature0, arguments1);
}

void cbc_code_emit_call_closure_generic(CbcCode* code, CbcValue signature0, CbcValue arguments1) {
    check_value(code->file, signature0);
    check_value(code->file, arguments1);
    cbc_emit_call_closure_generic(&code->segment, signature0, arguments1);
}

void cbc_code_emit_prepare_record(CbcCode* code, uint32_t slot0) {
    cbc_emit_prepare_record(&code->segment, slot0);
}

void cbc_code_emit_type_size_sig(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_type_size_sig(&code->segment, ireg0, signature1);
}

void cbc_code_emit_type_align_sig(CbcCode* code, uint32_t ireg0, CbcValue signature1) {
    check_value(code->file, signature1);
    cbc_emit_type_align_sig(&code->segment, ireg0, signature1);
}

void cbc_code_emit_type_size(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_type_size(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_type_align(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_type_align(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_load_stack_rec(CbcCode* code, uint32_t ireg0, uint32_t slot1) {
    cbc_emit_load_stack_rec(&code->segment, ireg0, slot1);
}

void cbc_code_emit_new_array(CbcCode* code, CbcValue signature0) {
    check_value(code->file, signature0);
    cbc_emit_new_array(&code->segment, signature0);
}

void cbc_code_emit_new_array_generic(CbcCode* code, uint32_t ireg0) {
    cbc_emit_new_array_generic(&code->segment, ireg0);
}

void cbc_code_emit_load_type_info_obj(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_load_type_info_obj(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_instance_of(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_instance_of(&code->segment, ireg0, ireg1, signature2);
}

void cbc_code_emit_gc_point(CbcCode* code) {
    cbc_emit_gc_point(&code->segment);
}

void cbc_code_emit_init_string(CbcCode* code, uint32_t slot0, CbcValue string1) {
    check_value(code->file, string1);
    cbc_emit_init_string(&code->segment, slot0, string1);
}

void cbc_code_emit_array_length(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_array_length(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_array_index_check(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_array_index_check(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_store_untyped_imm(CbcCode* code, int64_t value0, uint32_t slot1) {
    cbc_emit_store_untyped_imm(&code->segment, value0, slot1);
}

void cbc_code_emit_bfx(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue bitfield2) {
    check_value(code->file, bitfield2);
    cbc_emit_bfx(&code->segment, ireg0, ireg1, bitfield2);
}

void cbc_code_emit_atomic_load(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_atomic_load(&code->segment, ireg0, ireg1, field2);
}

void cbc_code_emit_atomic_store(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_atomic_store(&code->segment, ireg0, ireg1, field2);
}

void cbc_code_emit_cas(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2, uint32_t ireg3) {
    check_value(code->file, location1);
    cbc_emit_cas(&code->segment, ireg0, location1, ireg2, ireg3);
}

void cbc_code_emit_lea(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_lea(&code->segment, ireg0, ireg1, field2);
}

void cbc_code_emit_lea_static(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_lea_static(&code->segment, ireg0, ireg1, field2);
}

void cbc_code_emit_lea_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_lea_generic(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_lea_box(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_lea_box(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_copy(CbcCode* code, CbcValue location0, CbcValue location1, CbcValue signature2) {
    check_value(code->file, location0);
    check_value(code->file, location1);
    check_value(code->file, signature2);
    cbc_emit_copy(&code->segment, location0, location1, signature2);
}

void cbc_code_emit_copy_generic(CbcCode* code, CbcValue location0, CbcValue location1, uint32_t ireg2) {
    check_value(code->file, location0);
    check_value(code->file, location1);
    cbc_emit_copy_generic(&code->segment, location0, location1, ireg2);
}

void cbc_code_emit_index(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue signature3) {
    check_value(code->file, signature3);
    cbc_emit_index(&code->segment, ireg0, ireg1, ireg2, signature3);
}

void cbc_code_emit_index_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3) {
    cbc_emit_index_generic(&code->segment, ireg0, ireg1, ireg2, ireg3);
}

void cbc_code_emit_const_index_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, int64_t value2, uint32_t ireg3) {
    cbc_emit_const_index_generic(&code->segment, ireg0, ireg1, value2, ireg3);
}

void cbc_code_emit_zero_value_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1) {
    cbc_emit_zero_value_ireg(&code->segment, ireg0, ireg1);
}

void cbc_code_emit_zero_value_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1) {
    cbc_emit_zero_value_freg(&code->segment, freg0, ireg1);
}

void cbc_code_emit_lea_cforeign(CbcCode* code, uint32_t ireg0, CbcValue method1) {
    check_value(code->file, method1);
    cbc_emit_lea_cforeign(&code->segment, ireg0, method1);
}

void cbc_code_emit_call_indirect(CbcCode* code, uint32_t ireg0, CbcValue method1, CbcValue arguments2) {
    check_value(code->file, method1);
    check_value(code->file, arguments2);
    cbc_emit_call_indirect(&code->segment, ireg0, method1, arguments2);
}

void cbc_code_emit_atomic_swap(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_atomic_swap(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_atomic_fetch_add(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_atomic_fetch_add(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_atomic_fetch_sub(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_atomic_fetch_sub(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_atomic_fetch_and(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_atomic_fetch_and(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_atomic_fetch_or(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_atomic_fetch_or(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_atomic_fetch_xor(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_atomic_fetch_xor(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_ld_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_ld_ireg(&code->segment, ireg0, ireg1, field2);
}

void cbc_code_emit_ld_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_ld_freg(&code->segment, freg0, ireg1, field2);
}

void cbc_code_emit_ld_static_ireg(CbcCode* code, uint32_t ireg0, CbcValue field1) {
    check_value(code->file, field1);
    cbc_emit_ld_static_ireg(&code->segment, ireg0, field1);
}

void cbc_code_emit_ld_static_freg(CbcCode* code, uint32_t freg0, CbcValue field1) {
    check_value(code->file, field1);
    cbc_emit_ld_static_freg(&code->segment, freg0, field1);
}

void cbc_code_emit_ld_typed_ireg(CbcCode* code, uint32_t ireg0, uint32_t slot1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_ld_typed_ireg(&code->segment, ireg0, slot1, field2);
}

void cbc_code_emit_ld_typed_freg(CbcCode* code, uint32_t freg0, uint32_t slot1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_ld_typed_freg(&code->segment, freg0, slot1, field2);
}

void cbc_code_emit_ld_derived_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_ld_derived_ireg(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_ld_derived_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_ld_derived_freg(&code->segment, freg0, ireg1, ireg2, field3);
}

void cbc_code_emit_ld_generic_ireg(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, location1);
    check_value(code->file, field3);
    cbc_emit_ld_generic_ireg(&code->segment, ireg0, location1, ireg2, field3);
}

void cbc_code_emit_ld_generic_freg(CbcCode* code, uint32_t freg0, CbcValue location1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, location1);
    check_value(code->file, field3);
    cbc_emit_ld_generic_freg(&code->segment, freg0, location1, ireg2, field3);
}

void cbc_code_emit_st_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_st_ireg(&code->segment, ireg0, ireg1, field2);
}

void cbc_code_emit_st_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_st_freg(&code->segment, freg0, ireg1, field2);
}

void cbc_code_emit_st_static_ireg(CbcCode* code, uint32_t ireg0, CbcValue field1) {
    check_value(code->file, field1);
    cbc_emit_st_static_ireg(&code->segment, ireg0, field1);
}

void cbc_code_emit_st_static_freg(CbcCode* code, uint32_t freg0, CbcValue field1) {
    check_value(code->file, field1);
    cbc_emit_st_static_freg(&code->segment, freg0, field1);
}

void cbc_code_emit_st_typed_ireg(CbcCode* code, uint32_t ireg0, uint32_t slot1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_st_typed_ireg(&code->segment, ireg0, slot1, field2);
}

void cbc_code_emit_st_typed_freg(CbcCode* code, uint32_t freg0, uint32_t slot1, CbcValue field2) {
    check_value(code->file, field2);
    cbc_emit_st_typed_freg(&code->segment, freg0, slot1, field2);
}

void cbc_code_emit_st_derived_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_st_derived_ireg(&code->segment, ireg0, ireg1, ireg2, field3);
}

void cbc_code_emit_st_derived_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, field3);
    cbc_emit_st_derived_freg(&code->segment, freg0, ireg1, ireg2, field3);
}

void cbc_code_emit_st_generic_ireg(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, location1);
    check_value(code->file, field3);
    cbc_emit_st_generic_ireg(&code->segment, ireg0, location1, ireg2, field3);
}

void cbc_code_emit_st_generic_freg(CbcCode* code, uint32_t freg0, CbcValue location1, uint32_t ireg2, CbcValue field3) {
    check_value(code->file, location1);
    check_value(code->file, field3);
    cbc_emit_st_generic_freg(&code->segment, freg0, location1, ireg2, field3);
}

void cbc_code_emit_copy_local(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, signature2);
    cbc_emit_copy_local(&code->segment, ireg0, ireg1, signature2);
}

void cbc_code_emit_copy_local_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2) {
    cbc_emit_copy_local_generic(&code->segment, ireg0, ireg1, ireg2);
}

void cbc_code_emit_copy_from_local(CbcCode* code, CbcValue location0, uint32_t ireg1, CbcValue signature2) {
    check_value(code->file, location0);
    check_value(code->file, signature2);
    cbc_emit_copy_from_local(&code->segment, location0, ireg1, signature2);
}

void cbc_code_emit_copy_from_local_generic(CbcCode* code, CbcValue location0, uint32_t ireg1, uint32_t ireg2) {
    check_value(code->file, location0);
    cbc_emit_copy_from_local_generic(&code->segment, location0, ireg1, ireg2);
}

void cbc_code_emit_copy_to_local(CbcCode* code, uint32_t ireg0, CbcValue location1, CbcValue signature2) {
    check_value(code->file, location1);
    check_value(code->file, signature2);
    cbc_emit_copy_to_local(&code->segment, ireg0, location1, signature2);
}

void cbc_code_emit_copy_to_local_generic(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2) {
    check_value(code->file, location1);
    cbc_emit_copy_to_local_generic(&code->segment, ireg0, location1, ireg2);
}

void cbc_code_emit_copy_type_slot(CbcCode* code, uint32_t slot0, uint32_t slot1) {
    cbc_emit_copy_type_slot(&code->segment, slot0, slot1);
}

void cbc_code_emit_copy_type_slot_generic(CbcCode* code, uint32_t slot0, uint32_t slot1, uint32_t ireg2) {
    cbc_emit_copy_type_slot_generic(&code->segment, slot0, slot1, ireg2);
}

void cbc_code_emit_copy_from_type_slot(CbcCode* code, CbcValue location0, uint32_t slot1) {
    check_value(code->file, location0);
    cbc_emit_copy_from_type_slot(&code->segment, location0, slot1);
}

void cbc_code_emit_copy_from_type_slot_generic(CbcCode* code, CbcValue location0, uint32_t slot1, uint32_t ireg2) {
    check_value(code->file, location0);
    cbc_emit_copy_from_type_slot_generic(&code->segment, location0, slot1, ireg2);
}

void cbc_code_emit_copy_to_type_slot(CbcCode* code, uint32_t slot0, CbcValue location1) {
    check_value(code->file, location1);
    cbc_emit_copy_to_type_slot(&code->segment, slot0, location1);
}

void cbc_code_emit_copy_to_type_slot_generic(CbcCode* code, uint32_t slot0, CbcValue location1, uint32_t ireg2) {
    check_value(code->file, location1);
    cbc_emit_copy_to_type_slot_generic(&code->segment, slot0, location1, ireg2);
}
