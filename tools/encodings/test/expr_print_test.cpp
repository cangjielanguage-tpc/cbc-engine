#include <gtest/gtest.h>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <string>

extern "C" {
#include "expr_print.h"
}

class ExprPrintTest : public testing::Test {
protected:
    Arena arena{};
    Arena output{};
    ExprUniverse universe{};

    void SetUp() override { expr_universe_init(&universe, &arena); }
    void TearDown() override { arena_free(&output); arena_free(&arena); }

    Entity List(std::initializer_list<Entity> values) {
        EntityBuffer buffer;
        entity_buffer_init(&buffer, &arena);
        for (Entity value : values) entity_buffer_pushback(&buffer, value);
        return expr_intern_list(&universe, entity_intern(&universe.entity_list_table, &buffer));
    }

    std::string Print(Entity root, ExprPrintOptions const* options = nullptr) {
        char const* text = nullptr;
        size_t size = 0;
        EXPECT_EQ(EXPR_OK, expr_print_string(&universe, root, options, &output, &text, &size));
        return text ? std::string(text, size) : std::string();
    }

    ExprStatus Status(Entity root, ExprPrintOptions const* options = nullptr) {
        char const* text = nullptr;
        size_t size = 0;
        return expr_print_string(&universe, root, options, &output, &text, &size);
    }
};

TEST_F(ExprPrintTest, RootedTreeMatchesWholePrintedExample) {
    auto string = [this](char const* value) {
        return expr_intern_string(&universe, value, std::strlen(value));
    };
    Entity root = List({
        string("example"),
        List({string("name"), string("hello\nworld")}),
        List({string("values"), List({
            expr_intern_inum(&universe, 42),
            expr_intern_fnum(&universe, 1.5),
            expr_intern_fnum(&universe, -0.0)
        })}),
        List({string("children"), List({
            List({string("leaf"), expr_intern_inum(&universe, 7)}),
            List({})
        })})
    });
    ExprPrintOptions options{};
    options.indented = 1;

    std::string expected = std::string(R"(
("example"
  ("name" "hello\x0aworld")
  ("values"
    (42 1.5 -0))
  ("children"
    (("leaf" 7) ()))))").substr(1);

    EXPECT_EQ(expected, Print(root, &options));
}

TEST_F(ExprPrintTest, ScalarsAndEmptyList) {
    EXPECT_EQ("0", Print(expr_intern_inum(&universe, 0)));
    EXPECT_EQ("18446744073709551615", Print(expr_intern_inum(&universe, UINT64_MAX)));
    EXPECT_EQ("\"\"", Print(expr_intern_string(&universe, nullptr, 0)));
    EXPECT_EQ("\"method.def\"", Print(expr_intern_string(&universe, "method.def", 10)));
    EXPECT_EQ("()", Print(List({})));
}

TEST_F(ExprPrintTest, NestedListsPreserveOrderDuplicatesAndSharing) {
    Entity first = expr_intern_inum(&universe, 3);
    Entity second = expr_intern_inum(&universe, 1);
    Entity shared = List({first, second, first});
    EXPECT_EQ("((3 1 3) () (3 1 3))", Print(List({shared, List({}), shared})));
}

TEST_F(ExprPrintTest, IndentedOutput) {
    Entity value = expr_intern_inum(&universe, 7);
    ExprPrintOptions options{};
    options.indented = 1;
    EXPECT_EQ("(7\n  (7))", Print(List({value, List({value})}), &options));
    options.indent_width = 1;
    EXPECT_EQ("(7)", Print(List({value}), &options));
}

TEST_F(ExprPrintTest, EscapesBinaryStrings) {
    char bytes[] = {'a', '\0', '\n', '\t', '"', '\\', static_cast<char>(0xff)};
    EXPECT_EQ("\"a\\x00\\x0a\\x09\\\"\\\\\\xff\"", Print(expr_intern_string(&universe, bytes, sizeof(bytes))));
    std::string bytesAll;
    std::string expected = "\"";
    char const* hex = "0123456789abcdef";
    for (unsigned value = 0; value < 256; value++) {
        bytesAll.push_back(static_cast<char>(value));
        if (value == '"' || value == '\\') { expected += '\\'; expected += static_cast<char>(value); }
        else if (value >= 32 && value <= 126) expected += static_cast<char>(value);
        else { expected += "\\x"; expected += hex[value >> 4]; expected += hex[value & 15]; }
    }
    expected += '"';
    EXPECT_EQ(expected, Print(expr_intern_string(&universe, bytesAll.data(), bytesAll.size())));
}

TEST_F(ExprPrintTest, FloatingPointBitsAndValues) {
    EXPECT_EQ("1.5", Print(expr_intern_fnum(&universe, 1.5)));
    EXPECT_EQ("1", Print(expr_intern_fnum(&universe, 1.0)));
    EXPECT_EQ("0", Print(expr_intern_fnum(&universe, 0.0)));
    EXPECT_EQ("-0", Print(expr_intern_fnum(&universe, -0.0)));
    EXPECT_EQ("inf", Print(expr_intern_fnum(&universe, std::numeric_limits<double>::infinity())));
    EXPECT_EQ("-inf", Print(expr_intern_fnum(&universe, -std::numeric_limits<double>::infinity())));
    uint64_t bits = UINT64_C(0x7ff8000000000042);
    double number;
    std::memcpy(&number, &bits, sizeof(number));
    Entity nan = expr_intern_fnum(&universe, number);
    EXPECT_EQ(nan, expr_intern_fnum(&universe, number));
    EXPECT_EQ("nan", Print(nan));
}

TEST_F(ExprPrintTest, GrowsRealInternTablesAndOutput) {
    EntityBuffer buffer;
    entity_buffer_init(&buffer, &arena);
    std::string expected = "(";
    for (unsigned value = 0; value < 2000; value++) {
        Entity entity = expr_intern_inum(&universe, value);
        EXPECT_EQ(entity, expr_intern_inum(&universe, value));
        entity_buffer_pushback(&buffer, entity);
        if (value) expected += ' ';
        expected += std::to_string(value);
    }
    expected += ')';
    EntityList* list = entity_intern(&universe.entity_list_table, &buffer);
    EXPECT_EQ(list, entity_intern(&universe.entity_list_table, &buffer));
    EXPECT_EQ(expected, Print(expr_intern_list(&universe, list)));
}

TEST_F(ExprPrintTest, ArbitrarySink) {
    Entity root = List({expr_intern_inum(&universe, 12)});
    auto append = [](void* context, char const* data, size_t size) {
        static_cast<std::string*>(context)->append(data, size);
    };
    std::string text;
    EXPECT_EQ(EXPR_OK, expr_print(&universe, root, nullptr, append, &text));
    EXPECT_EQ("(12)", text);
}

TEST_F(ExprPrintTest, InvalidEntitiesAndTags) {
    Entity child = expr_intern_inum(&universe, 1);
    Entity root = List({child, ILLEGAL_ENTITY});
    EXPECT_EQ(EXPR_ERR_ENTITY, Status(root, nullptr));
    universe.tags[child] = EXPR_ILLEGAL;
    EXPECT_EQ(EXPR_ERR_TAG, Status(child));
    EXPECT_EQ(EXPR_ERR_ENTITY, Status(ILLEGAL_ENTITY));
}

TEST_F(ExprPrintTest, MalformedEntitiesDoNotHideFollowingSiblings) {
    Entity valid = expr_intern_inum(&universe, 7);
    Entity badTag = expr_intern_inum(&universe, 8);
    Entity badString = expr_intern_string(&universe, "broken", 6);
    Entity badList = List({expr_intern_inum(&universe, 99)});
    Entity root = List({ILLEGAL_ENTITY, valid, badTag, badString, badList, valid});
    universe.tags[badTag] = EXPR_ILLEGAL;
    universe.expressions[badString].string = nullptr;
    EntityList* link = universe.expressions[badList].entities;
    EntityList* saved = link->link;
    link->link = nullptr;
    char const* text = nullptr;
    size_t size = 0;
    EXPECT_EQ(EXPR_ERR_ENTITY, expr_print_string(&universe, root, nullptr, &output, &text, &size));
    EXPECT_EQ("(#<invalid-expression> 7 #<invalid-expression> #<invalid-expression> #<invalid-expression> 7)",
        std::string(text, size));
    link->link = saved;
}

TEST_F(ExprPrintTest, DepthLimitPrintsPlaceholderAndContinuesSiblings) {
    Entity scalar = expr_intern_inum(&universe, 3);
    Entity root = List({List({scalar}), scalar});
    ExprPrintOptions options{};
    options.traversal.max_depth = 2;
    char const* text = nullptr;
    size_t size = 0;
    EXPECT_EQ(EXPR_ERR_LIMIT, expr_print_string(&universe, root, &options, &output, &text, &size));
    EXPECT_EQ("((#<invalid-expression>) 3)", std::string(text, size));
}

TEST_F(ExprPrintTest, DepthBoundsRecursiveExpressions) {
    Entity scalar = expr_intern_inum(&universe, 1);
    Entity root = List({scalar});
    EntityList* link = universe.expressions[root].entities;
    link->entity = root;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root));
    link->entity = scalar;
    link->link = nullptr;
    EXPECT_EQ(EXPR_ERR_LIST, Status(root));
}

TEST_F(ExprPrintTest, DepthLimits) {
    Entity root = expr_intern_inum(&universe, 1);
    for (unsigned depth = 0; depth < 10; depth++) root = List({root});
    ExprPrintOptions options{};
    options.traversal.max_depth = 4;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
    EXPECT_EQ("((((((((((1))))))))))", Print(root));
}

TEST_F(ExprPrintTest, VisitorDelegatesOrSkipsChildren) {
    Entity root = List({expr_intern_inum(&universe, 1), expr_intern_inum(&universe, 2)});
    struct State { unsigned count = 0; bool descend = true; } state;
    ExprVisitor visitor{[](void* context, ExprTraversal* traversal, Entity entity, Tag tag, Expression const* value) {
        auto* state = static_cast<State*>(context);
        state->count++;
        if (state->descend) expr_visit_default(context, traversal, entity, tag, value);
    }};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &state, nullptr));
    EXPECT_EQ(3u, state.count);
    state = {0, false};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &state, nullptr));
    EXPECT_EQ(1u, state.count);
}

TEST_F(ExprPrintTest, VisitorExplicitChildrenMaintainState) {
    Entity root = List({expr_intern_inum(&universe, 1), List({expr_intern_inum(&universe, 2)})});
    std::string state;
    ExprVisitor visitor{[](void* context, ExprTraversal* traversal, Entity, Tag tag, Expression const* value) {
        auto& state = *static_cast<std::string*>(context);
        if (tag == EXPR_LIST) {
            state += '[';
            expr_visit_children(traversal, value->entities);
            state += ']';
        } else state += std::to_string(value->inum);
    }};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &state, nullptr));
    EXPECT_EQ("[1[2]]", state);
}

TEST_F(ExprPrintTest, RejectsInvalidArguments) {
    Entity root = expr_intern_inum(&universe, 1);
    EXPECT_EQ(EXPR_ERR_ARGUMENT, expr_print(&universe, root, nullptr, nullptr, nullptr));
    EXPECT_EQ(EXPR_ERR_ARGUMENT, expr_visit(nullptr, root, nullptr, nullptr, nullptr));
    EXPECT_EQ(EXPR_ERR_ARGUMENT, expr_print_string(&universe, root, nullptr, &output, nullptr, nullptr));
}

TEST_F(ExprPrintTest, StreamOwnsWriteFailures) {
    Entity root = List({expr_intern_inum(&universe, 7)});
    struct Sink { bool failed = false; unsigned calls = 0; } sink;
    auto write = [](void* context, char const*, size_t) {
        auto& sink = *static_cast<Sink*>(context);
        sink.failed = true;
        sink.calls++;
    };
    EXPECT_EQ(EXPR_OK, expr_print(&universe, root, nullptr, write, &sink));
    EXPECT_TRUE(sink.failed);
    EXPECT_GT(sink.calls, 1u);
}

TEST_F(ExprPrintTest, LargeFirstAllocationAndInternerBitIdentity) {
    auto* large = static_cast<char*>(arena_alloc(&output, 4096));
    std::memset(large, 17, 4096);
    arena_alloc(&output, 3 * 1024 * 1024);
    EXPECT_EQ(17, large[4095]);
    char bytes[] = {'a', 0, 'b'};
    Entity binary = expr_intern_string(&universe, bytes, sizeof(bytes));
    Entity positiveZero = expr_intern_fnum(&universe, 0.0);
    Entity negativeZero = expr_intern_fnum(&universe, -0.0);
    EXPECT_NE(positiveZero, negativeZero);
    for (unsigned index = 0; index < 1000; index++) expr_intern_inum(&universe, index);
    EXPECT_EQ(binary, expr_intern_string(&universe, bytes, sizeof(bytes)));
    EXPECT_EQ(positiveZero, expr_intern_fnum(&universe, 0.0));
    EXPECT_EQ(negativeZero, expr_intern_fnum(&universe, -0.0));
}

TEST_F(ExprPrintTest, ReturningFromChildDoesNotStopSiblings) {
    Entity scalar = expr_intern_inum(&universe, 1);
    Entity skipped = List({ILLEGAL_ENTITY});
    Entity root = List({scalar, skipped, scalar});
    ExprVisitor empty{};
    EXPECT_EQ(EXPR_ERR_ENTITY, expr_visit(&universe, root, &empty, nullptr, nullptr));
    struct State { unsigned calls = 0; Entity skipped; } state{0, skipped};
    ExprVisitor visitor{[](void* context, ExprTraversal* traversal, Entity entity, Tag tag, Expression const* value) {
        auto& state = *static_cast<State*>(context);
        state.calls++;
        if (entity == state.skipped) return;
        expr_visit_default(context, traversal, entity, tag, value);
    }};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &state, nullptr));
    EXPECT_EQ(4u, state.calls);
}

TEST_F(ExprPrintTest, VisitorErrorsDoNotSuppressLaterSiblings) {
    Entity scalar = expr_intern_inum(&universe, 7);
    Entity badTag = expr_intern_inum(&universe, 8);
    Entity root = List({ILLEGAL_ENTITY, List({badTag}), scalar});
    universe.tags[badTag] = EXPR_ILLEGAL;
    struct State { unsigned invalid = 0; unsigned scalars = 0; } state;
    ExprVisitor visitor{[](void* context, ExprTraversal* traversal, Entity entity, Tag tag, Expression const* value) {
        auto& state = *static_cast<State*>(context);
        if (tag == EXPR_ILLEGAL) { state.invalid++; return; }
        if (tag == EXPR_INT_NUMBER) state.scalars++;
        expr_visit_default(context, traversal, entity, tag, value);
    }};
    EXPECT_EQ(EXPR_ERR_ENTITY, expr_visit(&universe, root, &visitor, &state, nullptr));
    EXPECT_EQ(2u, state.invalid);
    EXPECT_EQ(1u, state.scalars);
}

TEST_F(ExprPrintTest, IndentedTreeWithSiblingListsMatchesWholeString) {
    Entity one = expr_intern_inum(&universe, 1);
    Entity two = expr_intern_inum(&universe, 2);
    Entity root = List({List({one, two}), List({List({}), one}), List({two})});
    ExprPrintOptions options{};
    options.indented = 1;
    options.indent_width = 3;
    std::string expected = std::string(R"(
((1 2)
   (() 1)
   (2)))").substr(1);

    EXPECT_EQ(expected, Print(root, &options));
}

TEST_F(ExprPrintTest, StringSinkAppendsWithoutLosingPreviousOutput) {
    ExprStringSink sink{};
    sink.arena = &output;
    Entity first = List({expr_intern_inum(&universe, 1)});
    Entity second = List({expr_intern_string(&universe, "two", 3)});
    ASSERT_EQ(EXPR_OK, expr_print(&universe, first, nullptr, expr_string_write, &sink));
    expr_string_write(&sink, "\n", 1);
    ASSERT_EQ(EXPR_OK, expr_print(&universe, second, nullptr, expr_string_write, &sink));

    EXPECT_EQ("(1)\n(\"two\")", std::string(sink.data, sink.size));
    EXPECT_EQ('\0', sink.data[sink.size]);
}

TEST_F(ExprPrintTest, StringFailureReturnsPlaceholder) {
    Entity root = List({ILLEGAL_ENTITY});
    char const* result = "previous result";
    size_t size = 15;
    ASSERT_EQ(EXPR_ERR_ENTITY, expr_print_string(&universe, root, nullptr, &output,
                                                &result, &size));
    EXPECT_EQ("(#<invalid-expression>)", std::string(result, size));
    EXPECT_EQ('\0', result[size]);
}

TEST_F(ExprPrintTest, ExactDepthBoundaryAndDefaultDepthCap) {
    Entity root = expr_intern_inum(&universe, 9);
    ExprPrintOptions options{};
    options.traversal.max_depth = 2;
    Entity pair = List({root});
    EXPECT_EQ("(9)", Print(pair, &options));
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(List({pair}), &options));
    for (unsigned depth = 0; depth < 256; depth++) root = List({root});
    options.traversal.max_depth = 1000;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
}

TEST_F(ExprPrintTest, NanFormattingUsesPrintf) {
    uint64_t payloads[] = {UINT64_C(0x7ff8000000000001), UINT64_C(0xfff8000000000002)};
    Entity values[2];
    for (unsigned index = 0; index < 2; index++) {
        double value;
        std::memcpy(&value, &payloads[index], sizeof(value));
        values[index] = expr_intern_fnum(&universe, value);
    }
    std::string expected = "(nan -nan)";

    EXPECT_EQ(expected, Print(List({values[0], values[1]})));
}

TEST_F(ExprPrintTest, SkippedSubtreeDoesNotVisitInvalidChildren) {
    Entity root = List({ILLEGAL_ENTITY});
    unsigned calls = 0;
    ExprVisitor visitor{[](void* context, ExprTraversal*, Entity, Tag, Expression const*) {
        ++*static_cast<unsigned*>(context);
    }};

    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &calls, nullptr));
    EXPECT_EQ(1u, calls);
    EXPECT_EQ(EXPR_ERR_ENTITY, Status(root));
}

TEST_F(ExprPrintTest, SharedSubtreePrintsEveryOccurrence) {
    Entity shared = List({expr_intern_inum(&universe, 5)});
    Entity root = List({shared, shared, shared});
    EXPECT_EQ("((5) (5) (5))", Print(root));
}

TEST_F(ExprPrintTest, PrinterDelegationPreservesOverridesAndGenericSubtrees) {
    Entity scalar = expr_intern_inum(&universe, 7);
    Entity generic = List({scalar});
    Entity skipped = expr_intern_inum(&universe, 8);
    Entity root = List({generic, skipped, List({scalar, scalar}), scalar});
    struct State { Entity generic; Entity skipped; unsigned scalars = 0; } state{generic, skipped};
    ExprPrintVisitor visitor{[](void* context, ExprPrinter* printer, Entity entity, Tag tag, Expression const* value) {
        auto& state = *static_cast<State*>(context);
        if (entity == state.generic) {
            expr_printer_generic(printer, entity, tag, value);
            return;
        }
        if (entity == state.skipped) return;
        if (tag == EXPR_INT_NUMBER) {
            state.scalars++;
            expr_printer_write(printer, "number", 6);
            return;
        }
        expr_printer_default(printer, entity, tag, value);
    }};
    ExprStringSink sink{};
    sink.arena = &output;
    EXPECT_EQ(EXPR_OK, expr_print_with_visitor(&universe, root, nullptr, expr_string_write, &sink, &visitor, &state));
    EXPECT_EQ("((7)  (number number) number)", std::string(sink.data, sink.size));
    EXPECT_EQ(3u, state.scalars);
}

TEST_F(ExprPrintTest, ChildVisitorDepthFailureDoesNotLeakToSiblings) {
    Entity scalar = expr_intern_inum(&universe, 7);
    Entity root = List({List({scalar}), scalar});
    struct State { Entity root; unsigned overrides = 0; unsigned scalars = 0; } state{root};
    ExprPrintVisitor visitor{[](void* context, ExprPrinter* printer, Entity entity, Tag tag, Expression const* value) {
        auto& state = *static_cast<State*>(context);
        if (entity == state.root) {
            ExprPrintVisitor child{[](void* context, ExprPrinter* printer, Entity entity, Tag tag, Expression const* value) {
                auto& state = *static_cast<State*>(context);
                state.overrides++;
                expr_printer_default(printer, entity, tag, value);
            }};
            expr_printer_open(printer);
            expr_printer_child_with_visitor(printer, value->entities->entity, &child, context);
            expr_printer_separator(printer, 0);
            expr_printer_child(printer, value->entities->link->entity, EXPR_PRINT_DEFAULT);
            expr_printer_close(printer);
            return;
        }
        if (tag == EXPR_INT_NUMBER) state.scalars++;
        expr_printer_default(printer, entity, tag, value);
    }};
    ExprPrintOptions options{};
    options.traversal.max_depth = 2;
    ExprStringSink sink{};
    sink.arena = &output;
    EXPECT_EQ(EXPR_ERR_LIMIT, expr_print_with_visitor(&universe, root, &options, expr_string_write, &sink, &visitor, &state));
    EXPECT_EQ("((#<invalid-expression>) 7)", std::string(sink.data, sink.size));
    EXPECT_EQ(1u, state.overrides);
    EXPECT_EQ(1u, state.scalars);
}

TEST_F(ExprPrintTest, ExactListLengthMatchesOnlyRequestedSize) {
    Entity scalar = expr_intern_inum(&universe, 1);
    Entity roots[] = {List({}), List({scalar}), List({scalar, scalar}), List({scalar, scalar, scalar})};
    for (uint32_t length = 0; length < 4; length++) {
        EntityList const* list = universe.expressions[roots[length]].entities;
        for (uint32_t requested = 0; requested < 5; requested++) {
            EXPECT_EQ(length == requested, entity_list_has_length(list, requested) != 0);
        }
    }
}

TEST_F(ExprPrintTest, ArenaAllocationsAreDistinctAlignedAndReusable) {
    auto* first = static_cast<unsigned char*>(arena_alloc(&output, 32));
    auto* second = static_cast<unsigned char*>(arena_alloc(&output, 4096));
    EXPECT_NE(first, second);
    EXPECT_EQ(0u, reinterpret_cast<uintptr_t>(first) % 16);
    EXPECT_EQ(0u, reinterpret_cast<uintptr_t>(second) % 16);
    std::memset(first, 42, 32);
    std::memset(second, 7, 4096);
    EXPECT_EQ(42, first[0]);
    arena_free(&output);
    arena_free(&output);
    EXPECT_NE(nullptr, arena_alloc(&output, 8));
}
