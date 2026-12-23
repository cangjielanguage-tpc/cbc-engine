#include "cbc_test_support.h"
#include "cbc_labels.h"
#include <vector>

TEST(CbcLabelsTest, SortedLookupPreservesAllPositionValuesAndFindsDuplicates) {
    CbcLabels labels{};
    cbc_labels_sort(&labels);
    EXPECT_EQ(nullptr, cbc_labels_find(&labels, 1));
    EXPECT_EQ(ILLEGAL_ENTITY, cbc_labels_find_duplicate(&labels));
    CbcLabelEntry entries[] = {{30, UINT32_MAX}, {10, 0}, {20, 42}};
    labels = {entries, 3};
    cbc_labels_sort(&labels);
    ASSERT_NE(nullptr, cbc_labels_find(&labels, 10));
    EXPECT_EQ(0u, cbc_labels_find(&labels, 10)->position);
    EXPECT_EQ(42u, cbc_labels_find(&labels, 20)->position);
    EXPECT_EQ(UINT32_MAX, cbc_labels_find(&labels, 30)->position);
    EXPECT_EQ(nullptr, cbc_labels_find(&labels, 0));
    EXPECT_EQ(nullptr, cbc_labels_find(&labels, 40));
    EXPECT_EQ(ILLEGAL_ENTITY, cbc_labels_find_duplicate(&labels));
    entries[2].name = 10;
    cbc_labels_sort(&labels);
    EXPECT_EQ(10u, cbc_labels_find_duplicate(&labels));
}

TEST_F(CbcApiTest, LargeLabelIndexesSupportForwardBackwardAndTerminalReferences) {
    auto code = cbc_code_create(file);
    std::vector<CbcLabel const*> labels;
    for (unsigned index = 0; index < 512; index++) {
        labels.push_back(cbc_code_new_label(code));
    }
    for (auto label : labels) {
        cbc_code_emit_jump(code, label);
    }
    for (auto label = labels.rbegin(); label != labels.rend(); ++label) {
        cbc_code_bind_label(code, *label);
        cbc_code_emit_jump(code, labels.back());
    }
    auto terminal = cbc_code_new_label(code);
    cbc_code_bind_label(code, terminal);
    auto absent = CBC_INVALID_VALUE_HANDLE;
    auto metadata = cbc_code_metadata(code, terminal, absent, absent, absent, absent, absent, Number(7));
    auto root = File(List({Method(Body(code, empty, List({metadata})))}));
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
}

TEST_F(CbcApiTest, LabelBindingsCannotResolveReferencesInAnotherMethod) {
    auto first = cbc_code_create(file);
    auto bound = cbc_code_new_label(first);
    cbc_code_bind_label(first, bound);
    auto second = cbc_code_create(file);
    cbc_code_emit_jump(second, cbc_code_new_label(second));
    Reject(File(List({Method(Body(first)), Method(Body(second))})), CBC_UNBOUND_LABEL);
}

TEST_F(CbcApiTest, MalformedInstructionsFailBeforeLabelPreparation) {
    auto malformed = List({Text("instr.bind")});
    auto segment = Map({Text("prop.etag"), Text("segment"),
                        Text("prop.instructions"), List({malformed})});
    auto body = cbc_make_method_code_with_metadata(file, segment, zero, zero, zero, zero, zero,
                                                   empty, empty, empty, empty);
    Reject(File(List({Method(body)})), CBC_INVALID_ARITY);
}

TEST_F(CbcApiTest, InstructionErrorsPrecedeUnboundLabelChecks) {
    auto code = cbc_code_create(file);
    cbc_code_emit_jump(code, cbc_code_new_label(code));
    cbc_code_emit_mov(code, CBC_WIDTH_32, 15, 16);
    CbcValidationError error{};
    ASSERT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, Program(code), &error));
    EXPECT_EQ(CBC_INVALID_VALUE, error.code);
    EXPECT_EQ(Number(15), error.entity);
}

TEST_F(CbcApiTest, ForwardBackwardAndRepeatedLabelReferencesValidate) {
    auto code = cbc_code_create(file);
    auto start = cbc_code_new_label(code);
    auto end = cbc_code_new_label(code);
    cbc_code_bind_label(code, start);
    cbc_code_emit_bcc32i(code, CBC_BRANCH_EQ, 1, 0, end);
    cbc_code_emit_jump(code, start);
    cbc_code_emit_jump(code, end);
    cbc_code_bind_label(code, end);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    EXPECT_EQ(6u, cbc_code_instruction_count(code));
    auto root = Program(code);
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
}

TEST_F(CbcApiTest, UnboundLabelReportsTheTargetEntity) {
    auto code = cbc_code_create(file);
    cbc_code_emit_jump(code, cbc_code_new_label(code));
    Reject(Program(code), CBC_UNBOUND_LABEL);
}

TEST_F(CbcApiTest, DuplicateLabelBindingIsRejected) {
    auto code = cbc_code_create(file);
    auto label = cbc_code_new_label(code);
    cbc_code_bind_label(code, label);
    cbc_code_bind_label(code, label);
    Reject(Program(code), CBC_DUPLICATE_LABEL);
}

TEST_F(CbcApiTest, ValidationStopsAtTheFirstInvalidRegister) {
    auto code = cbc_code_create(file);
    cbc_code_emit_mov(code, CBC_WIDTH_32, 15, 16);
    CbcValidationError error{};
    EXPECT_EQ(CBC_SEMANTIC_ERROR, cbc_file_validate(file, Program(code), &error));
    EXPECT_EQ(CBC_INVALID_VALUE, error.code);
    EXPECT_EQ(Number(15), error.entity);
}

TEST_F(CbcApiTest, SelectorBankMismatchIsRejected) {
    auto code = cbc_code_create(file);
    cbc_code_emit_return_ireg(code, CBC_RETURN_FRET32, 1);
    Reject(Program(code), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, UnsupportedBranchComparisonIsRejectedBeforeEncoding) {
    auto code = cbc_code_create(file);
    auto end = cbc_code_new_label(code);
    cbc_code_emit_bcc32_ireg(code, CBC_BRANCH_GT, 1, 2, end);
    cbc_code_bind_label(code, end);
    Reject(Program(code), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, CastMustMatchBothRegisterBanks) {
    auto code = cbc_code_create(file);
    cbc_code_emit_cast_ireg_ireg(code, CBC_CAST_I32, CBC_CAST_F64, 1, 2);
    Reject(Program(code), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, ArithmeticFloatingPointAndMemoryFormsRemainDistinct) {
    auto code = cbc_code_create(file);
    cbc_code_emit_common(code, CBC_COMMON_ADD, CBC_WIDTH_32, 1, 2, 3);
    cbc_code_emit_commoni(code, CBC_COMMON_SUB, CBC_WIDTH_64, 1, 2, -7);
    cbc_code_emit_checked(code, CBC_CHECKED_ADD, CBC_WIDTH_8, 1, 2, 3);
    cbc_code_emit_saturatingi(code, CBC_SATURATING_ADD, CBC_WIDTH_16, 1, 2, 7);
    cbc_code_emit_fmovi(code, CBC_WIDTH_64, 1, 1.5);
    cbc_code_emit_fbin(code, CBC_FBIN_ADD, CBC_WIDTH_64, 1, 2, 3);
    cbc_code_emit_funary(code, CBC_FUNARY_SQRT, CBC_WIDTH_32, 1, 2);
    cbc_code_emit_fpowi(code, CBC_WIDTH_32, 1, 2, 3);
    cbc_code_emit_cast_freg_ireg(code, CBC_CAST_I32, CBC_CAST_F64, 1, 2);
    cbc_code_emit_load_array_ireg(code, CBC_LOAD_32, 1, 2, 3);
    cbc_code_emit_store_array_ireg(code, CBC_STORE_32, 1, 2, 3);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    auto root = Program(code);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    for (auto name : {"instr.common", "instr.commoni", "instr.checked", "instr.saturatingi", "instr.fbin",
                      "instr.funary", "instr.fpowi", "instr.cast.freg.ireg", "instr.load.array.ireg"}) {
        EXPECT_NE(std::string::npos, text.find(name)) << name;
    }
}

TEST_F(CbcApiTest, CompoundCallAndCopyOperandsValidateThroughThePublicApi) {
    auto signature = cbc_make_functional_typesig(file, empty, integer);
    auto owner = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("External"), empty);
    auto method = cbc_make_method_ref(file, owner, Text("call"), signature, empty, none, empty);
    auto arguments = List({cbc_make_ireg(file, 1), cbc_make_freg(file, 2), cbc_make_untyped_slot(file, 0)});
    auto location = List({cbc_make_ireg(file, 1), cbc_make_ireg(file, 2)});
    auto bitfield =
        List({cbc_make_int_immediate(file, 32), cbc_make_int_immediate(file, 32), cbc_make_int_immediate(file, 0),
              cbc_make_int_immediate(file, 0), cbc_make_int_immediate(file, 8)});
    auto code = cbc_code_create(file);
    cbc_code_emit_call_direct(code, method, arguments);
    cbc_code_emit_copy(code, location, location, integer);
    cbc_code_emit_bfx(code, 1, 2, bitfield);
    auto root = Program(code);
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    EXPECT_NE(std::string::npos, text.find("operand.arguments"));
    EXPECT_NE(std::string::npos, text.find("operand.location"));
    EXPECT_NE(std::string::npos, text.find("operand.bitfield"));
}

TEST_F(CbcApiTest, CompoundPayloadArityIsChecked) {
    auto code = cbc_code_create(file);
    auto shortLocation = List({cbc_make_ireg(file, 1)});
    cbc_code_emit_copy(code, shortLocation, shortLocation, integer);
    Reject(Program(code), CBC_INVALID_ARITY);
}

TEST_F(CbcApiTest, MethodReferenceAotFlagsMustAgreeWithItsPayload) {
    auto owner = cbc_make_named_typesig(file, CBC_SYMBOL_TYPE_NAMED, Text("External"), empty);
    auto signature = cbc_make_functional_typesig(file, empty, integer);
    auto aot = cbc_make_aot_direct_call(file, Text("external_call"));
    auto method = cbc_make_method_ref(file, owner, Text("call"), signature, empty, aot, empty);
    auto code = cbc_code_create(file);
    cbc_code_emit_call_direct(code, method, empty);
    Reject(Program(code), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, ExceptionsAndGcMetadataUseMethodLocalSymbolicPositions) {
    auto code = cbc_code_create(file);
    auto start = cbc_code_new_label(code);
    auto state = cbc_code_new_label(code);
    auto handler = cbc_code_new_label(code);
    auto end = cbc_code_new_label(code);
    cbc_code_bind_label(code, start);
    cbc_code_emit_gc_point(code);
    cbc_code_bind_label(code, state);
    cbc_code_emit_jump(code, end);
    cbc_code_bind_label(code, handler);
    cbc_code_emit_catch(code, 2);
    cbc_code_bind_label(code, end);
    cbc_code_emit_return_ireg(code, CBC_RETURN_RET32, 1);
    auto exception = cbc_code_exception_region(code, start, state, handler);
    auto derived = cbc_make_derived_pointer(file, 1, 14);
    auto metadata = cbc_code_metadata(code, state, Number(2), empty, zero, empty, List({derived}), Number(42));
    auto root = File(List({Method(Body(code, List({exception}), List({metadata}), 1))}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    for (auto expected : {"exception.region", "code.metadata", "derived.pointer", "prop.source.line 42"}) {
        EXPECT_NE(std::string::npos, text.find(expected));
    }
}

TEST_F(CbcApiTest, SourceOnlyMetadataPreservesAnExplicitZeroLine) {
    auto code = cbc_code_create(file);
    auto position = cbc_code_new_label(code);
    cbc_code_bind_label(code, position);
    cbc_code_emit_nop(code);
    auto absent = CBC_INVALID_VALUE_HANDLE;
    auto metadata = cbc_code_metadata(code, position, absent, absent, absent, absent, absent, zero);
    auto root = File(List({Method(Body(code, empty, List({metadata})))}));
    ASSERT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    auto text = Print(root);
    EXPECT_NE(std::string::npos, text.find("prop.source.line 0"));
    EXPECT_EQ(std::string::npos, text.find("prop.live.refs.mask"));
}

TEST_F(CbcApiTest, MetadataPositionsFollowBindingOrderNotLabelIdentityOrder) {
    auto code = cbc_code_create(file);
    auto end = cbc_code_new_label(code);
    auto handler = cbc_code_new_label(code);
    auto start = cbc_code_new_label(code);
    cbc_code_bind_label(code, start);
    cbc_code_emit_nop(code);
    cbc_code_bind_label(code, handler);
    cbc_code_emit_catch(code, 2);
    cbc_code_bind_label(code, end);
    auto exception = cbc_code_exception_region(code, start, handler, handler);
    auto absent = CBC_INVALID_VALUE_HANDLE;
    auto first = cbc_code_metadata(code, start, absent, absent, absent, absent, absent, Number(10));
    auto terminal = cbc_code_metadata(code, end, absent, absent, absent, absent, absent, Number(20));
    auto root = File(List({Method(Body(code, List({exception}), List({terminal, first})))}));
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
}

TEST_F(CbcApiTest, EmptyMethodsHaveNoLabelPositions) {
    auto code = cbc_code_create(file);
    auto root = Program(code);
    EXPECT_EQ(CBC_SUCCESS, cbc_file_validate(file, root, nullptr));
}

TEST_F(CbcApiTest, MetadataRejectsUnboundPositions) {
    auto code = cbc_code_create(file);
    auto metadata = cbc_code_metadata(code, cbc_code_new_label(code), Number(2), empty, zero, empty, empty, zero);
    Reject(File(List({Method(Body(code, empty, List({metadata})))})), CBC_UNBOUND_LABEL);
}

TEST_F(CbcApiTest, MetadataRejectsAliasedInstructionPositions) {
    auto code = cbc_code_create(file);
    auto first = cbc_code_new_label(code);
    auto alias = cbc_code_new_label(code);
    cbc_code_bind_label(code, first);
    cbc_code_bind_label(code, alias);
    cbc_code_emit_nop(code);
    auto one = cbc_code_metadata(code, first, Number(2), empty, zero, empty, empty, zero);
    auto two = cbc_code_metadata(code, alias, Number(2), empty, zero, empty, empty, zero);
    Reject(File(List({Method(Body(code, empty, List({one, two})))})), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, MetadataSlotsMustFitTheEnclosingMethod) {
    auto code = cbc_code_create(file);
    auto position = cbc_code_new_label(code);
    cbc_code_bind_label(code, position);
    auto metadata = cbc_code_metadata(code, position, zero, List({Number(1)}), zero, empty, empty, zero);
    Reject(File(List({Method(Body(code, empty, List({metadata}), 1))})), CBC_INVALID_VALUE);
}

TEST_F(CbcApiTest, DerivedPointersNeedARootBaseAndNonRootDestination) {
    auto code = cbc_code_create(file);
    auto position = cbc_code_new_label(code);
    cbc_code_bind_label(code, position);
    auto metadata =
        cbc_code_metadata(code, position, zero, empty, zero, empty, List({cbc_make_derived_pointer(file, 1, 2)}), zero);
    Reject(File(List({Method(Body(code, empty, List({metadata})))})), CBC_INVALID_COMBINATION);
}

TEST_F(CbcApiTest, ReversedExceptionIntervalsAreRejectedWithoutUnsafeFollowupReads) {
    auto code = cbc_code_create(file);
    auto start = cbc_code_new_label(code);
    auto end = cbc_code_new_label(code);
    auto handler = cbc_code_new_label(code);
    cbc_code_bind_label(code, end);
    cbc_code_emit_nop(code);
    cbc_code_bind_label(code, start);
    cbc_code_emit_nop(code);
    cbc_code_bind_label(code, handler);
    auto exception = cbc_code_exception_region(code, start, end, handler);
    Reject(File(List({Method(Body(code, List({exception})))})), CBC_INVALID_COMBINATION);
}
