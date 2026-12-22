#include "cbc_schema.h"
#include <string.h>

static CbcFieldSchema const file_fields[] = {
    {CBC_PROP_FILE_VERSION, .kind = CBC_VALUE_UNSIGNED},
    {CBC_PROP_MAIN_TYPE_NAME, .kind = CBC_VALUE_STRING, .allows_none = 1},
    {CBC_PROP_AOT_DEPS, .kind = CBC_VALUE_STRING, .allows_none = 1},
    {CBC_PROP_FOREIGN_LIBS, .kind = CBC_VALUE_STRING, .allows_none = 1},
    {CBC_PROP_DEPS, .kind = CBC_VALUE_STRING, .allows_none = 1},
    {CBC_PROP_TYPES, .kind = CBC_VALUE_SEQUENCE},
    {CBC_PROP_EXTENSIONS, .kind = CBC_VALUE_SEQUENCE},
};
static CbcFieldSchema const type_fields[] = {
    {CBC_PROP_NAME, .kind = CBC_VALUE_STRING},          {CBC_PROP_SUPER, .kind = CBC_VALUE_RECORD, .allows_none = 1},
    {CBC_PROP_METHODS, .kind = CBC_VALUE_SEQUENCE},     {CBC_PROP_FIELDS, .kind = CBC_VALUE_SEQUENCE},
    {CBC_PROP_INTERFACES, .kind = CBC_VALUE_SEQUENCE},  {CBC_PROP_ARITY, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT8_MAX},
    {CBC_PROP_FLAGS, .kind = CBC_VALUE_SEQUENCE},       {CBC_PROP_ENUM_KIND, .kind = CBC_VALUE_SYMBOL},
    {CBC_PROP_UNION_FIELDS, .kind = CBC_VALUE_SEQUENCE}};
static CbcFieldSchema const method_fields[] = {{CBC_PROP_NAME, .kind = CBC_VALUE_STRING},
                                               {CBC_PROP_TYPE_NAME, .kind = CBC_VALUE_STRING},
                                               {CBC_PROP_SIGNATURE, .kind = CBC_VALUE_RECORD},
                                               {CBC_PROP_CODE, .kind = CBC_VALUE_RECORD, .allows_none = 1},
                                               {CBC_PROP_FLAGS, .kind = CBC_VALUE_SEQUENCE},
                                               {CBC_PROP_SOURCE_FULL_NAME, .kind = CBC_VALUE_STRING, .allows_none = 1},
                                               {CBC_PROP_SOURCE_FILE_NAME, .kind = CBC_VALUE_STRING, .allows_none = 1},
                                               {CBC_PROP_LINKAGE_NAME, .kind = CBC_VALUE_STRING, .allows_none = 1},
                                               {CBC_PROP_ARITY, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = 127}};
static CbcFieldSchema const field_fields[] = {{CBC_PROP_NAME, .kind = CBC_VALUE_STRING},
                                              {CBC_PROP_TYPE, .kind = CBC_VALUE_RECORD},
                                              {CBC_PROP_FLAGS, .kind = CBC_VALUE_SEQUENCE},
                                              {CBC_PROP_VALUE, .kind = CBC_VALUE_RECORD, .allows_none = 1}};
static CbcFieldSchema const extension_fields[] = {{CBC_PROP_EXTENDED_TYPE, .kind = CBC_VALUE_RECORD},
                                                  {CBC_PROP_METHODS, .kind = CBC_VALUE_SEQUENCE},
                                                  {CBC_PROP_INTERFACES, .kind = CBC_VALUE_SEQUENCE},
                                                  {CBC_PROP_ARITY, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT8_MAX},
                                                  {CBC_PROP_CONSTRAINTS, .kind = CBC_VALUE_SEQUENCE}};
static CbcFieldSchema const code_fields[] = {{CBC_PROP_SEGMENT, .kind = CBC_VALUE_RECORD},
                                             {CBC_PROP_UNTYPED_STACK_SLOTS, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT32_MAX},
                                             {CBC_PROP_NONVOL_I_REGS, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT8_MAX},
                                             {CBC_PROP_NONVOL_F_REGS, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT8_MAX},
                                             {CBC_PROP_MAX_CALLEE_STACK_ARGS, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT32_MAX},
                                             {CBC_PROP_NATIVE_CALLS, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = 1},
                                             {CBC_PROP_STACK_ALLOCATED_TYPES, .kind = CBC_VALUE_SEQUENCE},
                                             {CBC_PROP_VARIABLE_SIZE_TYPES, .kind = CBC_VALUE_SEQUENCE, .bounded_count = 1},
                                             {CBC_PROP_EXCEPTIONS, .kind = CBC_VALUE_SEQUENCE},
                                             {CBC_PROP_CODE_METADATA, .kind = CBC_VALUE_SEQUENCE}};
static CbcFieldSchema const tuple_sig[] = {{CBC_PROP_TYPE, .kind = CBC_VALUE_SYMBOL},
                                          {CBC_PROP_TYPEARGS, .kind = CBC_VALUE_SEQUENCE}};
static CbcFieldSchema const basic_sig[] = {{CBC_PROP_TYPE, .kind = CBC_VALUE_SYMBOL},
                                           {CBC_PROP_TYPEARGS, .kind = CBC_VALUE_SEQUENCE, .bounded_count = 1, .maximum_count = UINT8_MAX}};
static CbcFieldSchema const named_sig[] = {{CBC_PROP_TYPE, .kind = CBC_VALUE_SYMBOL},
                                           {CBC_PROP_NAME, .kind = CBC_VALUE_STRING},
                                           {CBC_PROP_TYPEARGS, .kind = CBC_VALUE_SEQUENCE, .bounded_count = 1, .maximum_count = UINT8_MAX}};
static CbcFieldSchema const function_sig[] = {{CBC_PROP_TYPE, .kind = CBC_VALUE_SYMBOL},
                                              {CBC_PROP_TYPEARGS, .kind = CBC_VALUE_SEQUENCE, .bounded_count = 1, .maximum_count = UINT8_MAX},
                                              {CBC_PROP_RESULT, .kind = CBC_VALUE_RECORD}};
static CbcFieldSchema const unary_sig[] = {{CBC_PROP_TYPE, .kind = CBC_VALUE_SYMBOL},
                                           {CBC_PROP_SIGNATURE, .kind = CBC_VALUE_RECORD}};
static CbcFieldSchema const varray_sig[] = {{CBC_PROP_TYPE, .kind = CBC_VALUE_SYMBOL},
                                            {CBC_PROP_SIGNATURE, .kind = CBC_VALUE_RECORD},
                                            {CBC_PROP_LENGTH, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT32_MAX}};
static CbcFieldSchema const variable_sig[] = {{CBC_PROP_TYPE, .kind = CBC_VALUE_SYMBOL},
                                              {CBC_PROP_ID, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT8_MAX}};
static CbcFieldSchema const method_ref[] = {{CBC_PROP_REF_TYPE, .kind = CBC_VALUE_RECORD},
                                            {CBC_PROP_NAME, .kind = CBC_VALUE_STRING},
                                            {CBC_PROP_SIGNATURE, .kind = CBC_VALUE_RECORD},
                                            {CBC_PROP_FLAGS, .kind = CBC_VALUE_SEQUENCE},
                                            {CBC_PROP_AOT_DATA, .kind = CBC_VALUE_RECORD, .allows_none = 1},
                                            {CBC_PROP_TYPEVARS, .kind = CBC_VALUE_SEQUENCE}};
static CbcFieldSchema const single_ref[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                            {CBC_PROP_REF_TYPE, .kind = CBC_VALUE_RECORD},
                                            {CBC_PROP_NAME, .kind = CBC_VALUE_STRING},
                                            {CBC_PROP_TYPE, .kind = CBC_VALUE_RECORD},
                                            {CBC_PROP_AOT_DATA, .kind = CBC_VALUE_RECORD, .allows_none = 1}};
static CbcFieldSchema const index_ref[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                           {CBC_PROP_REF_TYPE, .kind = CBC_VALUE_RECORD},
                                           {CBC_PROP_INDEX, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT32_MAX},
                                           {CBC_PROP_TYPE, .kind = CBC_VALUE_RECORD}};
static CbcFieldSchema const multi_ref[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                           {CBC_PROP_SUBREFS, .kind = CBC_VALUE_SEQUENCE, .bounded_count = 1, .minimum_count = 1, .maximum_count = SIZE_MAX}};
static CbcFieldSchema const none_ref[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                          {CBC_PROP_SIGNATURE, .kind = CBC_VALUE_RECORD}};
static CbcFieldSchema const signed_constant[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                                 {CBC_PROP_VALUE, .kind = CBC_VALUE_SIGNED}};
static CbcFieldSchema const unsigned_constant[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                                   {CBC_PROP_VALUE, .kind = CBC_VALUE_UNSIGNED}};
static CbcFieldSchema const linkage_aot[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                             {CBC_PROP_LINKAGE_NAME, .kind = CBC_VALUE_STRING}};
static CbcFieldSchema const virtual_aot[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                             {CBC_PROP_VIRTUAL_NUMBER, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT16_MAX},
                                             {CBC_PROP_EXTENSION_NUMBER, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT16_MAX}};
static CbcFieldSchema const interface_aot[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                               {CBC_PROP_INTERFACE_NUMBER, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT16_MAX}};
static CbcFieldSchema const instance_aot[] = {{CBC_PROP_KIND, .kind = CBC_VALUE_SYMBOL},
                                              {CBC_PROP_ORDINAL, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT32_MAX}};
static CbcFieldSchema const indexed_aot[] = {{CBC_PROP_INDEX, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .maximum = UINT32_MAX},
                                             {CBC_PROP_AOT_DATA, .kind = CBC_VALUE_RECORD}};
static CbcFieldSchema const string_fields[] = {{CBC_PROP_VALUE, .kind = CBC_VALUE_STRING}};
static CbcFieldSchema const segment_fields[] = {{CBC_PROP_INSTRUCTIONS, .kind = CBC_VALUE_SEQUENCE}};

static CbcFieldSchema const exception_fields[] = {{CBC_PROP_START, .kind = CBC_VALUE_SYMBOL},
                                                  {CBC_PROP_END, .kind = CBC_VALUE_SYMBOL},
                                                  {CBC_PROP_TARGET, .kind = CBC_VALUE_SYMBOL}};
static CbcFieldSchema const metadata_fields[] = {{CBC_PROP_POSITION, .kind = CBC_VALUE_SYMBOL},
                                                 {CBC_PROP_LIVE_REFS_MASK, .kind = CBC_VALUE_UNSIGNED, .optional = 1, .forbidden_bits = ~UINT64_C(0x3ffe)},
                                                 {CBC_PROP_LIVE_REFS_SLOTS, .kind = CBC_VALUE_SEQUENCE, .optional = 1},
                                                 {CBC_PROP_LIVE_STACK_MASK, .kind = CBC_VALUE_UNSIGNED, .optional = 1, .forbidden_bits = ~UINT64_C(0x3ffe)},
                                                 {CBC_PROP_LIVE_STACK_SLOTS, .kind = CBC_VALUE_SEQUENCE, .optional = 1},
                                                 {CBC_PROP_DERIVED_POINTERS, .kind = CBC_VALUE_SEQUENCE, .optional = 1},
                                                 {CBC_PROP_SOURCE_LINE, .kind = CBC_VALUE_UNSIGNED, .optional = 1, .bounded = 1, .maximum = UINT32_MAX}};
static CbcFieldSchema const derived_fields[] = {{CBC_PROP_BASE, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .minimum = 1, .maximum = UINT16_MAX + UINT64_C(14)},
                                                {CBC_PROP_DERIVED, .kind = CBC_VALUE_UNSIGNED, .bounded = 1, .minimum = 1, .maximum = UINT16_MAX + UINT64_C(14)}};

#define LENGTH(array) (sizeof(array) / sizeof((array)[0]))

static CbcRecordSchema const schemas[] = {
    {CBC_ETAG_EXCEPTION_REGION, -1, -1, exception_fields, LENGTH(exception_fields)},
    {CBC_ETAG_CODE_METADATA, -1, -1, metadata_fields, LENGTH(metadata_fields)},
    {CBC_ETAG_DERIVED_POINTER, -1, -1, derived_fields, LENGTH(derived_fields)},
    {CBC_ETAG_FILE, -1, -1, file_fields, LENGTH(file_fields)},
    {CBC_ETAG_TYPE_DEF, -1, -1, type_fields, LENGTH(type_fields)},
    {CBC_ETAG_METHOD_DEF, -1, -1, method_fields, LENGTH(method_fields)},
    {CBC_ETAG_FIELD_DEF, -1, -1, field_fields, LENGTH(field_fields)},
    {CBC_ETAG_EXTENSION, -1, -1, extension_fields, LENGTH(extension_fields)},
    {CBC_ETAG_METHOD_CODE, -1, -1, code_fields, LENGTH(code_fields)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_NAMED, named_sig, LENGTH(named_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_AOT_NAMED, named_sig, LENGTH(named_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_RECORD, named_sig, LENGTH(named_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_AOT_RECORD, named_sig, LENGTH(named_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_NULLABLE, unary_sig, LENGTH(unary_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_OPTION, named_sig, LENGTH(named_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_PRIMITIVE_ENUM, named_sig, LENGTH(named_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_UNION_ENUM, named_sig, LENGTH(named_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_FUNCTIONAL, function_sig, LENGTH(function_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_ARRAY, unary_sig, LENGTH(unary_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_CPOINTER, unary_sig, LENGTH(unary_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_BOX, unary_sig, LENGTH(unary_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_FST, unary_sig, LENGTH(unary_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_VARRAY, varray_sig, LENGTH(varray_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_FUNC_VARIABLE, variable_sig, LENGTH(variable_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_CLASS_VARIABLE, variable_sig, LENGTH(variable_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_TUPLE, tuple_sig, LENGTH(tuple_sig)},
    {CBC_ETAG_TYPESIG, CBC_PROP_TYPE, CBC_TYPE_PACKED_TUPLE, tuple_sig, LENGTH(tuple_sig)},
    {CBC_ETAG_TYPESIG, -1, -1, basic_sig, LENGTH(basic_sig)},
    {CBC_ETAG_METHOD_REF, -1, -1, method_ref, LENGTH(method_ref)},
    {CBC_ETAG_FIELD_REF, CBC_PROP_KIND, CBC_FIELD_REF_SINGLE, single_ref, LENGTH(single_ref)},
    {CBC_ETAG_FIELD_REF, CBC_PROP_KIND, CBC_FIELD_REF_CONST_INDEX, index_ref, LENGTH(index_ref)},
    {CBC_ETAG_FIELD_REF, CBC_PROP_KIND, CBC_FIELD_REF_MULTI, multi_ref, LENGTH(multi_ref)},
    {CBC_ETAG_FIELD_REF, CBC_PROP_KIND, CBC_FIELD_REF_NONE, none_ref, LENGTH(none_ref)},
    {CBC_ETAG_CONSTANT, CBC_PROP_KIND, CBC_CONST_SIGNED, signed_constant, LENGTH(signed_constant)},
    {CBC_ETAG_CONSTANT, CBC_PROP_KIND, CBC_CONST_UNSIGNED, unsigned_constant, LENGTH(unsigned_constant)},
    {CBC_ETAG_AOT_DATA, CBC_PROP_KIND, CBC_AOT_DIRECT_CALL, linkage_aot, LENGTH(linkage_aot)},
    {CBC_ETAG_AOT_DATA, CBC_PROP_KIND, CBC_AOT_STATIC_FIELD, linkage_aot, LENGTH(linkage_aot)},
    {CBC_ETAG_AOT_DATA, CBC_PROP_KIND, CBC_AOT_VIRTUAL_CALL, virtual_aot, LENGTH(virtual_aot)},
    {CBC_ETAG_AOT_DATA, CBC_PROP_KIND, CBC_AOT_INTERFACE_CALL, interface_aot, LENGTH(interface_aot)},
    {CBC_ETAG_AOT_DATA, CBC_PROP_KIND, CBC_AOT_INSTANCE_FIELD, instance_aot, LENGTH(instance_aot)},
    {CBC_ETAG_INDEXED_AOT_DATA, -1, -1, indexed_aot, LENGTH(indexed_aot)},
    {CBC_ETAG_STRING_LITERAL, -1, -1, string_fields, LENGTH(string_fields)},
    {CBC_ETAG_RAW_DATA, -1, -1, string_fields, LENGTH(string_fields)},
    {CBC_ETAG_SEGMENT, -1, -1, segment_fields, LENGTH(segment_fields)}};

CbcRecordSchema const* cbc_schemas = schemas;
const size_t cbc_schemas_count = LENGTH(schemas);

int cbc_entity_is_tag(ExprUniverse const* universe, Entity entity, Tag tag) {
    char const* name = cbc_tag_name(tag);
    if (!universe || !universe->tags || !universe->expressions || !name || entity >= universe->expr_count ||
        universe->tags[entity] != EXPR_STRING) {
        return 0;
    }
    struct ExprString const* value = universe->expressions[entity].string;
    return value && value->size == strlen(name) && memcmp(value->string, name, value->size) == 0;
}

CbcRecordSchema const* cbc_schema_find(ExprUniverse const* universe, CbcProperty const* properties, size_t count) {
    Entity etag = ILLEGAL_ENTITY;
    for (size_t index = 0; index < count; index++) {
        if (cbc_entity_is_tag(universe, properties[index].property, CBC_PROP_ETAG)) {
            etag = properties[index].value;
        }
    }
    for (size_t index = 0; index < sizeof(schemas) / sizeof(schemas[0]); index++) {
        CbcRecordSchema const* schema = &schemas[index];
        if (!cbc_entity_is_tag(universe, etag, schema->etag)) {
            continue;
        }
        if (schema->discriminator_property < 0) {
            if (schema->etag != CBC_ETAG_TYPESIG) {
                return schema;
            }
            for (size_t field = 0; field < count; field++) {
                if (!cbc_entity_is_tag(universe, properties[field].property, CBC_PROP_TYPE)) {
                    continue;
                }
                for (Tag builtin = CBC_TYPE_NIL; builtin <= CBC_TYPE_VAR_ARG_LABEL; builtin++) {
                    if (cbc_entity_is_tag(universe, properties[field].value, builtin)) {
                        return schema;
                    }
                }
            }
            continue;
        }
        for (size_t field = 0; field < count; field++) {
            if (cbc_entity_is_tag(universe, properties[field].property, (Tag)schema->discriminator_property) &&
                cbc_entity_is_tag(universe, properties[field].value, (Tag)schema->discriminator_value)) {
                return schema;
            }
        }
    }
    return NULL;
}
