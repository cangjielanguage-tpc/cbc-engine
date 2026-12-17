#include "cbc_selectors.h"
#include <string.h>

static int text_equals(struct ExprString const* text, char const* name) {
    return text->size == strlen(name) && memcmp(text->string, name, text->size) == 0;
}

static CbcSelector const branches[] = {
    {"EQ",       .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"NE",       .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"GE",       .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"GT",       .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LT",       .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LE",       .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"UGE",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"UGT",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ULT",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ULE",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"TESTZ",    .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"TESTNZ",   .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"TESTBIT",  .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"TESTNBIT", .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"REQ",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_REFERENCE_COMPARISON},
    {"RNE",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_IREG, .immediate = 0, .category = CBC_SELECTOR_REFERENCE_COMPARISON},
    {"FEQ",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FNE",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FLT",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FNLT",     .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FGT",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FNGT",     .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FGE",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FNGE",     .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FLE",      .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
    {"FNLE",     .destination = CBC_OPERAND_NONE, .source = CBC_OPERAND_FREG, .immediate = 0, .category = CBC_SELECTOR_FLOAT_COMPARISON},
};

static CbcSelector const loads[] = {
    {"LD_U8",      .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_U16",     .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_32",      .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_LEA",     .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_S8",      .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_S16",     .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_F32",     .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_F64",     .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_U8TO64",  .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_F16",     .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_U32TO64", .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_64",      .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_S8TO64",  .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_S16TO64", .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_S32TO64", .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"LD_REF",     .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
};

static CbcSelector const stores[] = {
    {"ST_8",    .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ST_16",   .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ST_32",   .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ST_64",   .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ST_REF",  .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"SPECIAL", .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ST_F32",  .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ST_F64",  .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"ST_F16",  .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
};

static CbcSelector const returns[] = {
    {"RET32",   .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"RET64",   .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"RET_REF", .destination = CBC_OPERAND_IREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"FRET16",  .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"FRET32",  .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
    {"FRET64",  .destination = CBC_OPERAND_FREG, .source = CBC_OPERAND_NONE, .immediate = 0, .category = CBC_SELECTOR_PLAIN},
};

static CbcSelector const integer_width[] = {
    {.name = "32"},
    {.name = "64"},
};

static CbcSelector const float_width[] = {
    {.name = "16"},
    {.name = "32"},
    {.name = "64"},
};

static CbcSelector const arithmetic_width[] = {
    {.name = "8"},
    {.name = "16"},
    {.name = "32"},
    {.name = "64"},
};

static CbcSelector const cast_types_values[] = {
    {.name = "I8"},
    {.name = "U8"},
    {.name = "I16"},
    {.name = "U16"},
    {.name = "I32"},
    {.name = "U32"},
    {.name = "I64"},
    {.name = "U64"},
    {.name = "F16"},
    {.name = "F32"},
    {.name = "F64"},
};

static CbcSelector const funary[] = {
    {.name = "NEG"},
    {.name = "ABS"},
    {.name = "SQRT"},
    {.name = "SIN"},
    {.name = "COS"},
    {.name = "LOG"},
    {.name = "CEIL"},
    {.name = "FLOOR"},
    {.name = "LOG10"},
    {.name = "LOG2"},
    {.name = "EXP"},
    {.name = "EXP2"},
    {.name = "TRUNC"},
};

static CbcSelector const fbin[] = {
    {.name = "ADD"},
    {.name = "SUB"},
    {.name = "MUL"},
    {.name = "DIV"},
    {.name = "POW"},
};

static CbcSelector const common[] = {
    {.name = "ADD"},
    {.name = "SUB"},
    {.name = "MUL"},
    {.name = "AND"},
    {.name = "OR"},
    {.name = "XOR"},
    {.name = "SDIV"},
    {.name = "SREM"},
    {.name = "UDIV"},
    {.name = "UREM"},
    {.name = "LSR"},
    {.name = "ASR"},
    {.name = "LSL"},
    {.name = "POW"},
};

static CbcSelector const checked[] = {
    {.name = "ADD"},
    {.name = "SUB"},
    {.name = "MUL"},
    {.name = "DIV"},
    {.name = "UADD"},
    {.name = "USUB"},
    {.name = "UMUL"},
    {.name = "POW"},
    {.name = "LSL"},
    {.name = "LSR"},
    {.name = "ASR"},
    {.name = "NEG"},
};

static CbcSelector const saturating[] = {
    {.name = "ADD"},
    {.name = "SUB"},
    {.name = "MUL"},
    {.name = "DIV"},
    {.name = "MOD"},
    {.name = "POW"},
    {.name = "LSL"},
    {.name = "ASR"},
    {.name = "UADD"},
    {.name = "USUB"},
    {.name = "UMUL"},
    {.name = "UDIV"},
    {.name = "UMOD"},
    {.name = "ULSL"},
    {.name = "LSR"},
};

CbcSelectorSet const cbc_selector_sets[CBC_OPERAND_COUNT] = {
    [CBC_INTEGER_WIDTH]     = {integer_width,     sizeof(integer_width) / sizeof(*integer_width)},
    [CBC_FLOAT_WIDTH]       = {float_width,       sizeof(float_width) / sizeof(*float_width)},
    [CBC_ARITHMETIC_WIDTH]  = {arithmetic_width,  sizeof(arithmetic_width) / sizeof(*arithmetic_width)},
    [CBC_CAST_FROM]         = {cast_types_values, sizeof(cast_types_values) / sizeof(*cast_types_values)},
    [CBC_FUNARY_OP]         = {funary,            sizeof(funary) / sizeof(*funary)},
    [CBC_FBIN_OP]           = {fbin,              sizeof(fbin) / sizeof(*fbin)},
    [CBC_COMMON_OP]         = {common,            sizeof(common) / sizeof(*common)},
    [CBC_CHECKED_OP]        = {checked,           sizeof(checked) / sizeof(*checked)},
    [CBC_SATURATING_OP]     = {saturating,        sizeof(saturating) / sizeof(*saturating)},
    [CBC_CAST_TO]           = {cast_types_values, sizeof(cast_types_values) / sizeof(*cast_types_values)},
    [CBC_BRANCH_OP]         = {branches,          sizeof(branches) / sizeof(*branches)},
    [CBC_LOAD_ACCESS_KIND]  = {loads,             sizeof(loads) / sizeof(*loads)},
    [CBC_STORE_ACCESS_KIND] = {stores,            sizeof(stores) / sizeof(*stores)},
    [CBC_RETURN_OP]         = {returns,           sizeof(returns) / sizeof(*returns)},
};

typedef struct {
    char const* name;
    CbcOperandKind bank;
} CastTypeInfo;

static CastTypeInfo const cast_types[] = {
    [CBC_CAST_I8]  = {"I8",  CBC_OPERAND_IREG},
    [CBC_CAST_U8]  = {"U8",  CBC_OPERAND_IREG},
    [CBC_CAST_I16] = {"I16", CBC_OPERAND_IREG},
    [CBC_CAST_U16] = {"U16", CBC_OPERAND_IREG},
    [CBC_CAST_I32] = {"I32", CBC_OPERAND_IREG},
    [CBC_CAST_U32] = {"U32", CBC_OPERAND_IREG},
    [CBC_CAST_I64] = {"I64", CBC_OPERAND_IREG},
    [CBC_CAST_U64] = {"U64", CBC_OPERAND_IREG},
    [CBC_CAST_F16] = {"F16", CBC_OPERAND_FREG},
    [CBC_CAST_F32] = {"F32", CBC_OPERAND_FREG},
    [CBC_CAST_F64] = {"F64", CBC_OPERAND_FREG},
};

typedef struct {
    CbcCastType from;
    CbcCastType destinations[CBC_CAST_TYPE_COUNT];
    size_t count;
} CastRule;

static CastRule const plain_casts[] = {
    {CBC_CAST_I32, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I64, CBC_CAST_F16, CBC_CAST_F32, CBC_CAST_F64},                             8},
    {CBC_CAST_U32, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I64, CBC_CAST_F16, CBC_CAST_F32, CBC_CAST_F64},                             8},
    {CBC_CAST_I64, {CBC_CAST_I32, CBC_CAST_F16, CBC_CAST_F32, CBC_CAST_F64},                                                                                   4},
    {CBC_CAST_U64, {CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_F16, CBC_CAST_F32, CBC_CAST_F64},                                                                     5},
    {CBC_CAST_F16, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64, CBC_CAST_U64, CBC_CAST_F32, CBC_CAST_F64}, 10},
    {CBC_CAST_F32, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64, CBC_CAST_U64, CBC_CAST_F16, CBC_CAST_F64}, 10},
    {CBC_CAST_F64, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64, CBC_CAST_U64, CBC_CAST_F16, CBC_CAST_F32}, 10},
};

static CastRule const checked_casts[] = {
    {CBC_CAST_I8,  {CBC_CAST_U8},                                                                                                  1},
    {CBC_CAST_U8,  {CBC_CAST_I8},                                                                                                  1},
    {CBC_CAST_I16, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_U16},                                                                       3},
    {CBC_CAST_U16, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16},                                                                       3},
    {CBC_CAST_I32, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_U32},                                           5},
    {CBC_CAST_U32, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32},                                           5},
    {CBC_CAST_I64, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_U64},               7},
    {CBC_CAST_U64, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64},               7},
    {CBC_CAST_F16, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64, CBC_CAST_U64}, 8},
    {CBC_CAST_F32, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64, CBC_CAST_U64}, 8},
    {CBC_CAST_F64, {CBC_CAST_I8, CBC_CAST_U8, CBC_CAST_I16, CBC_CAST_U16, CBC_CAST_I32, CBC_CAST_U32, CBC_CAST_I64, CBC_CAST_U64}, 8},
};

CbcOperandKind cbc_cast_bank(CbcCastType type) {
    return cast_types[type].bank;
}

int cbc_cast_type_parse(struct ExprString const* text, CbcCastType* result) {
    for (CbcCastType type = 0; type < CBC_CAST_TYPE_COUNT; type++) {
        if (text_equals(text, cast_types[type].name)) {
            *result = type;
            return 1;
        }
    }
    return 0;
}

int cbc_cast_supported(CbcCast cast, int checked) {
    CastRule const* rules = checked ? checked_casts : plain_casts;
    size_t count = checked ? sizeof(checked_casts) / sizeof(*checked_casts) : sizeof(plain_casts) / sizeof(*plain_casts);
    for (size_t index = 0; index < count; index++) {
        if (rules[index].from != cast.from) continue;
        for (size_t destination = 0; destination < rules[index].count; destination++) {
            if (rules[index].destinations[destination] == cast.to) return 1;
        }
    }
    return 0;
}

int cbc_selector_find(CbcOperandKind kind, struct ExprString const* text, CbcSelector* result) {
    if (kind >= CBC_OPERAND_COUNT) {
        return 0;
    }
    CbcSelectorSet const* set = &cbc_selector_sets[kind];
    for (size_t index = 0; index < set->count; index++) {
        if (text_equals(text, set->values[index].name)) {
            *result = set->values[index];
            return 1;
        }
    }
    return 0;
}
