#ifndef CBC_H
#define CBC_H

#include <stddef.h>
#include <stdint.h>

typedef struct CbcFile CbcFile;
typedef struct CbcCode CbcCode;
typedef struct CbcLabel CbcLabel;
typedef uint32_t CbcValue;

#define CBC_INVALID_VALUE_HANDLE UINT32_MAX

typedef enum { CBC_WIDTH_8, CBC_WIDTH_16, CBC_WIDTH_32, CBC_WIDTH_64, CBC_WIDTH_COUNT } CbcWidth;

typedef enum {
    CBC_CAST_I8,
    CBC_CAST_U8,
    CBC_CAST_I16,
    CBC_CAST_U16,
    CBC_CAST_I32,
    CBC_CAST_U32,
    CBC_CAST_I64,
    CBC_CAST_U64,
    CBC_CAST_F16,
    CBC_CAST_F32,
    CBC_CAST_F64,
    CBC_CAST_TYPE_COUNT
} CbcCastType;

typedef enum {
    CBC_FUNARY_NEG,
    CBC_FUNARY_ABS,
    CBC_FUNARY_SQRT,
    CBC_FUNARY_SIN,
    CBC_FUNARY_COS,
    CBC_FUNARY_LOG,
    CBC_FUNARY_CEIL,
    CBC_FUNARY_FLOOR,
    CBC_FUNARY_LOG10,
    CBC_FUNARY_LOG2,
    CBC_FUNARY_EXP,
    CBC_FUNARY_EXP2,
    CBC_FUNARY_TRUNC,
    CBC_FUNARY_COUNT
} CbcFunaryOp;

typedef enum { CBC_FBIN_ADD, CBC_FBIN_SUB, CBC_FBIN_MUL, CBC_FBIN_DIV, CBC_FBIN_POW, CBC_FBIN_COUNT } CbcFbinOp;

typedef enum {
    CBC_COMMON_ADD,
    CBC_COMMON_SUB,
    CBC_COMMON_MUL,
    CBC_COMMON_AND,
    CBC_COMMON_OR,
    CBC_COMMON_XOR,
    CBC_COMMON_SDIV,
    CBC_COMMON_SREM,
    CBC_COMMON_UDIV,
    CBC_COMMON_UREM,
    CBC_COMMON_LSR,
    CBC_COMMON_ASR,
    CBC_COMMON_LSL,
    CBC_COMMON_POW,
    CBC_COMMON_COUNT
} CbcCommonOp;

typedef enum {
    CBC_CHECKED_ADD,
    CBC_CHECKED_SUB,
    CBC_CHECKED_MUL,
    CBC_CHECKED_DIV,
    CBC_CHECKED_UADD,
    CBC_CHECKED_USUB,
    CBC_CHECKED_UMUL,
    CBC_CHECKED_POW,
    CBC_CHECKED_LSL,
    CBC_CHECKED_LSR,
    CBC_CHECKED_ASR,
    CBC_CHECKED_NEG,
    CBC_CHECKED_COUNT
} CbcCheckedOp;

typedef enum {
    CBC_SATURATING_ADD,
    CBC_SATURATING_SUB,
    CBC_SATURATING_MUL,
    CBC_SATURATING_DIV,
    CBC_SATURATING_MOD,
    CBC_SATURATING_POW,
    CBC_SATURATING_LSL,
    CBC_SATURATING_ASR,
    CBC_SATURATING_UADD,
    CBC_SATURATING_USUB,
    CBC_SATURATING_UMUL,
    CBC_SATURATING_UDIV,
    CBC_SATURATING_UMOD,
    CBC_SATURATING_ULSL,
    CBC_SATURATING_LSR,
    CBC_SATURATING_COUNT
} CbcSaturatingOp;

typedef enum {
    CBC_BRANCH_EQ,
    CBC_BRANCH_NE,
    CBC_BRANCH_GE,
    CBC_BRANCH_GT,
    CBC_BRANCH_LT,
    CBC_BRANCH_LE,
    CBC_BRANCH_UGE,
    CBC_BRANCH_UGT,
    CBC_BRANCH_ULT,
    CBC_BRANCH_ULE,
    CBC_BRANCH_TESTZ,
    CBC_BRANCH_TESTNZ,
    CBC_BRANCH_TESTBIT,
    CBC_BRANCH_TESTNBIT,
    CBC_BRANCH_REQ,
    CBC_BRANCH_RNE,
    CBC_BRANCH_FEQ,
    CBC_BRANCH_FNE,
    CBC_BRANCH_FLT,
    CBC_BRANCH_FNLT,
    CBC_BRANCH_FGT,
    CBC_BRANCH_FNGT,
    CBC_BRANCH_FGE,
    CBC_BRANCH_FNGE,
    CBC_BRANCH_FLE,
    CBC_BRANCH_FNLE,
    CBC_BRANCH_COUNT
} CbcBranchOp;

typedef enum {
    CBC_LOAD_U8,
    CBC_LOAD_U16,
    CBC_LOAD_32,
    CBC_LOAD_LEA,
    CBC_LOAD_S8,
    CBC_LOAD_S16,
    CBC_LOAD_F32,
    CBC_LOAD_F64,
    CBC_LOAD_U8TO64,
    CBC_LOAD_F16,
    CBC_LOAD_U32TO64,
    CBC_LOAD_64,
    CBC_LOAD_S8TO64,
    CBC_LOAD_S16TO64,
    CBC_LOAD_S32TO64,
    CBC_LOAD_REF,
    CBC_LOAD_COUNT
} CbcLoadAccessKind;

typedef enum {
    CBC_STORE_8,
    CBC_STORE_16,
    CBC_STORE_32,
    CBC_STORE_64,
    CBC_STORE_REF,
    CBC_STORE_SPECIAL,
    CBC_STORE_F32,
    CBC_STORE_F64,
    CBC_STORE_F16,
    CBC_STORE_COUNT
} CbcStoreAccessKind;

typedef enum {
    CBC_RETURN_RET32,
    CBC_RETURN_RET64,
    CBC_RETURN_RET_REF,
    CBC_RETURN_FRET16,
    CBC_RETURN_FRET32,
    CBC_RETURN_FRET64,
    CBC_RETURN_COUNT
} CbcReturnOp;

typedef enum {
    CBC_SYMBOL_FLAG_PUBLIC,
    CBC_SYMBOL_FLAG_PRIVATE,
    CBC_SYMBOL_FLAG_PROTECTED,
    CBC_SYMBOL_FLAG_FINAL,
    CBC_SYMBOL_FLAG_ABSTRACT,
    CBC_SYMBOL_FLAG_SEALED,
    CBC_SYMBOL_FLAG_INTERFACE,
    CBC_SYMBOL_FLAG_LAMBDA,
    CBC_SYMBOL_FLAG_RECORD,
    CBC_SYMBOL_FLAG_CJN_AOT,
    CBC_SYMBOL_FLAG_PATCH,
    CBC_SYMBOL_FLAG_ENUM,
    CBC_SYMBOL_FLAG_SRET,
    CBC_SYMBOL_FLAG_VIRTUAL,
    CBC_SYMBOL_FLAG_PKG_INIT,
    CBC_SYMBOL_FLAG_LIT_INIT,
    CBC_SYMBOL_FLAG_HAS_OUTER_TI,
    CBC_SYMBOL_FLAG_STATIC,
    CBC_SYMBOL_FLAG_HAS_THIS_TI,
    CBC_SYMBOL_FLAG_MUT,
    CBC_SYMBOL_FLAG_REC_RECEIVER,
    CBC_SYMBOL_FLAG_REF_RECEIVER,
    CBC_SYMBOL_FLAG_FPRIM_RECEIVER,
    CBC_SYMBOL_FLAG_FOREIGN,
    CBC_SYMBOL_FLAG_PRIM_RECEIVER,
    CBC_SYMBOL_FLAG_HAS_FTVARS,
    CBC_SYMBOL_FLAG_VOLATILE,
    CBC_SYMBOL_FLAGS_TYPE,
    CBC_SYMBOL_FLAGS_METHOD,
    CBC_SYMBOL_FLAGS_METHOD_REF,
    CBC_SYMBOL_FLAGS_FIELD,
    CBC_SYMBOL_ENUM_NOT_ENUM,
    CBC_SYMBOL_ENUM_UNION,
    CBC_SYMBOL_ENUM_OPTION0,
    CBC_SYMBOL_ENUM_OPTION1,
    CBC_SYMBOL_ENUM_PRIMITIVE,
    CBC_SYMBOL_TYPE_NAMED,
    CBC_SYMBOL_TYPE_AOT_NAMED,
    CBC_SYMBOL_TYPE_RECORD,
    CBC_SYMBOL_TYPE_AOT_RECORD,
    CBC_SYMBOL_TYPE_NULLABLE,
    CBC_SYMBOL_TYPE_OPTION,
    CBC_SYMBOL_TYPE_PRIMITIVE_ENUM,
    CBC_SYMBOL_TYPE_UNION_ENUM,
    CBC_SYMBOL_TYPE_ARRAY,
    CBC_SYMBOL_TYPE_TUPLE,
    CBC_SYMBOL_TYPE_PACKED_TUPLE,
    CBC_SYMBOL_TYPE_FUNCTIONAL,
    CBC_SYMBOL_TYPE_VARRAY,
    CBC_SYMBOL_TYPE_CPOINTER,
    CBC_SYMBOL_TYPE_BOX,
    CBC_SYMBOL_TYPE_FST,
    CBC_SYMBOL_TYPE_FUNC_VARIABLE,
    CBC_SYMBOL_TYPE_CLASS_VARIABLE,
    CBC_SYMBOL_FIELD_REF_SINGLE,
    CBC_SYMBOL_FIELD_REF_CONST_INDEX,
    CBC_SYMBOL_FIELD_REF_MULTI,
    CBC_SYMBOL_FIELD_REF_NONE,
    CBC_SYMBOL_CONST_SIGNED,
    CBC_SYMBOL_CONST_UNSIGNED,
    CBC_SYMBOL_AOT_DIRECT_CALL,
    CBC_SYMBOL_AOT_VIRTUAL_CALL,
    CBC_SYMBOL_AOT_INTERFACE_CALL,
    CBC_SYMBOL_AOT_STATIC_FIELD,
    CBC_SYMBOL_AOT_INSTANCE_FIELD,
    CBC_SYMBOL_TYPE_NIL,
    CBC_SYMBOL_TYPE_VOID,
    CBC_SYMBOL_TYPE_UNIT,
    CBC_SYMBOL_TYPE_NOTHING,
    CBC_SYMBOL_TYPE_BOOLEAN,
    CBC_SYMBOL_TYPE_I8,
    CBC_SYMBOL_TYPE_U8,
    CBC_SYMBOL_TYPE_I16,
    CBC_SYMBOL_TYPE_U16,
    CBC_SYMBOL_TYPE_I32,
    CBC_SYMBOL_TYPE_U32,
    CBC_SYMBOL_TYPE_UCHAR32,
    CBC_SYMBOL_TYPE_I64,
    CBC_SYMBOL_TYPE_U64,
    CBC_SYMBOL_TYPE_IADDR,
    CBC_SYMBOL_TYPE_UADDR,
    CBC_SYMBOL_TYPE_BSTRING,
    CBC_SYMBOL_TYPE_F16,
    CBC_SYMBOL_TYPE_F32,
    CBC_SYMBOL_TYPE_F64,
    CBC_SYMBOL_TYPE_VAR_ARG_LABEL,
    CBC_SYMBOL_COUNT
} CbcSymbol;

typedef enum { CBC_SUCCESS, CBC_BAD_ARGUMENT, CBC_EXPRESSION_ERROR, CBC_SEMANTIC_ERROR, CBC_SIZE_LIMIT } CbcStatus;

typedef enum {
    CBC_VALID,
    CBC_INVALID_ARGUMENT,
    CBC_INVALID_RECORD,
    CBC_INVALID_PAIR,
    CBC_UNKNOWN_PROPERTY,
    CBC_DUPLICATE_PROPERTY,
    CBC_MISSING_PROPERTY,
    CBC_INVALID_VALUE,
    CBC_INVALID_INSTRUCTION,
    CBC_INVALID_OPERAND,
    CBC_INVALID_ARITY,
    CBC_INVALID_SELECTOR,
    CBC_INVALID_COMBINATION,
    CBC_DUPLICATE_LABEL,
    CBC_UNBOUND_LABEL,
    CBC_VALIDATION_DEPTH
} CbcValidationStatus;

typedef struct {
    CbcValidationStatus code;
    CbcValue entity;
    CbcValue property;
} CbcValidationError;

typedef void (*CbcWrite)(void* context, void* bytes, size_t size);

typedef struct {
    unsigned char* data;
    uint32_t size;
} CbcBuffer;

#ifdef __cplusplus
extern "C" {
#endif

/* File lifecycle and properties. */

/* Create a file owning all constructed values, code builders, and labels. */
CbcFile* cbc_file_create(void);

/* Release the file and all borrowed handles; NULL is accepted. */
void cbc_file_destroy(CbcFile* file);

/* Snapshot the current file properties and registered definitions. */
CbcValue cbc_file_root(CbcFile* file);

/* Set the version used by subsequent file snapshots. */
void cbc_file_set_file_version(CbcFile* file, uint32_t version);

/* Set the main type name from a NUL-terminated string. */
void cbc_file_set_main_type_name(CbcFile* file, char const* name);

/* Set dependency metadata from a NUL-terminated string. */
void cbc_file_set_deps(CbcFile* file, char const* name);

/* Set AOT dependency metadata from a NUL-terminated string. */
void cbc_file_set_aot_deps(CbcFile* file, char const* name);

/* Set foreign-library metadata from a NUL-terminated string. */
void cbc_file_set_foreign_libs(CbcFile* file, char const* name);

/* Construct and register a type definition in the file. */
void cbc_file_add_type_def(CbcFile* file, CbcValue name, CbcValue super, CbcValue methods, CbcValue fields,
                           CbcValue interfaces, CbcValue arity, CbcValue enum_kind, CbcValue union_fields,
                           CbcValue flags);

/* Construct and register an extension in the file. */
void cbc_file_add_extension(CbcFile* file, CbcValue extended_type, CbcValue methods, CbcValue interfaces,
                            CbcValue arity, CbcValue constraints);

/* Primitive values. */

/* Return semantic none, distinct from an empty list. */
CbcValue cbc_value_none(CbcFile* file);

/* Intern a public semantic symbol in this file. */
CbcValue cbc_value_symbol(CbcFile* file, CbcSymbol symbol);

/* Copy length-delimited text, preserving embedded NUL bytes. */
CbcValue cbc_value_string(CbcFile* file, char const* text, uint32_t size);

/* Intern an unsigned 64-bit integer payload. */
CbcValue cbc_value_integer(CbcFile* file, uint64_t value);

/* Intern a floating-point payload. */
CbcValue cbc_value_float(CbcFile* file, double value);

/* Copy an ordered collection of values from this file. */
CbcValue cbc_value_list(CbcFile* file, CbcValue const* values, uint32_t count);
CbcValue cbc_value_map(CbcFile* file, CbcValue const* entries, uint32_t count);

/* Type signatures. */

/* Construct a type signature with an ordered type-argument list. */
CbcValue cbc_make_typesig(CbcFile* file, CbcSymbol type, CbcValue typeargs);

/* Construct a named type signature and its type arguments. */
CbcValue cbc_make_named_typesig(CbcFile* file, CbcSymbol kind, CbcValue name, CbcValue typeargs);

/* Construct a function signature from argument and result types. */
CbcValue cbc_make_functional_typesig(CbcFile* file, CbcValue args, CbcValue result);

/* Construct a type signature wrapping one component type. */
CbcValue cbc_make_unary_typesig(CbcFile* file, CbcSymbol kind, CbcValue signature);

/* Construct a fixed-length array signature from type and length values. */
CbcValue cbc_make_varray_typesig(CbcFile* file, CbcValue signature, CbcValue length);

/* Construct a class or function type-variable reference. */
CbcValue cbc_make_type_variable(CbcFile* file, CbcSymbol kind, CbcValue id);

/* Definitions and method bodies. */

/* Construct a detached type definition without registering it. */
CbcValue cbc_make_type_def(CbcFile* file, CbcValue name, CbcValue super, CbcValue methods, CbcValue fields,
                           CbcValue interfaces, CbcValue arity, CbcValue enum_kind, CbcValue union_fields,
                           CbcValue flags);

/* Construct a method definition with signature, code, and source metadata. */
CbcValue cbc_make_method_def(CbcFile* file, CbcValue name, CbcValue type_name, CbcValue signature, CbcValue code,
                             CbcValue flags, CbcValue source_full_name, CbcValue source_file_name,
                             CbcValue linkage_name, CbcValue generic_parameters);

/* Construct a field definition with flags and an optional constant. */
CbcValue cbc_make_field_def(CbcFile* file, CbcValue name, CbcValue field_type, CbcValue flags, CbcValue constant);

/* Construct a method body with empty exceptions and code metadata. */
CbcValue cbc_make_method_code(CbcFile* file, CbcValue segment, CbcValue untyped_stack_slots, CbcValue nonvol_i_regs,
                              CbcValue nonvol_f_regs, CbcValue max_callee_stack_args, CbcValue native_calls,
                              CbcValue stack_allocated_types, CbcValue variable_size_types);

/* Construct a method body with explicit exceptions and code metadata. */
CbcValue cbc_make_method_code_with_metadata(CbcFile* file, CbcValue segment, CbcValue untyped_stack_slots,
                                            CbcValue nonvol_i_regs, CbcValue nonvol_f_regs,
                                            CbcValue max_callee_stack_args, CbcValue native_calls,
                                            CbcValue stack_allocated_types, CbcValue variable_size_types,
                                            CbcValue exceptions, CbcValue metadata);

/* Method and field references. */

/* Construct a method reference with optional AOT and type-variable data. */
CbcValue cbc_make_method_ref(CbcFile* file, CbcValue refType, CbcValue name, CbcValue signature, CbcValue flags,
                             CbcValue aot_data, CbcValue typevars);

/* Construct a named field reference within a declaring type. */
CbcValue cbc_make_field_ref_single(CbcFile* file, CbcValue refType, CbcValue name, CbcValue fieldType,
                                   CbcValue aot_data);

/* Construct a field reference using a constant index value. */
CbcValue cbc_make_field_ref_const_index(CbcFile* file, CbcValue refType, CbcValue idx, CbcValue fieldType);

/* Construct a composed field reference from an ordered reference list. */
CbcValue cbc_make_field_ref_multi(CbcFile* file, CbcValue list);

/* Construct a type-only field reference without a field path. */
CbcValue cbc_make_field_ref_none(CbcFile* file, CbcValue signature);

/* AOT data. */

/* Describe a direct AOT call using its linkage-name value. */
CbcValue cbc_make_aot_direct_call(CbcFile* file, CbcValue linkageName);

/* Describe an AOT virtual call using virtual and extension numbers. */
CbcValue cbc_make_aot_virtual_call(CbcFile* file, CbcValue virtual_number, CbcValue extension_number);

/* Describe an AOT interface call using its numeric identifier value. */
CbcValue cbc_make_aot_interface_call(CbcFile* file, CbcValue inum);

/* Describe a static AOT field using its linkage-name value. */
CbcValue cbc_make_aot_static_field(CbcFile* file, CbcValue linkageName);

/* Describe an instance AOT field using its ordinal value. */
CbcValue cbc_make_aot_instance_field_aot(CbcFile* file, CbcValue ordinal);

/* Associate AOT data with an index value. */
CbcValue cbc_make_indexed_aot_data(CbcFile* file, CbcValue index, CbcValue aot_data);

/* Constants and literal data. */

/* Construct a signed or unsigned constant from its 64-bit payload. */
CbcValue cbc_make_constant(CbcFile* file, CbcSymbol kind, uint64_t value);

/* Wrap a string value as a semantic string literal. */
CbcValue cbc_make_string_literal(CbcFile* file, CbcValue string);

/* Copy raw bytes into a semantic data record. */
CbcValue cbc_make_raw_data(CbcFile* file, uint8_t const* bytes, uint32_t count);

/* Code builders and labels. */

/* Create a file-owned instruction builder with its own label scope. */
CbcCode* cbc_code_create(CbcFile* file);

/* Reset the builder and expire labels without invalidating snapshots. */
void cbc_code_clear(CbcCode* code);

/* Count builder entries, including label bindings. */
uint32_t cbc_code_instruction_count(CbcCode const* code);

/* Snapshot the segment without clearing the builder. */
CbcValue cbc_code_finish(CbcCode const* code);

/* Create a segment-owned label with a file-unique private name. */
CbcLabel const* cbc_code_new_label(CbcCode* code);

/* Bind an owned label at the current instruction position. */
void cbc_code_bind_label(CbcCode* code, CbcLabel const* label);

/* Exception and runtime maps. */

/* Describe a protected interval and handler using owned labels. */
CbcValue cbc_code_exception_region(CbcCode* code, CbcLabel const* start, CbcLabel const* end, CbcLabel const* target);

/* Describe optional position metadata; CBC_INVALID_VALUE_HANDLE omits a field. */
CbcValue cbc_code_metadata(CbcCode* code, CbcLabel const* position, CbcValue live_refs_mask, CbcValue live_refs_slots,
                           CbcValue live_stack_mask, CbcValue live_stack_slots, CbcValue derived_pointers,
                           CbcValue source_line);

/* Describe derived-pointer resources; slots use resource IDs 14+n. */
CbcValue cbc_make_derived_pointer(CbcFile* file, uint32_t base, uint32_t derived);

/* Compound operand helpers. */

/* Construct a tagged integer-register operand for compound payloads. */
CbcValue cbc_make_ireg(CbcFile* file, uint32_t number);

/* Construct a tagged floating-register operand for compound payloads. */
CbcValue cbc_make_freg(CbcFile* file, uint32_t number);

/* Construct a tagged untyped-slot operand for compound payloads. */
CbcValue cbc_make_untyped_slot(CbcFile* file, uint32_t number);

/* Wrap a field reference for use inside a location payload. */
CbcValue cbc_make_field_operand(CbcFile* file, CbcValue reference);

/* Construct a tagged signed immediate for compound payloads. */
CbcValue cbc_make_int_immediate(CbcFile* file, int64_t value);

/* Validation and generation. */

CbcStatus cbc_file_validate(CbcFile const* file, CbcValue root, CbcValidationError* error);
void cbc_file_print(CbcFile const* file, CbcValue root, CbcWrite write, void* context);
CbcStatus cbc_generate(CbcFile* file, CbcValue root, CbcBuffer* result);

/* Free and zero generated output; NULL and repeated release are accepted. */
void cbc_buffer_release(CbcBuffer* buffer);

/* Instruction emitters. */
void cbc_code_emit_mov(CbcCode* code, CbcWidth integer_width, uint32_t ireg1, uint32_t ireg2);
void cbc_code_emit_fmov(CbcCode* code, CbcWidth float_width, uint32_t freg1, uint32_t freg2);
void cbc_code_emit_i2f(CbcCode* code, CbcWidth float_width, uint32_t freg1, uint32_t ireg2);
void cbc_code_emit_f2i(CbcCode* code, CbcWidth float_width, uint32_t ireg1, uint32_t freg2);
void cbc_code_emit_movi(CbcCode* code, CbcWidth integer_width, uint32_t ireg1, int64_t value2);
void cbc_code_emit_fmovi(CbcCode* code, CbcWidth float_width, uint32_t freg1, double value2);
void cbc_code_emit_fbin(CbcCode* code, CbcFbinOp fbin_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3,
                        uint32_t freg4);
void cbc_code_emit_funary(CbcCode* code, CbcFunaryOp funary_op, CbcWidth float_width, uint32_t freg2, uint32_t freg3);
void cbc_code_emit_fpowi(CbcCode* code, CbcWidth float_width, uint32_t freg1, uint32_t freg2, uint32_t ireg3);
void cbc_code_emit_common(CbcCode* code, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2, uint32_t ireg3,
                          uint32_t ireg4);
void cbc_code_emit_commoni(CbcCode* code, CbcCommonOp common_op, CbcWidth integer_width, uint32_t ireg2, uint32_t ireg3,
                           int64_t value4);
void cbc_code_emit_checked(CbcCode* code, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                           uint32_t ireg3, uint32_t ireg4);
void cbc_code_emit_checkedi(CbcCode* code, CbcCheckedOp checked_op, CbcWidth arithmetic_width, uint32_t ireg2,
                            uint32_t ireg3, int64_t value4);
void cbc_code_emit_saturating(CbcCode* code, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                              uint32_t ireg3, uint32_t ireg4);
void cbc_code_emit_saturatingi(CbcCode* code, CbcSaturatingOp saturating_op, CbcWidth arithmetic_width, uint32_t ireg2,
                               uint32_t ireg3, int64_t value4);
void cbc_code_emit_cast_ireg_ireg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                  uint32_t ireg3);
void cbc_code_emit_cast_freg_ireg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                                  uint32_t ireg3);
void cbc_code_emit_cast_ireg_freg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                  uint32_t freg3);
void cbc_code_emit_cast_freg_freg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t freg2,
                                  uint32_t freg3);
void cbc_code_emit_checked_cast_ireg_ireg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                          uint32_t ireg3);
void cbc_code_emit_checked_cast_ireg_freg(CbcCode* code, CbcCastType cast_from, CbcCastType cast_to, uint32_t ireg2,
                                          uint32_t freg3);
void cbc_code_emit_bcc32_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                              CbcLabel const* target3);
void cbc_code_emit_bcc32_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                              CbcLabel const* target3);
void cbc_code_emit_scc32_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3);
void cbc_code_emit_scc32_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3);
void cbc_code_emit_bcc32i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2,
                          CbcLabel const* target3);
void cbc_code_emit_scc32i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3);
void cbc_code_emit_bcc64_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2,
                              CbcLabel const* target3);
void cbc_code_emit_bcc64_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2,
                              CbcLabel const* target3);
void cbc_code_emit_scc64_ireg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3);
void cbc_code_emit_scc64_freg(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3);
void cbc_code_emit_bcc64i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, int64_t value2,
                          CbcLabel const* target3);
void cbc_code_emit_scc64i(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t ireg2, int64_t value3);
void cbc_code_emit_bcc16(CbcCode* code, CbcBranchOp branch_op, uint32_t freg1, uint32_t freg2, CbcLabel const* target3);
void cbc_code_emit_scc16(CbcCode* code, CbcBranchOp branch_op, uint32_t ireg1, uint32_t freg2, uint32_t freg3);
void cbc_code_emit_load_array_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1, uint32_t ireg2,
                                   uint32_t ireg3);
void cbc_code_emit_load_array_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1, uint32_t ireg2,
                                   uint32_t ireg3);
void cbc_code_emit_load_raw_memory_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                        uint32_t ireg2, int64_t value3);
void cbc_code_emit_load_raw_memory_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                        uint32_t ireg2, int64_t value3);
void cbc_code_emit_load_tail_param_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1,
                                        uint32_t ireg2, int64_t value3);
void cbc_code_emit_load_tail_param_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1,
                                        uint32_t ireg2, int64_t value3);
void cbc_code_emit_load_untyped_ireg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t ireg1, uint32_t slot2);
void cbc_code_emit_load_untyped_freg(CbcCode* code, CbcLoadAccessKind load_access_kind, uint32_t freg1, uint32_t slot2);
void cbc_code_emit_store_array_ireg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t ireg1, uint32_t ireg2,
                                    uint32_t ireg3);
void cbc_code_emit_store_array_freg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t freg1, uint32_t ireg2,
                                    uint32_t ireg3);
void cbc_code_emit_store_raw_memory_ireg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                         uint32_t ireg2, int64_t value3);
void cbc_code_emit_store_raw_memory_freg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                         uint32_t ireg2, int64_t value3);
void cbc_code_emit_store_untyped_ireg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t ireg1,
                                      uint32_t slot2);
void cbc_code_emit_store_untyped_freg(CbcCode* code, CbcStoreAccessKind store_access_kind, uint32_t freg1,
                                      uint32_t slot2);
void cbc_code_emit_return_ireg(CbcCode* code, CbcReturnOp return_op, uint32_t ireg1);
void cbc_code_emit_return_freg(CbcCode* code, CbcReturnOp return_op, uint32_t freg1);
void cbc_code_emit_nop(CbcCode* code);
void cbc_code_emit_mov_ref(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_mov_bp_local(CbcCode* code, uint32_t ireg0);
void cbc_code_emit_mov_bp(CbcCode* code, uint32_t ireg0);
void cbc_code_emit_jump(CbcCode* code, CbcLabel const* target0);
void cbc_code_emit_null_check(CbcCode* code, uint32_t ireg0);
void cbc_code_emit_divisor_check(CbcCode* code, uint32_t ireg0);
void cbc_code_emit_catch(CbcCode* code, uint32_t ireg0);
void cbc_code_emit_throw(CbcCode* code, uint32_t ireg0);
void cbc_code_emit_spawn(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_spawn_future(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_new_obj(CbcCode* code, CbcValue signature0);
void cbc_code_emit_new_obj_generic(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_new_closure(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_new_closure_generic(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_load_type_info_sig(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_load_type_info_generic(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_type_arg(CbcCode* code, uint32_t ireg0, int64_t value1, uint32_t ireg2);
void cbc_code_emit_box_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_box_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_box_rec(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_box_typed(CbcCode* code, uint32_t slot0, uint32_t ireg1);
void cbc_code_emit_box_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_code_emit_box_typed_generic(CbcCode* code, uint32_t slot0, uint32_t ireg1, uint32_t ireg2);
void cbc_code_emit_unbox_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_unbox_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_unbox_rec(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_unbox_typed(CbcCode* code, uint32_t slot0, uint32_t ireg1);
void cbc_code_emit_offset(CbcCode* code, uint32_t ireg0, CbcValue field1, uint32_t ireg2);
void cbc_code_emit_add_offset(CbcCode* code, uint32_t ireg0, CbcValue field1, uint32_t ireg2);
void cbc_code_emit_tag_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue signature3);
void cbc_code_emit_payload_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue type_infos2,
                                   CbcValue signature3);
void cbc_code_emit_new_none_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue signature3);
void cbc_code_emit_new_some_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue type_infos2,
                                    CbcValue signature3);
void cbc_code_emit_assign_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_code_emit_instance_of_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_code_emit_call_direct(CbcCode* code, CbcValue method0, CbcValue arguments1);
void cbc_code_emit_call_virt(CbcCode* code, CbcValue method0, CbcValue arguments1);
void cbc_code_emit_call_interf(CbcCode* code, CbcValue method0, CbcValue arguments1);
void cbc_code_emit_call_interf_generic(CbcCode* code, CbcValue method0, CbcValue arguments1);
void cbc_code_emit_call_closure(CbcCode* code, CbcValue signature0, CbcValue arguments1);
void cbc_code_emit_call_closure_generic(CbcCode* code, CbcValue signature0, CbcValue arguments1);
void cbc_code_emit_prepare_record(CbcCode* code, uint32_t slot0);
void cbc_code_emit_type_size_sig(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_type_align_sig(CbcCode* code, uint32_t ireg0, CbcValue signature1);
void cbc_code_emit_type_size(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_type_align(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_load_stack_rec(CbcCode* code, uint32_t ireg0, uint32_t slot1);
void cbc_code_emit_new_array(CbcCode* code, CbcValue signature0);
void cbc_code_emit_new_array_generic(CbcCode* code, uint32_t ireg0);
void cbc_code_emit_load_type_info_obj(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_instance_of(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_gc_point(CbcCode* code);
void cbc_code_emit_init_string(CbcCode* code, uint32_t slot0, CbcValue string1);
void cbc_code_emit_array_length(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_array_index_check(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_store_untyped_imm(CbcCode* code, int64_t value0, uint32_t slot1);
void cbc_code_emit_bfx(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue bitfield2);
void cbc_code_emit_atomic_load(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_atomic_store(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_cas(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2, uint32_t ireg3);
void cbc_code_emit_lea(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_lea_static(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_lea_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_lea_box(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_copy(CbcCode* code, CbcValue location0, CbcValue location1, CbcValue signature2);
void cbc_code_emit_copy_generic(CbcCode* code, CbcValue location0, CbcValue location1, uint32_t ireg2);
void cbc_code_emit_index(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue signature3);
void cbc_code_emit_index_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, uint32_t ireg3);
void cbc_code_emit_const_index_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, int64_t value2, uint32_t ireg3);
void cbc_code_emit_zero_value_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1);
void cbc_code_emit_zero_value_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1);
void cbc_code_emit_lea_cforeign(CbcCode* code, uint32_t ireg0, CbcValue method1);
void cbc_code_emit_call_indirect(CbcCode* code, uint32_t ireg0, CbcValue method1, CbcValue arguments2);
void cbc_code_emit_atomic_swap(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_atomic_fetch_add(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_atomic_fetch_sub(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_atomic_fetch_and(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_atomic_fetch_or(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_atomic_fetch_xor(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_ld_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_ld_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_ld_static_ireg(CbcCode* code, uint32_t ireg0, CbcValue field1);
void cbc_code_emit_ld_static_freg(CbcCode* code, uint32_t freg0, CbcValue field1);
void cbc_code_emit_ld_typed_ireg(CbcCode* code, uint32_t ireg0, uint32_t slot1, CbcValue field2);
void cbc_code_emit_ld_typed_freg(CbcCode* code, uint32_t freg0, uint32_t slot1, CbcValue field2);
void cbc_code_emit_ld_derived_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_ld_derived_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_ld_generic_ireg(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_ld_generic_freg(CbcCode* code, uint32_t freg0, CbcValue location1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_st_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_st_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, CbcValue field2);
void cbc_code_emit_st_static_ireg(CbcCode* code, uint32_t ireg0, CbcValue field1);
void cbc_code_emit_st_static_freg(CbcCode* code, uint32_t freg0, CbcValue field1);
void cbc_code_emit_st_typed_ireg(CbcCode* code, uint32_t ireg0, uint32_t slot1, CbcValue field2);
void cbc_code_emit_st_typed_freg(CbcCode* code, uint32_t freg0, uint32_t slot1, CbcValue field2);
void cbc_code_emit_st_derived_ireg(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_st_derived_freg(CbcCode* code, uint32_t freg0, uint32_t ireg1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_st_generic_ireg(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_st_generic_freg(CbcCode* code, uint32_t freg0, CbcValue location1, uint32_t ireg2, CbcValue field3);
void cbc_code_emit_copy_local(CbcCode* code, uint32_t ireg0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_copy_local_generic(CbcCode* code, uint32_t ireg0, uint32_t ireg1, uint32_t ireg2);
void cbc_code_emit_copy_from_local(CbcCode* code, CbcValue location0, uint32_t ireg1, CbcValue signature2);
void cbc_code_emit_copy_from_local_generic(CbcCode* code, CbcValue location0, uint32_t ireg1, uint32_t ireg2);
void cbc_code_emit_copy_to_local(CbcCode* code, uint32_t ireg0, CbcValue location1, CbcValue signature2);
void cbc_code_emit_copy_to_local_generic(CbcCode* code, uint32_t ireg0, CbcValue location1, uint32_t ireg2);
void cbc_code_emit_copy_type_slot(CbcCode* code, uint32_t slot0, uint32_t slot1);
void cbc_code_emit_copy_type_slot_generic(CbcCode* code, uint32_t slot0, uint32_t slot1, uint32_t ireg2);
void cbc_code_emit_copy_from_type_slot(CbcCode* code, CbcValue location0, uint32_t slot1);
void cbc_code_emit_copy_from_type_slot_generic(CbcCode* code, CbcValue location0, uint32_t slot1, uint32_t ireg2);
void cbc_code_emit_copy_to_type_slot(CbcCode* code, uint32_t slot0, CbcValue location1);
void cbc_code_emit_copy_to_type_slot_generic(CbcCode* code, uint32_t slot0, CbcValue location1, uint32_t ireg2);

#ifdef __cplusplus
}
#endif
#endif
