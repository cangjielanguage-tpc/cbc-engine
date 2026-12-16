#include <gtest/gtest.h>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <string>
#include <vector>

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
        EXPECT_EQ(EXPR_OK, expr_print_string(&universe, root, options, &output, &text, &size, nullptr));
        return text ? std::string(text, size) : std::string();
    }

    ExprStatus Status(Entity root, ExprPrintOptions const* options = nullptr, ExprDiagnostic* diagnostic = nullptr) {
        char const* text = nullptr;
        size_t size = 0;
        return expr_print_string(&universe, root, options, &output, &text, &size, diagnostic);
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
    (42 1.5 -0.0))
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
    EXPECT_EQ("1.0", Print(expr_intern_fnum(&universe, 1.0)));
    EXPECT_EQ("0.0", Print(expr_intern_fnum(&universe, 0.0)));
    EXPECT_EQ("-0.0", Print(expr_intern_fnum(&universe, -0.0)));
    EXPECT_EQ("inf", Print(expr_intern_fnum(&universe, std::numeric_limits<double>::infinity())));
    EXPECT_EQ("-inf", Print(expr_intern_fnum(&universe, -std::numeric_limits<double>::infinity())));
    uint64_t bits = UINT64_C(0x7ff8000000000042);
    double number;
    std::memcpy(&number, &bits, sizeof(number));
    Entity nan = expr_intern_fnum(&universe, number);
    EXPECT_EQ(nan, expr_intern_fnum(&universe, number));
    EXPECT_EQ("f64:0x7ff8000000000042", Print(nan));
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

TEST_F(ExprPrintTest, ArbitrarySinkAndFixedBuffer) {
    Entity root = List({expr_intern_inum(&universe, 12)});
    auto append = [](void* context, char const* data, size_t size) -> int {
        static_cast<std::string*>(context)->append(data, size);
        return 0;
    };
    std::string text;
    EXPECT_EQ(EXPR_OK, expr_print(&universe, root, nullptr, append, &text, nullptr));
    EXPECT_EQ("(12)", text);
    char bytes[5]{};
    ExprBufferSink sink{bytes, 0, sizeof(bytes)};
    EXPECT_EQ(EXPR_OK, expr_print(&universe, root, nullptr, expr_buffer_write, &sink, nullptr));
    EXPECT_STREQ("(12)", bytes);
    sink = {bytes, 0, 4};
    EXPECT_EQ(EXPR_ERR_WRITE, expr_print(&universe, root, nullptr, expr_buffer_write, &sink, nullptr));
}

TEST_F(ExprPrintTest, SinkFailureAndOutputLimit) {
    Entity root = List({expr_intern_inum(&universe, 42)});
    unsigned calls = 0;
    auto fail = [](void* context, char const*, size_t) -> int { ++*static_cast<unsigned*>(context); return 1; };
    EXPECT_EQ(EXPR_ERR_WRITE, expr_print(&universe, root, nullptr, fail, &calls, nullptr));
    EXPECT_EQ(1u, calls);
    ExprPrintOptions options{};
    options.max_output = 3;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
    options.max_output = 4;
    EXPECT_EQ("(42)", Print(root, &options));
}

TEST_F(ExprPrintTest, InvalidEntitiesTagsAndDiagnosticPath) {
    Entity child = expr_intern_inum(&universe, 1);
    Entity root = List({child, ILLEGAL_ENTITY});
    ExprDiagnostic diagnostic{};
    EXPECT_EQ(EXPR_ERR_ENTITY, Status(root, nullptr, &diagnostic));
    EXPECT_EQ(ILLEGAL_ENTITY, diagnostic.entity);
    EXPECT_EQ(2u, diagnostic.depth);
    EXPECT_EQ(root, diagnostic.path[0]);
    universe.tags[child] = EXPR_ILLEGAL;
    EXPECT_EQ(EXPR_ERR_TAG, Status(child));
    EXPECT_EQ(EXPR_ERR_ENTITY, Status(ILLEGAL_ENTITY));
}

TEST_F(ExprPrintTest, DetectsExpressionAndListLinkCycles) {
    Entity scalar = expr_intern_inum(&universe, 1);
    Entity root = List({scalar});
    EntityList* link = universe.expressions[root].entities;
    link->entity = root;
    EXPECT_EQ(EXPR_ERR_CYCLE, Status(root));
    link->entity = scalar;
    link->link = link;
    EXPECT_EQ(EXPR_ERR_CYCLE, Status(root));
    link->link = nullptr;
    EXPECT_EQ(EXPR_ERR_LIST, Status(root));
}

TEST_F(ExprPrintTest, DepthAndWorkLimits) {
    Entity root = expr_intern_inum(&universe, 1);
    for (unsigned depth = 0; depth < 10; depth++) root = List({root});
    ExprPrintOptions options{};
    options.traversal.max_depth = 4;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
    options.traversal.max_depth = 32;
    options.traversal.max_work = 2;
    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
    EXPECT_EQ("((((((((((1))))))))))", Print(root));
}

TEST_F(ExprPrintTest, VisitorContinueSkipStopAndError) {
    Entity root = List({expr_intern_inum(&universe, 1), expr_intern_inum(&universe, 2)});
    struct State { unsigned count = 0; ExprVisitAction action = EXPR_VISIT_CONTINUE; } state;
    ExprVisitor visitor{[](void* context, ExprTraversal*, Entity, Tag, Expression const*) {
        auto* state = static_cast<State*>(context);
        state->count++;
        return state->action;
    }};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &state, nullptr, nullptr));
    EXPECT_EQ(3u, state.count);
    state = {0, EXPR_VISIT_SKIP_CHILDREN};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &state, nullptr, nullptr));
    EXPECT_EQ(1u, state.count);
    state.action = EXPR_VISIT_STOP;
    EXPECT_EQ(EXPR_STOPPED, expr_visit(&universe, root, &visitor, &state, nullptr, nullptr));
    state.action = EXPR_VISIT_ERROR;
    EXPECT_EQ(EXPR_ERR_VISITOR, expr_visit(&universe, root, &visitor, &state, nullptr, nullptr));
}

TEST_F(ExprPrintTest, VisitorExplicitChildrenMaintainState) {
    Entity root = List({expr_intern_inum(&universe, 1), List({expr_intern_inum(&universe, 2)})});
    std::string state;
    ExprVisitor visitor{[](void* context, ExprTraversal* traversal, Entity, Tag tag, Expression const* value) {
        auto& state = *static_cast<std::string*>(context);
        if (tag == EXPR_LIST) {
            state += '[';
            if (expr_visit_children(traversal, value->entities) != EXPR_OK) return EXPR_VISIT_ERROR;
            state += ']';
        } else state += std::to_string(value->inum);
        return EXPR_VISIT_SKIP_CHILDREN;
    }};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &state, nullptr, nullptr));
    EXPECT_EQ("[1[2]]", state);
}

TEST_F(ExprPrintTest, RejectsInvalidArguments) {
    Entity root = expr_intern_inum(&universe, 1);
    EXPECT_EQ(EXPR_ERR_ARGUMENT, expr_print(&universe, root, nullptr, nullptr, nullptr, nullptr));
    EXPECT_EQ(EXPR_ERR_ARGUMENT, expr_visit(nullptr, root, nullptr, nullptr, nullptr, nullptr));
    EXPECT_EQ(EXPR_ERR_ARGUMENT, expr_print_string(&universe, root, nullptr, &output, nullptr, nullptr, nullptr));
}

TEST_F(ExprPrintTest, FailsAtEveryWriteWithoutFurtherWrites) {
    char bytes[] = {'\0', '"', '\\'};
    Entity root = List({expr_intern_string(&universe, bytes, sizeof(bytes)), List({expr_intern_inum(&universe, 7)})});
    ExprPrintOptions options{};
    options.indented = 1;
    struct Sink { size_t calls; size_t failAt; } sink{0, SIZE_MAX};
    auto write = [](void* context, char const*, size_t) -> int {
        auto& sink = *static_cast<Sink*>(context);
        return ++sink.calls == sink.failAt;
    };
    ASSERT_EQ(EXPR_OK, expr_print(&universe, root, &options, write, &sink, nullptr));
    size_t count = sink.calls;
    for (size_t failAt = 1; failAt <= count; failAt++) {
        sink = {0, failAt};
        EXPECT_EQ(EXPR_ERR_WRITE, expr_print(&universe, root, &options, write, &sink, nullptr));
        EXPECT_EQ(failAt, sink.calls);
    }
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

TEST_F(ExprPrintTest, NullVisitorAndStickyChildStop) {
    Entity root = List({expr_intern_inum(&universe, 1)});
    ExprVisitor empty{};
    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &empty, nullptr, nullptr, nullptr));
    unsigned calls = 0;
    ExprVisitor visitor{[](void* context, ExprTraversal* traversal, Entity, Tag tag, Expression const* value) {
        ++*static_cast<unsigned*>(context);
        if (tag == EXPR_LIST) {
            expr_visit_children(traversal, value->entities);
            return EXPR_VISIT_SKIP_CHILDREN;
        }
        return EXPR_VISIT_STOP;
    }};
    EXPECT_EQ(EXPR_STOPPED, expr_visit(&universe, root, &visitor, &calls, nullptr, nullptr));
    EXPECT_EQ(2u, calls);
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
    ASSERT_EQ(EXPR_OK, expr_print(&universe, first, nullptr, expr_string_write, &sink, nullptr));
    ASSERT_EQ(0, expr_string_write(&sink, "\n", 1));
    ASSERT_EQ(EXPR_OK, expr_print(&universe, second, nullptr, expr_string_write, &sink, nullptr));

    EXPECT_EQ("(1)\n(\"two\")", std::string(sink.data, sink.size));
    EXPECT_EQ('\0', sink.data[sink.size]);
}

TEST_F(ExprPrintTest, StringFailureClearsResultAndReportsRejectedChild) {
    Entity root = List({ILLEGAL_ENTITY});
    char const* result = "previous result";
    size_t size = 15;
    ExprDiagnostic diagnostic{};
    ASSERT_EQ(EXPR_ERR_ENTITY, expr_print_string(&universe, root, nullptr, &output,
                                                &result, &size, &diagnostic));
    EXPECT_EQ(nullptr, result);
    EXPECT_EQ(0u, size);
    EXPECT_EQ(EXPR_ERR_ENTITY, diagnostic.status);
    EXPECT_EQ(ILLEGAL_ENTITY, diagnostic.entity);
    EXPECT_EQ(root, diagnostic.path[0]);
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

TEST_F(ExprPrintTest, DistinctNanPayloadsRemainVisibleInWholeOutput) {
    uint64_t payloads[] = {UINT64_C(0x7ff8000000000001), UINT64_C(0xfff8000000000002)};
    Entity values[2];
    for (unsigned index = 0; index < 2; index++) {
        double value;
        std::memcpy(&value, &payloads[index], sizeof(value));
        values[index] = expr_intern_fnum(&universe, value);
    }
    std::string expected = "(f64:0x7ff8000000000001 f64:0xfff8000000000002)";

    EXPECT_EQ(expected, Print(List({values[0], values[1]})));
}

TEST_F(ExprPrintTest, SkippedSubtreeDoesNotVisitInvalidChildren) {
    Entity root = List({ILLEGAL_ENTITY});
    unsigned calls = 0;
    ExprVisitor visitor{[](void* context, ExprTraversal*, Entity, Tag, Expression const*) {
        ++*static_cast<unsigned*>(context);
        return EXPR_VISIT_SKIP_CHILDREN;
    }};

    EXPECT_EQ(EXPR_OK, expr_visit(&universe, root, &visitor, &calls, nullptr, nullptr));
    EXPECT_EQ(1u, calls);
    EXPECT_EQ(EXPR_ERR_ENTITY, Status(root));
}

TEST_F(ExprPrintTest, FailedBufferAppendPreservesExistingString) {
    char bytes[5] = "abc";
    ExprBufferSink sink{bytes, 3, sizeof(bytes)};

    EXPECT_NE(0, expr_buffer_write(&sink, "de", 2));
    EXPECT_EQ(3u, sink.size);
    EXPECT_STREQ("abc", bytes);
    EXPECT_EQ(0, expr_buffer_write(&sink, "d", 1));
    EXPECT_EQ(4u, sink.size);
    EXPECT_STREQ("abcd", bytes);
}

TEST_F(ExprPrintTest, SharedSubtreeConsumesWorkForEveryOccurrence) {
    Entity shared = List({expr_intern_inum(&universe, 5)});
    Entity root = List({shared, shared, shared});
    ExprPrintOptions options{};
    options.traversal.max_work = 10;

    EXPECT_EQ(EXPR_ERR_LIMIT, Status(root, &options));
    EXPECT_EQ("((5) (5) (5))", Print(root));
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
