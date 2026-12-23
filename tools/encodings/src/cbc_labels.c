#include "cbc_labels.h"

#include <stdlib.h>

static int compare_labels(void const* left, void const* right) {
    Entity first = ((CbcLabelEntry const*)left)->name;
    Entity second = ((CbcLabelEntry const*)right)->name;
    return (first > second) - (first < second);
}

void cbc_labels_sort(CbcLabels* labels) {
    if (labels->count > 1) {
        qsort(labels->entries, labels->count, sizeof(*labels->entries), compare_labels);
    }
}

Entity cbc_labels_find_duplicate(CbcLabels const* labels) {
    for (uint32_t index = 1; index < labels->count; index++) {
        if (labels->entries[index - 1].name == labels->entries[index].name) {
            return labels->entries[index].name;
        }
    }
    return ILLEGAL_ENTITY;
}

CbcLabelEntry const* cbc_labels_find(CbcLabels const* labels, Entity name) {
    CbcLabelEntry key = {.name = name};
    return labels->count ? bsearch(&key, labels->entries, labels->count, sizeof(*labels->entries), compare_labels)
                         : NULL;
}
