#include "expr_validate.h"

typedef struct {
    ExprUniverse const* universe;
    ExprValidationVisitor const* visitor;
    void* context;
    uint32_t max_depth;
    ExprValidationStatus status;
} Validation;

static void report(Validation* validation, ExprValidationLocation const* location, ExprValidationStatus status) {
    if (validation->status == EXPR_VALID) {
        validation->status = status;
    }
    if (validation->visitor && validation->visitor->error) {
        validation->visitor->error(validation->context, location, status);
    }
}

static int valid_list(EntityList const* list) {
    EntityList const* slow = list;
    EntityList const* fast = list;
    while (fast != &entity_list_dummy) {
        if (!fast || !fast->link) {
            return 0;
        }
        fast = fast->link;
        if (fast == &entity_list_dummy) {
            return 1;
        }
        if (!fast || !fast->link) {
            return 0;
        }
        fast = fast->link;
        slow = slow->link;
        if (fast == slow) {
            return 0;
        }
    }
    return 1;
}

static void visit(Validation* validation, ExprValidationLocation location, uint32_t depth) {
    ExprUniverse const* universe = validation->universe;
    if (depth >= validation->max_depth) {
        report(validation, &location, EXPR_VALIDATION_DEPTH);
        return;
    }
    if (location.entity >= universe->expr_count || !universe->tags || !universe->expressions) {
        report(validation, &location, EXPR_INVALID_ENTITY);
        return;
    }
    Tag tag = universe->tags[location.entity];
    Expression const* value = &universe->expressions[location.entity];
    if (tag < EXPR_STRING || tag > EXPR_LIST) {
        report(validation, &location, EXPR_INVALID_TAG);
        return;
    }
    if (tag == EXPR_STRING && !value->string) {
        report(validation, &location, EXPR_INVALID_STRING);
        return;
    }
    if (tag == EXPR_LIST && !valid_list(value->entities)) {
        report(validation, &location, EXPR_INVALID_LIST);
        return;
    }
    if (validation->visitor && validation->visitor->visit) {
        validation->visitor->visit(validation->context, &location, tag, value);
    }
    if (tag == EXPR_LIST) {
        uint32_t index = 0;
        for (EntityList const* link = value->entities; link != &entity_list_dummy; link = link->link, index++) {
            visit(validation, (ExprValidationLocation) {link->entity, location.entity, index}, depth + 1);
        }
    }
}

ExprValidationStatus expr_validate(ExprUniverse const* universe, Entity root,
    ExprValidationOptions const* options, ExprValidationVisitor const* visitor, void* context) {
    if (!universe) {
        return EXPR_INVALID_ARGUMENT;
    }
    uint32_t max_depth = options && options->max_depth ? options->max_depth : 256;
    Validation validation = {universe, visitor, context, max_depth > 256 ? 256 : max_depth, EXPR_VALID};
    visit(&validation, (ExprValidationLocation) {root, ILLEGAL_ENTITY, 0}, 0);
    return validation.status;
}
