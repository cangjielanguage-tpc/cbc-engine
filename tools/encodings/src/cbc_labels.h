#ifndef CBC_LABELS_H
#define CBC_LABELS_H

#include "expressions.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    Entity name;
    uint32_t position;
} CbcLabelEntry;

// Borrows caller-owned name/position entries; positions are instruction numbers or byte offsets.
// Sort before duplicate detection or lookup. Duplicate detection returns ILLEGAL_ENTITY
// when unique; lookup returns NULL when absent. Neither operation allocates.
typedef struct {
    CbcLabelEntry* entries;
    uint32_t count;
} CbcLabels;

void cbc_labels_sort(CbcLabels* labels);
Entity cbc_labels_find_duplicate(CbcLabels const* labels);
CbcLabelEntry const* cbc_labels_find(CbcLabels const* labels, Entity name);

#ifdef __cplusplus
}
#endif

#endif
