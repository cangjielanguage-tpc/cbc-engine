#ifndef CBC_BINARY_INTERNAL_H
#define CBC_BINARY_INTERNAL_H

#include "cbc.h"
#include "cbc_instructions.h"
#include "expressions.h"
#include <stddef.h>
#include <stdint.h>

// Missing logical table handle; distinct from every assigned ID.
#define CBC_BINARY_NO_ID UINT32_MAX

// Semantic table categories, also used to identify physical sections.
typedef enum {
    CBC_BINARY_STRINGS,
    CBC_BINARY_TYPES,
    CBC_BINARY_METHOD_REFS,
    CBC_BINARY_FIELD_REFS,
    CBC_BINARY_CODE,
    CBC_BINARY_METHOD_DEFS,
    CBC_BINARY_FIELD_DEFS,
    CBC_BINARY_TYPE_DEFS,
    CBC_BINARY_EXTENSIONS,
    CBC_BINARY_TABLE_COUNT
} CbcBinaryTableKind;

// CBC version 1 wire constants. Attribute tags are local to their entry kind.
enum {
    CBC_BINARY_VERSION = 1,
    CBC_BINARY_HEADER_SIZE = 37,
    CBC_BINARY_BUILTIN_COUNT = 21,
    CBC_BINARY_REGION = 0,
    CBC_BINARY_INFO_ALIGNMENT = 4,
    CBC_BINARY_ATTRIBUTE_END = 0,
    CBC_BINARY_ATTRIBUTE_INTERFACES = 1,
    CBC_BINARY_ATTRIBUTE_CODE = 1,
    CBC_BINARY_ATTRIBUTE_SOURCE_NAME = 2,
    CBC_BINARY_ATTRIBUTE_SOURCE_FILE = 3,
    CBC_BINARY_ATTRIBUTE_LINKAGE = 4,
    CBC_BINARY_ATTRIBUTE_ARITY = 5,
    CBC_BINARY_ATTRIBUTE_UNION = 6,
    CBC_BINARY_ATTRIBUTE_OPTION0 = 7,
    CBC_BINARY_ATTRIBUTE_OPTION1 = 8,
    CBC_BINARY_ATTRIBUTE_PRIMITIVE_ENUM = 9,
    CBC_BINARY_ATTRIBUTE_BOUNDS = 10
};

// Wire signature tags, not semantic expression tags or physical type IDs.
typedef enum {
    CBC_SIGNATURE_NAMED = 1,
    CBC_SIGNATURE_AOT_NAMED = 2,
    CBC_SIGNATURE_ARRAY = 3,
    CBC_SIGNATURE_VARRAY = 4,
    CBC_SIGNATURE_CPOINTER = 6,
    CBC_SIGNATURE_FUNC_VARIABLE = 7,
    CBC_SIGNATURE_CLASS_VARIABLE = 8,
    CBC_SIGNATURE_GENERIC_RECORD = 9,
    CBC_SIGNATURE_GENERIC_NAMED = 10,
    CBC_SIGNATURE_NULLABLE = 11,
    CBC_SIGNATURE_FUNCTIONAL = 12,
    CBC_SIGNATURE_RECORD = 13,
    CBC_SIGNATURE_AOT_RECORD = 14,
    CBC_SIGNATURE_GENERIC_AOT_NAMED = 16,
    CBC_SIGNATURE_GENERIC_AOT_RECORD = 17,
    CBC_SIGNATURE_TUPLE = 18,
    CBC_SIGNATURE_BOX = 19,
    CBC_SIGNATURE_FST = 20,
    CBC_SIGNATURE_OPTION = 21,
    CBC_SIGNATURE_UNION_ENUM = 22,
    CBC_SIGNATURE_PRIMITIVE_ENUM = 23,
    CBC_SIGNATURE_PACKED_TUPLE = 24
} CbcBinarySignature;

// One shared wrapper per reachable interned entity, retaining its original source.
// Tagged-node children flatten property pairs into tagged values; sequences retain order.
// kind is the expression kind; tag is the classified entry tag or TAG_COUNT.
typedef struct CbcBinaryNode CbcBinaryNode;

typedef struct {
    unsigned tag;
    CbcBinaryNode const* node;
} CbcBinaryChild;

struct CbcBinaryNode {
    Entity source;
    unsigned tag;
    Tag kind;
    uint32_t child_count;
    CbcBinaryChild* children;
    Expression value;
};

// Table positions are logical handles, independent of physical offsets and type IDs.
typedef struct {
    EntityBuffer entities;
} CbcBinaryTable;

typedef struct {
    uint32_t id;
    uint16_t table;
} CbcBinaryIdentity;

enum {
    CBC_BINARY_INSTRUCTION_BASE = TAG_COUNT + 1,
    CBC_BINARY_OPERAND_BASE = CBC_BINARY_INSTRUCTION_BASE + CBC_INSTR_COUNT,
    CBC_BINARY_CLASSIFICATION_COUNT = CBC_BINARY_OPERAND_BASE + CBC_OPERAND_COUNT
};

// Borrows universe; wrappers and lookup arrays live in arena.
// classifications stores symbol ordinal + 1, or instruction/operand base + ordinal.
// Zero is unclassified; the three numeric ranges and name catalogs are disjoint.
// identities and tables are populated only by model_build, not view_build.
typedef struct {
    ExprUniverse const* universe;
    Arena* arena;
    uint16_t* classifications;
    CbcBinaryNode** nodes;
    CbcBinaryIdentity* identities;
    uint32_t entity_count;
    CbcBinaryTable tables[CBC_BINARY_TABLE_COUNT];
    Entity root;
    Entity error_entity;
    char const* error;
} CbcBinaryModel;

static inline unsigned cbc_binary_classification(CbcBinaryModel const* model, Entity entity, unsigned base,
                                                 unsigned count) {
    if (!model->classifications || entity >= model->entity_count) {
        return count;
    }
    unsigned classification = model->classifications[entity];
    if (classification < base || classification >= base + count) {
        return count;
    }
    return classification - base;
}

static inline unsigned cbc_binary_model_symbol(CbcBinaryModel const* model, Entity entity) {
    return cbc_binary_classification(model, entity, 1, TAG_COUNT);
}

static inline unsigned cbc_binary_model_instruction(CbcBinaryModel const* model, Entity entity) {
    return cbc_binary_classification(model, entity, CBC_BINARY_INSTRUCTION_BASE, CBC_INSTR_COUNT);
}

static inline unsigned cbc_binary_model_operand(CbcBinaryModel const* model, Entity entity) {
    return cbc_binary_classification(model, entity, CBC_BINARY_OPERAND_BASE, CBC_OPERAND_COUNT);
}

// Bounded output cursor. NULL data counts bytes without emitting them.
// Failure is sticky until cursor_init; counting obeys the same capacity limit.
typedef struct {
    unsigned char* data;
    uint32_t capacity;
    uint32_t position;
    int failed;
} CbcBinaryCursor;

// Counted strings preserve embedded NUL bytes; offsets are section-local.
typedef struct {
    uint32_t* offsets;
    uint32_t count;
    uint32_t size;
} CbcBinaryStrings;

// Maps logical handles to wire IDs, with builtin IDs first.
// Offsets are section-local; pool_base is the planned start in the wire pool.
typedef struct {
    int assigned;
    uint32_t* logical_to_physical;
    uint32_t* offsets;
    uint32_t signature_count;
    uint32_t size;
    uint32_t pool_base;
} CbcBinaryTypes;

// Contiguous physical section with local entry offsets and optional size arrays.
typedef struct {
    CbcBinaryTableKind kind;
    uint32_t file_position;
    uint32_t size;
    uint32_t count;
    int planned;
    uint32_t* offsets;
    uint32_t* sizes;
} CbcBinarySection;

// A section-local address, converted to the required wire base when written.
typedef struct {
    CbcBinaryTableKind section;
    uint32_t offset;
} CbcBinaryLocation;

typedef enum { CBC_BINARY_FILE_RELATIVE, CBC_BINARY_POOL_RELATIVE, CBC_BINARY_SECTION_RELATIVE } CbcBinaryOffsetBase;

// Per-file plan and first diagnostic. arena owns persistent planning data;
// scratch holds temporary method/index data. Tuple arrays describe synthetic signatures.
typedef struct {
    CbcBinaryModel model;
    CbcBinaryStrings strings;
    CbcBinaryTypes types;
    Arena arena;
    Arena scratch;
    CbcBinarySection sections[CBC_BINARY_TABLE_COUNT];
    int ids_ready;
    uint32_t* tuple_ids;
    uint32_t* tuple_offsets;
    uint32_t tuple_count;
    uint32_t pool_size;
    uint32_t file_size;
    char const* error;
    Entity error_entity;
} CbcBinaryLayout;

// Decoded instruction with source entities and numeric operands/selectors.
typedef struct {
    CbcInstruction kind;
    Entity source;
    Entity operands[CBC_MAX_INSTRUCTION_OPERANDS];
    uint64_t numbers[CBC_MAX_INSTRUCTION_OPERANDS];
} CbcBinaryOperation;

#ifdef __cplusplus
extern "C" {
#endif

// Borrow the file's semantic universe; its lifetime remains owned by file.
ExprUniverse const* cbc_file_universe(CbcFile const* file);

// Build the reachable wrapper graph for any root, without assigning table handles.
// Builders return 1 on success, 0 with model error details on failure.
int cbc_binary_view_build(CbcBinaryModel* model, ExprUniverse const* universe, Entity root, Arena* arena);
// Require a file root, build its view, and assign logical handles including strings.
int cbc_binary_model_build(CbcBinaryModel* model, ExprUniverse const* universe, Entity root, Arena* arena);
// Return NULL for absent/unreachable entities; entry also requires a recognized entry.
CbcBinaryNode const* cbc_binary_node(CbcBinaryModel const* model, Entity entity);
CbcBinaryNode const* cbc_binary_tagged_node(CbcBinaryModel const* model, Entity entity);
// Short linear property scan; missing properties return ILLEGAL_ENTITY.
Entity cbc_binary_property(CbcBinaryNode const* entry, unsigned tag);
// Missing/non-list nodes count as zero; missing/out-of-range children are ILLEGAL_ENTITY.
uint32_t cbc_binary_count(CbcBinaryModel const* model, Entity entity);
Entity cbc_binary_child(CbcBinaryModel const* model, Entity entity, uint32_t index);
// Return the category's logical handle, or CBC_BINARY_NO_ID if not registered there.
uint32_t cbc_binary_id(CbcBinaryModel const* model, CbcBinaryTableKind table, Entity entity);

// Cursor writers return 1 on success and 0 on sticky failure.
void cbc_binary_cursor_init(CbcBinaryCursor* cursor, unsigned char* data, uint32_t capacity);
int cbc_binary_bytes(CbcBinaryCursor* cursor, void const* data, uint32_t size);
// Emit the low width bytes little-endian, allowing truncation; width must be at most 8.
int cbc_binary_fixed(CbcBinaryCursor* cursor, uint64_t value, unsigned width);
int cbc_binary_uleb(CbcBinaryCursor* cursor, uint64_t value);
int cbc_binary_sleb(CbcBinaryCursor* cursor, int64_t value);
// Pack high then low, rejecting values outside 0..15.
int cbc_binary_nibbles(CbcBinaryCursor* cursor, unsigned high, unsigned low);
// Checked unsigned fixed-width writes; overflow sets cursor failure.
void put_w8(CbcBinaryCursor* cursor, uint64_t value);
void put_w16(CbcBinaryCursor* cursor, uint64_t value);
void put_w32(CbcBinaryCursor* cursor, uint64_t value);
void put_uleb(CbcBinaryCursor* cursor, uint64_t value);
void put_sleb(CbcBinaryCursor* cursor, int64_t value);

// Plan strings before types; emitters reproduce the plan into counting or output cursors.
// Planning arrays belong to arena. Lookup and codec functions return 1 on success, 0 on failure.
int cbc_binary_strings_plan(CbcBinaryModel const* model, CbcBinaryStrings* strings, Arena* arena);
int cbc_binary_strings_emit(CbcBinaryModel const* model, CbcBinaryStrings const* strings, CbcBinaryCursor* cursor);
int cbc_binary_string_offset(CbcBinaryModel const* model, CbcBinaryStrings const* strings, Entity entity,
                             uint32_t* offset);
// Assign physical type IDs before planning entries that reference them.
int cbc_binary_types_assign(CbcBinaryModel const* model, CbcBinaryTypes* types, Arena* arena);
int cbc_binary_type_id(CbcBinaryModel const* model, CbcBinaryTypes const* types, Entity entity, uint32_t* id);
int cbc_binary_types_plan(CbcBinaryModel const* model, CbcBinaryStrings const* strings, CbcBinaryTypes* types,
                          uint32_t pool_base);
int cbc_binary_types_emit(CbcBinaryModel const* model, CbcBinaryStrings const* strings, CbcBinaryTypes const* types,
                          CbcBinaryCursor* cursor);

// Layout lookups assume validated semantic fields. Missing fields are ILLEGAL_ENTITY,
// missing numbers are zero, and unclassified symbols are TAG_COUNT.
Entity cbc_binary_field(CbcBinaryLayout const* layout, Entity entity, unsigned property);
uint64_t cbc_binary_number(CbcBinaryLayout const* layout, Entity entity, unsigned property);
unsigned cbc_binary_symbol(CbcBinaryLayout const* layout, Entity entity);
// Test optional absence (missing or semantic none), not required literal text.
int cbc_binary_absent(CbcBinaryLayout const* layout, Entity entity);
// Retain the first diagnostic and its source entity; always return 0.
int cbc_binary_fail(CbcBinaryLayout* layout, Entity entity, char const* message);
int cbc_binary_has_flag(CbcBinaryLayout const* layout, Entity entity, unsigned flag);

// Write a physical type ID or the specified member-reference ID as ULEB.
void cbc_binary_type_reference(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity);
void cbc_binary_method_reference(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity);
void cbc_binary_field_reference(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity);
// Convert a planned local address, checking section bounds and arithmetic overflow.
// The wire pool begins immediately after the fixed header.
int cbc_binary_location_offset(CbcBinaryLayout const* layout, CbcBinaryLocation location, CbcBinaryOffsetBase base,
                               uint32_t* offset);
// Resolve a definition handle through its section plan to a pool-relative offset.
int cbc_binary_entry_offset(CbcBinaryLayout* layout, Entity entity, CbcBinaryTableKind kind, uint32_t* offset);

// Writers require validated fields, assigned handles and planned dependencies.
// Resource/layout failures are sticky on the cursor; semantic invariants are asserted.
void cbc_binary_entry_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, CbcBinaryTableKind kind, Entity entity);
// Measure instructions, resolve labels, and write code/metadata using layout scratch.
void cbc_binary_code_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity entity);
void cbc_binary_operation(CbcBinaryLayout* layout, Entity entity, CbcBinaryOperation* operation);
// Write wide branches with displacement relative to the instruction end.
void cbc_binary_instruction_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, CbcBinaryOperation const* operation,
                                  int64_t displacement);
// Write a hash-bucket member index. Negative selection includes all members;
// otherwise select members whose flag presence equals selection (0 or 1).
void cbc_binary_index_write(CbcBinaryLayout* layout, CbcBinaryCursor* cursor, Entity sequence, CbcBinaryTableKind kind,
                            unsigned flag, int selection);

#ifdef __cplusplus
}
#endif
#endif
