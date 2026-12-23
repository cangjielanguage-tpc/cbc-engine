#ifndef CBC_RECORDS_H
#define CBC_RECORDS_H

#include "cbc_instructions.h"
#include "cbc_schema.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    ExprUniverse const* universe;
    uint16_t* classifications;
    uint32_t entity_count;
    Entity tags[TAG_COUNT];
} CbcVocabulary;

void cbc_vocabulary_init(CbcVocabulary* vocabulary, ExprUniverse const* universe, Arena* arena);
unsigned cbc_vocabulary_symbol(CbcVocabulary const* vocabulary, Entity entity);
CbcInstruction cbc_vocabulary_instruction(CbcVocabulary const* vocabulary, Entity entity);
CbcOperandKind cbc_vocabulary_operand(CbcVocabulary const* vocabulary, Entity entity);
EntityArray const* cbc_record_entries(CbcVocabulary const* vocabulary, Entity record);
Entity cbc_record_property(CbcVocabulary const* vocabulary, Entity record, Tag property);
CbcRecordSchema const* cbc_record_schema(CbcVocabulary const* vocabulary, Entity record);
CbcFieldSchema const* cbc_record_field(CbcRecordSchema const* schema, unsigned property);

#ifdef __cplusplus
}
#endif

#endif
