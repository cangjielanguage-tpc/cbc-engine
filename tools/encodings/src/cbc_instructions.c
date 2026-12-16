#include "cbc_instructions.h"
#include "cbc_encode.h"
#include "errors.h"
#include "expressions.h"
#include <stdalign.h>
#include <stdint.h>
#include <string.h>

#define MAX_OPERAND_COUNT 8

typedef struct {
    char const*    name;
    alignas(8) CbcOperandKind operands[MAX_OPERAND_COUNT];
} Schema;

static Schema schemas[] = {
    [CBC_INSTR_MOVE]                        = { "instr.move",                        { CBC_MOVE_OP, CBC_OPERAND_REGISTER, CBC_OPERAND_REGISTER, 0 } },
    [CBC_INSTR_FLOAT]                       = { "instr.float",                       { CBC_FLOAT_OP, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_FLOAT_MATH]                  = { "instr.float.math",                  { CBC_FLOAT_MATH_OP, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_FLOAT_POWI]                  = { "instr.float.powi",                  { CBC_FLOAT_POWI_OP, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COMMON]                      = { "instr.common",                      { CBC_COMMON_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COMMONI]                     = { "instr.commoni",                     { CBC_COMMON_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_CHECKED]                     = { "instr.checked",                     { CBC_CHECKED_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CHECKEDI]                    = { "instr.checkedi",                    { CBC_CHECKED_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_SATURATING]                  = { "instr.saturating",                  { CBC_SATURATING_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_SATURATINGI]                 = { "instr.saturatingi",                 { CBC_SATURATING_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_CAST]                        = { "instr.cast",                        { CBC_CAST_OP, CBC_OPERAND_REGISTER, CBC_OPERAND_REGISTER, 0 } },
    [CBC_INSTR_CHECKED_CAST]                = { "instr.checked.cast",                { CBC_CAST_OP, CBC_OPERAND_REGISTER, CBC_OPERAND_REGISTER, 0 } },
    [CBC_INSTR_BCC32]                       = { "instr.bcc32",                       { CBC_BRANCH_OP, CBC_OPERAND_REGISTER, CBC_OPERAND_REGISTER, CBC_OPERAND_INSTRUCTION_NUMBER, 0 } },
    [CBC_INSTR_SCC32]                       = { "instr.scc32",                       { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_REGISTER, CBC_OPERAND_REGISTER, 0 } },
    [CBC_INSTR_BCC32I]                      = { "instr.bcc32i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, CBC_OPERAND_INSTRUCTION_NUMBER, 0 } },
    [CBC_INSTR_SCC32I]                      = { "instr.scc32i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_BCC64]                       = { "instr.bcc64",                       { CBC_BRANCH_OP, CBC_OPERAND_REGISTER, CBC_OPERAND_REGISTER, CBC_OPERAND_INSTRUCTION_NUMBER, 0 } },
    [CBC_INSTR_SCC64]                       = { "instr.scc64",                       { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_REGISTER, CBC_OPERAND_REGISTER, 0 } },
    [CBC_INSTR_BCC64I]                      = { "instr.bcc64i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, CBC_OPERAND_INSTRUCTION_NUMBER, 0 } },
    [CBC_INSTR_SCC64I]                      = { "instr.scc64i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_BCC16]                       = { "instr.bcc16",                       { CBC_BRANCH_OP, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_INSTRUCTION_NUMBER, 0 } },
    [CBC_INSTR_SCC16]                       = { "instr.scc16",                       { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_LOAD_ARRAY]                  = { "instr.load.array",                  { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LOAD_RAW_MEMORY]             = { "instr.load.raw.memory",             { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_LOAD_TAIL_PARAM]             = { "instr.load.tail.param",             { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_LOAD_UNTYPED]                = { "instr.load.untyped",                { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_REGISTER, CBC_OPERAND_UNTYPED_SLOT, 0 } },
    [CBC_INSTR_STORE_ARRAY]                 = { "instr.store.array",                 { CBC_STORE_ACCESS_KIND, CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_STORE_RAW_MEMORY]            = { "instr.store.raw.memory",            { CBC_STORE_ACCESS_KIND, CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_STORE_UNTYPED]               = { "instr.store.untyped",               { CBC_STORE_ACCESS_KIND, CBC_OPERAND_REGISTER, CBC_OPERAND_UNTYPED_SLOT, 0 } },
    [CBC_INSTR_RETURN]                      = { "instr.return",                      { CBC_RETURN_OP, CBC_OPERAND_REGISTER, 0 } },
    [CBC_INSTR_NOP]                         = { "instr.nop",                         { 0 } },
    [CBC_INSTR_MOV_REF]                     = { "instr.mov.ref",                     { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_MOV_BP_LOCAL]                = { "instr.mov.bp.local",                { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_MOV_BP]                      = { "instr.mov.bp",                      { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_JUMP]                        = { "instr.jump",                        { CBC_OPERAND_INSTRUCTION_NUMBER, 0 } },
    [CBC_INSTR_NULL_CHECK]                  = { "instr.null.check",                  { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_DIVISOR_CHECK]               = { "instr.divisor.check",               { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CATCH]                       = { "instr.catch",                       { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_THROW]                       = { "instr.throw",                       { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_SPAWN]                       = { "instr.spawn",                       { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_SPAWN_FUTURE]                = { "instr.spawn.future",                { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_NEW_OBJ]                     = { "instr.new.obj",                     { CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_NEW_OBJ_GENERIC]             = { "instr.new.obj.generic",             { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_NEW_CLOSURE]                 = { "instr.new.closure",                 { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_NEW_CLOSURE_GENERIC]         = { "instr.new.closure.generic",         { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_LOAD_TYPE_INFO_SIG]          = { "instr.load.type.info.sig",          { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_LOAD_TYPE_INFO_GENERIC]      = { "instr.load.type.info.generic",      { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_TYPE_ARG]                    = { "instr.type.arg",                    { CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_BOX]                         = { "instr.box",                         { CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_BOX_REC]                     = { "instr.box.rec",                     { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_BOX_TYPED]                   = { "instr.box.typed",                   { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_BOX_GENERIC]                 = { "instr.box.generic",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_BOX_TYPED_GENERIC]           = { "instr.box.typed.generic",           { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_UNBOX]                       = { "instr.unbox",                       { CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_UNBOX_REC]                   = { "instr.unbox.rec",                   { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_UNBOX_TYPED]                 = { "instr.unbox.typed",                 { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_OFFSET]                      = { "instr.offset",                      { CBC_OPERAND_IREG, CBC_OPERAND_FIELD, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_ADD_OFFSET]                  = { "instr.add.offset",                  { CBC_OPERAND_IREG, CBC_OPERAND_FIELD, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_TAG_GENERIC]                 = { "instr.tag.generic",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_PAYLOAD_GENERIC]             = { "instr.payload.generic",             { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_TYPE_INFOS, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_NEW_NONE_GENERIC]            = { "instr.new.none.generic",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_NEW_SOME_GENERIC]            = { "instr.new.some.generic",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_TYPE_INFOS, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_ASSIGN_GENERIC]              = { "instr.assign.generic",              { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_INSTANCE_OF_GENERIC]         = { "instr.instance.of.generic",         { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CALL_DIRECT]                 = { "instr.call.direct",                 { CBC_OPERAND_METHOD, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_CALL_VIRT]                   = { "instr.call.virt",                   { CBC_OPERAND_METHOD, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_CALL_INTERF]                 = { "instr.call.interf",                 { CBC_OPERAND_METHOD, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_CALL_INTERF_GENERIC]         = { "instr.call.interf.generic",         { CBC_OPERAND_OUTER_TI, CBC_OPERAND_METHOD, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_CALL_CLOSURE]                = { "instr.call.closure",                { CBC_OPERAND_SIGNATURE, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_CALL_CLOSURE_GENERIC]        = { "instr.call.closure.generic",        { CBC_OPERAND_SIGNATURE, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_PREPARE_RECORD]              = { "instr.prepare.record",              { CBC_OPERAND_TYPED_SLOT, 0 } },
    [CBC_INSTR_TYPE_SIZE_SIG]               = { "instr.type.size.sig",               { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_TYPE_ALIGN_SIG]              = { "instr.type.align.sig",              { CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_TYPE_SIZE]                   = { "instr.type.size",                   { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_TYPE_ALIGN]                  = { "instr.type.align",                  { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LOAD_STACK_REC]              = { "instr.load.stack.rec",              { CBC_OPERAND_IREG, CBC_OPERAND_TYPED_SLOT, 0 } },
    [CBC_INSTR_NEW_ARRAY]                   = { "instr.new.array",                   { CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_NEW_ARRAY_GENERIC]           = { "instr.new.array.generic",           { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LOAD_TYPE_INFO_OBJ]          = { "instr.load.type.info.obj",          { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_INSTANCE_OF]                 = { "instr.instance.of",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_GC_POINT]                    = { "instr.gc.point",                    { 0 } },
    [CBC_INSTR_INIT_STRING]                 = { "instr.init.string",                 { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_STRING, 0 } },
    [CBC_INSTR_ARRAY_LENGTH]                = { "instr.array.length",                { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_ARRAY_INDEX_CHECK]           = { "instr.array.index.check",           { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_STORE_UNTYPED_IMM]           = { "instr.store.untyped.imm",           { CBC_OPERAND_INT_IMMEDIATE, CBC_OPERAND_UNTYPED_SLOT, 0 } },
    [CBC_INSTR_BFX]                         = { "instr.bfx",                         { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_BITFIELD, 0 } },
    [CBC_INSTR_ATOMIC_LOAD]                 = { "instr.atomic.load",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_STORE]                = { "instr.atomic.store",                { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_CAS]                         = { "instr.cas",                         { CBC_OPERAND_IREG, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LEA]                         = { "instr.lea",                         { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LEA_STATIC]                  = { "instr.lea.static",                  { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LEA_GENERIC]                 = { "instr.lea.generic",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LEA_BOX]                     = { "instr.lea.box",                     { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COPY]                        = { "instr.copy",                        { CBC_OPERAND_LOCATION, CBC_OPERAND_LOCATION, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_COPY_GENERIC]                = { "instr.copy.generic",                { CBC_OPERAND_LOCATION, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_INDEX]                       = { "instr.index",                       { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_INDEX_GENERIC]               = { "instr.index.generic",               { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CONST_INDEX_GENERIC]         = { "instr.const.index.generic",         { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_ZERO_VALUE]                  = { "instr.zero.value",                  { CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LEA_CFOREIGN]                = { "instr.lea.cforeign",                { CBC_OPERAND_IREG, CBC_OPERAND_METHOD, 0 } },
    [CBC_INSTR_CALL_INDIRECT]               = { "instr.call.indirect",               { CBC_OPERAND_IREG, CBC_OPERAND_METHOD, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_ATOMIC_SWAP]                 = { "instr.atomic.swap",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_ADD]            = { "instr.atomic.fetch.add",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_SUB]            = { "instr.atomic.fetch.sub",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_AND]            = { "instr.atomic.fetch.and",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_OR]             = { "instr.atomic.fetch.or",             { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_XOR]            = { "instr.atomic.fetch.xor",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD]                          = { "instr.ld",                          { CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_STATIC]                   = { "instr.ld.static",                   { CBC_OPERAND_REGISTER, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_TYPED]                    = { "instr.ld.typed",                    { CBC_OPERAND_REGISTER, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_DERIVED]                  = { "instr.ld.derived",                  { CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_GENERIC]                  = { "instr.ld.generic",                  { CBC_OPERAND_REGISTER, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST]                          = { "instr.st",                          { CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_STATIC]                   = { "instr.st.static",                   { CBC_OPERAND_REGISTER, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_TYPED]                    = { "instr.st.typed",                    { CBC_OPERAND_REGISTER, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_DERIVED]                  = { "instr.st.derived",                  { CBC_OPERAND_REGISTER, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_GENERIC]                  = { "instr.st.generic",                  { CBC_OPERAND_REGISTER, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_COPY_LOCAL]                  = { "instr.copy.local",                  { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_COPY_LOCAL_GENERIC]          = { "instr.copy.local.generic",          { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COPY_FROM_LOCAL]             = { "instr.copy.from.local",             { CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_COPY_FROM_LOCAL_GENERIC]     = { "instr.copy.from.local.generic",     { CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COPY_TO_LOCAL]               = { "instr.copy.to.local",               { CBC_OPERAND_IREG, CBC_OPERAND_LOCATION, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_COPY_TO_LOCAL_GENERIC]       = { "instr.copy.to.local.generic",       { CBC_OPERAND_IREG, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COPY_TYPE_SLOT]              = { "instr.copy.type.slot",              { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_TYPED_SLOT, 0 } },
    [CBC_INSTR_COPY_TYPE_SLOT_GENERIC]      = { "instr.copy.type.slot.generic",      { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COPY_FROM_TYPE_SLOT]         = { "instr.copy.from.type.slot",         { CBC_OPERAND_LOCATION, CBC_OPERAND_TYPED_SLOT, 0 } },
    [CBC_INSTR_COPY_FROM_TYPE_SLOT_GENERIC] = { "instr.copy.from.type.slot.generic", { CBC_OPERAND_LOCATION, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COPY_TO_TYPE_SLOT]           = { "instr.copy.to.type.slot",           { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_LOCATION, 0 } },
    [CBC_INSTR_COPY_TO_TYPE_SLOT_GENERIC]   = { "instr.copy.to.type.slot.generic",   { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, 0 } },
};

static char const* const operand_names[] = {
    [0]                              = "operand.none",
    [CBC_OPERAND_IREG]               = "operand.ireg",
    [CBC_OPERAND_FREG]               = "operand.freg",
    [CBC_OPERAND_TYPED_SLOT]         = "operand.typed.slot",
    [CBC_OPERAND_UNTYPED_SLOT]       = "operand.untyped.slot",
    [CBC_OPERAND_INT_IMMEDIATE]      = "operand.int.immediate",
    [CBC_OPERAND_FLOAT_IMMEDIATE]    = "operand.float.immediate",
    [CBC_OPERAND_INSTRUCTION_NUMBER] = "operand.instruction.number",
    [CBC_OPERAND_FIELD]              = "operand.field",
    [CBC_OPERAND_METHOD]             = "operand.method",
    [CBC_OPERAND_SIGNATURE]          = "operand.signature",
    [CBC_OPERAND_STRING]             = "operand.string",
    [CBC_OPERAND_RAW_DATA]           = "operand.raw.data",
    [CBC_OPERAND_ARGUMENTS]          = "operand.arguments",
    [CBC_OPERAND_LOCATION]           = "operand.location",
    [CBC_OPERAND_TYPE_INFOS]         = "operand.type.infos",
    [CBC_MOVE_OP]                    = "operand.move.op",
    [CBC_FLOAT_OP]                   = "operand.float.op",
    [CBC_FLOAT_MATH_OP]              = "operand.float.math.op",
    [CBC_FLOAT_POWI_OP]              = "operand.float.powi.op",
    [CBC_COMMON_OP]                  = "operand.common.op",
    [CBC_CHECKED_OP]                 = "operand.checked.op",
    [CBC_SATURATING_OP]              = "operand.saturating.op",
    [CBC_CAST_OP]                    = "operand.cast.op",
    [CBC_BRANCH_OP]                  = "operand.branch.op",
    [CBC_LOAD_ACCESS_KIND]           = "operand.load.access.kind",
    [CBC_STORE_ACCESS_KIND]          = "operand.store.access.kind",
    [CBC_RETURN_OP]                  = "operand.return.op",
    [CBC_OPERAND_BITFIELD]           = "operand.bitfield",
};

static Entity intern_name(CbcEncoder* encoder, char const* name) {
    return expr_intern_string(&encoder->exprs_universe, name, (uint32_t) strlen(name));
}

Entity cbc_encode_operand(CbcEncoder* encoder, CbcOperandKind kind, Entity payload) {
    if ((uint32_t) kind >= CBC_OPERAND_COUNT) xdie("invalid operand kind");
    Entity elements[] = { intern_name(encoder, operand_names[kind]), payload };
    return cbc_encode_list(encoder, elements, 2);
}

Entity cbc_encode_ireg(CbcEncoder* encoder, uint32_t number) {
    return cbc_encode_operand(encoder, CBC_OPERAND_IREG, expr_intern_inum(&encoder->exprs_universe, number));
}

Entity cbc_encode_freg(CbcEncoder* encoder, uint32_t number) {
    return cbc_encode_operand(encoder, CBC_OPERAND_FREG, expr_intern_inum(&encoder->exprs_universe, number));
}

Entity cbc_encode_int_immediate(CbcEncoder* encoder, int64_t value) {
    return cbc_encode_operand(encoder, CBC_OPERAND_INT_IMMEDIATE, expr_intern_inum(&encoder->exprs_universe, (uint64_t) value));
}

Entity cbc_encode_float_immediate(CbcEncoder* encoder, double value) {
    return cbc_encode_operand(encoder, CBC_OPERAND_FLOAT_IMMEDIATE, expr_intern_fnum(&encoder->exprs_universe, value));
}

Entity cbc_encode_instruction_number(CbcEncoder* encoder, uint32_t number) {
    return cbc_encode_operand(encoder, CBC_OPERAND_INSTRUCTION_NUMBER, expr_intern_inum(&encoder->exprs_universe, number));
}

Entity cbc_encode_operand_group(CbcEncoder* encoder, CbcOperandKind kind, Entity const* operands, uint32_t count) {
    if (count != 0 && !operands) xdie("missing group elements");
    Entity payload = cbc_encode_list(encoder, operands, count);
    return cbc_encode_operand(encoder, kind, payload);
}

char const* cbc_instruction_name(CbcInstruction instruction) {
    if ((uint32_t) instruction >= CBC_INSTR_COUNT) xdie("invalid instruction kind");
    return schemas[instruction].name;
}

uint32_t cbc_instruction_arity(CbcInstruction instruction) {
    for (int i = 0; i < MAX_OPERAND_COUNT; i++) {
        if (schemas[instruction].operands[i] == 0) return i;
    }
    return MAX_OPERAND_COUNT;
}

CbcOperandKind cbc_instruction_operand_kind(CbcInstruction instruction, uint32_t index) {
    if (index >= cbc_instruction_arity(instruction)) xdie("invalid operand index");
    return schemas[instruction].operands[index];
}

Entity cbc_encode_enum(CbcEncoder* encoder, CbcOperandKind kind, char const* value) {
    if (kind < CBC_MOVE_OP || kind > CBC_RETURN_OP) xdie("invalid enum operand kind");
    if (!value) xdie("missing enum value");
    return cbc_encode_operand(encoder, kind, intern_name(encoder, value));
}

static EntityList* cons_intern(CbcEncoder* encoder, EntityList* list, Entity entity) {
    return entity_cons_intern(&encoder->exprs_universe.entity_list_table, entity, list);
}

Entity cbc_encode_instruction(CbcEncoder* encoder, CbcInstruction instruction, Entity const* operands, uint32_t count) {
    char const* name = cbc_instruction_name(instruction);
    Entity ename     = intern_name(encoder, name);

    EntityList* list = &entity_list_dummy;
    for (int64_t i = count; i > 0; i--) {
        list = cons_intern(encoder, list, operands[i - 1]);
    }
    list = cons_intern(encoder, list, ename);
    return expr_intern_list(&encoder->exprs_universe, list);
}
