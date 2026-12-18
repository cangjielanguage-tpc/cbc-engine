#include "cbc_instructions.h"
#include "cbc_selectors.h"
#include "cbc_encode.h"
#include "errors.h"
#include "expressions.h"
#include <stdint.h>
#include <string.h>

static CbcInstructionSchema const schemas[] = {
    [CBC_INSTR_MOV]                         = { "instr.mov",                         { CBC_INTEGER_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_FMOV]                        = { "instr.fmov",                        { CBC_FLOAT_WIDTH, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_I2F]                         = { "instr.i2f",                         { CBC_FLOAT_WIDTH, CBC_OPERAND_FREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_F2I]                         = { "instr.f2i",                         { CBC_FLOAT_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_MOVI]                        = { "instr.movi",                        { CBC_INTEGER_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_FMOVI]                       = { "instr.fmovi",                       { CBC_FLOAT_WIDTH, CBC_OPERAND_FREG, CBC_OPERAND_FLOAT_IMMEDIATE, 0 } },
    [CBC_INSTR_FBIN]                        = { "instr.fbin",                        { CBC_FBIN_OP, CBC_FLOAT_WIDTH, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_FUNARY]                      = { "instr.funary",                      { CBC_FUNARY_OP, CBC_FLOAT_WIDTH, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_FPOWI]                       = { "instr.fpowi",                       { CBC_FLOAT_WIDTH, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COMMON]                      = { "instr.common",                      { CBC_COMMON_OP, CBC_INTEGER_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_COMMONI]                     = { "instr.commoni",                     { CBC_COMMON_OP, CBC_INTEGER_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_CHECKED]                     = { "instr.checked",                     { CBC_CHECKED_OP, CBC_ARITHMETIC_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CHECKEDI]                    = { "instr.checkedi",                    { CBC_CHECKED_OP, CBC_ARITHMETIC_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_SATURATING]                  = { "instr.saturating",                  { CBC_SATURATING_OP, CBC_ARITHMETIC_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_SATURATINGI]                 = { "instr.saturatingi",                 { CBC_SATURATING_OP, CBC_ARITHMETIC_WIDTH, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_CAST_IREG_IREG]              = { "instr.cast.ireg.ireg",              { CBC_CAST_FROM, CBC_CAST_TO, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CAST_FREG_IREG]              = { "instr.cast.freg.ireg",              { CBC_CAST_FROM, CBC_CAST_TO, CBC_OPERAND_FREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CAST_IREG_FREG]              = { "instr.cast.ireg.freg",              { CBC_CAST_FROM, CBC_CAST_TO, CBC_OPERAND_IREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_CAST_FREG_FREG]              = { "instr.cast.freg.freg",              { CBC_CAST_FROM, CBC_CAST_TO, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_CHECKED_CAST_IREG_IREG]      = { "instr.checked.cast.ireg.ireg",      { CBC_CAST_FROM, CBC_CAST_TO, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_CHECKED_CAST_IREG_FREG]      = { "instr.checked.cast.ireg.freg",      { CBC_CAST_FROM, CBC_CAST_TO, CBC_OPERAND_IREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_BCC32_IREG]                  = { "instr.bcc32.ireg",                  { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_BCC32_FREG]                  = { "instr.bcc32.freg",                  { CBC_BRANCH_OP, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_SCC32_IREG]                  = { "instr.scc32.ireg",                  { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_SCC32_FREG]                  = { "instr.scc32.freg",                  { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_BCC32I]                      = { "instr.bcc32i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_SCC32I]                      = { "instr.scc32i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_BCC64_IREG]                  = { "instr.bcc64.ireg",                  { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_BCC64_FREG]                  = { "instr.bcc64.freg",                  { CBC_BRANCH_OP, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_SCC64_IREG]                  = { "instr.scc64.ireg",                  { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_SCC64_FREG]                  = { "instr.scc64.freg",                  { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_BCC64I]                      = { "instr.bcc64i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_SCC64I]                      = { "instr.scc64i",                      { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_BCC16]                       = { "instr.bcc16",                       { CBC_BRANCH_OP, CBC_OPERAND_FREG, CBC_OPERAND_FREG, CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_SCC16]                       = { "instr.scc16",                       { CBC_BRANCH_OP, CBC_OPERAND_IREG, CBC_OPERAND_FREG, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_LOAD_ARRAY_IREG]             = { "instr.load.array.ireg",             { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LOAD_ARRAY_FREG]             = { "instr.load.array.freg",             { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LOAD_RAW_MEMORY_IREG]        = { "instr.load.raw.memory.ireg",        { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_LOAD_RAW_MEMORY_FREG]        = { "instr.load.raw.memory.freg",        { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_LOAD_TAIL_PARAM_IREG]        = { "instr.load.tail.param.ireg",        { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_LOAD_TAIL_PARAM_FREG]        = { "instr.load.tail.param.freg",        { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_LOAD_UNTYPED_IREG]           = { "instr.load.untyped.ireg",           { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_IREG, CBC_OPERAND_UNTYPED_SLOT, 0 } },
    [CBC_INSTR_LOAD_UNTYPED_FREG]           = { "instr.load.untyped.freg",           { CBC_LOAD_ACCESS_KIND, CBC_OPERAND_FREG, CBC_OPERAND_UNTYPED_SLOT, 0 } },
    [CBC_INSTR_STORE_ARRAY_IREG]            = { "instr.store.array.ireg",            { CBC_STORE_ACCESS_KIND, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_STORE_ARRAY_FREG]            = { "instr.store.array.freg",            { CBC_STORE_ACCESS_KIND, CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_STORE_RAW_MEMORY_IREG]       = { "instr.store.raw.memory.ireg",       { CBC_STORE_ACCESS_KIND, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_STORE_RAW_MEMORY_FREG]       = { "instr.store.raw.memory.freg",       { CBC_STORE_ACCESS_KIND, CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_INT_IMMEDIATE, 0 } },
    [CBC_INSTR_STORE_UNTYPED_IREG]          = { "instr.store.untyped.ireg",          { CBC_STORE_ACCESS_KIND, CBC_OPERAND_IREG, CBC_OPERAND_UNTYPED_SLOT, 0 } },
    [CBC_INSTR_STORE_UNTYPED_FREG]          = { "instr.store.untyped.freg",          { CBC_STORE_ACCESS_KIND, CBC_OPERAND_FREG, CBC_OPERAND_UNTYPED_SLOT, 0 } },
    [CBC_INSTR_RETURN_IREG]                 = { "instr.return.ireg",                 { CBC_RETURN_OP, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_RETURN_FREG]                 = { "instr.return.freg",                 { CBC_RETURN_OP, CBC_OPERAND_FREG, 0 } },
    [CBC_INSTR_NOP]                         = { "instr.nop",                         { 0 } },
    [CBC_INSTR_MOV_REF]                     = { "instr.mov.ref",                     { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_MOV_BP_LOCAL]                = { "instr.mov.bp.local",                { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_MOV_BP]                      = { "instr.mov.bp",                      { CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_JUMP]                        = { "instr.jump",                        { CBC_OPERAND_LABEL, 0 } },
    [CBC_INSTR_BIND]                        = { "instr.bind",                        { CBC_OPERAND_LABEL, 0 } },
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
    [CBC_INSTR_BOX_IREG]                    = { "instr.box.ireg",                    { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_BOX_FREG]                    = { "instr.box.freg",                    { CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_BOX_REC]                     = { "instr.box.rec",                     { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_BOX_TYPED]                   = { "instr.box.typed",                   { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_BOX_GENERIC]                 = { "instr.box.generic",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_BOX_TYPED_GENERIC]           = { "instr.box.typed.generic",           { CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_UNBOX_IREG]                  = { "instr.unbox.ireg",                  { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
    [CBC_INSTR_UNBOX_FREG]                  = { "instr.unbox.freg",                  { CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_SIGNATURE, 0 } },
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
    [CBC_INSTR_ZERO_VALUE_IREG]             = { "instr.zero.value.ireg",             { CBC_OPERAND_IREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_ZERO_VALUE_FREG]             = { "instr.zero.value.freg",             { CBC_OPERAND_FREG, CBC_OPERAND_IREG, 0 } },
    [CBC_INSTR_LEA_CFOREIGN]                = { "instr.lea.cforeign",                { CBC_OPERAND_IREG, CBC_OPERAND_METHOD, 0 } },
    [CBC_INSTR_CALL_INDIRECT]               = { "instr.call.indirect",               { CBC_OPERAND_IREG, CBC_OPERAND_METHOD, CBC_OPERAND_ARGUMENTS, 0 } },
    [CBC_INSTR_ATOMIC_SWAP]                 = { "instr.atomic.swap",                 { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_ADD]            = { "instr.atomic.fetch.add",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_SUB]            = { "instr.atomic.fetch.sub",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_AND]            = { "instr.atomic.fetch.and",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_OR]             = { "instr.atomic.fetch.or",             { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ATOMIC_FETCH_XOR]            = { "instr.atomic.fetch.xor",            { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_IREG]                     = { "instr.ld.ireg",                     { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_FREG]                     = { "instr.ld.freg",                     { CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_STATIC_IREG]              = { "instr.ld.static.ireg",              { CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_STATIC_FREG]              = { "instr.ld.static.freg",              { CBC_OPERAND_FREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_TYPED_IREG]               = { "instr.ld.typed.ireg",               { CBC_OPERAND_IREG, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_TYPED_FREG]               = { "instr.ld.typed.freg",               { CBC_OPERAND_FREG, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_DERIVED_IREG]             = { "instr.ld.derived.ireg",             { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_DERIVED_FREG]             = { "instr.ld.derived.freg",             { CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_GENERIC_IREG]             = { "instr.ld.generic.ireg",             { CBC_OPERAND_IREG, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_LD_GENERIC_FREG]             = { "instr.ld.generic.freg",             { CBC_OPERAND_FREG, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_IREG]                     = { "instr.st.ireg",                     { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_FREG]                     = { "instr.st.freg",                     { CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_STATIC_IREG]              = { "instr.st.static.ireg",              { CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_STATIC_FREG]              = { "instr.st.static.freg",              { CBC_OPERAND_FREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_TYPED_IREG]               = { "instr.st.typed.ireg",               { CBC_OPERAND_IREG, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_TYPED_FREG]               = { "instr.st.typed.freg",               { CBC_OPERAND_FREG, CBC_OPERAND_TYPED_SLOT, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_DERIVED_IREG]             = { "instr.st.derived.ireg",             { CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_DERIVED_FREG]             = { "instr.st.derived.freg",             { CBC_OPERAND_FREG, CBC_OPERAND_IREG, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_GENERIC_IREG]             = { "instr.st.generic.ireg",             { CBC_OPERAND_IREG, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
    [CBC_INSTR_ST_GENERIC_FREG]             = { "instr.st.generic.freg",             { CBC_OPERAND_FREG, CBC_OPERAND_LOCATION, CBC_OPERAND_IREG, CBC_OPERAND_FIELD, 0 } },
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
    [0]                           = "operand.none",
    [CBC_OPERAND_IREG]            = "operand.ireg",
    [CBC_OPERAND_FREG]            = "operand.freg",
    [CBC_OPERAND_TYPED_SLOT]      = "operand.typed.slot",
    [CBC_OPERAND_UNTYPED_SLOT]    = "operand.untyped.slot",
    [CBC_OPERAND_INT_IMMEDIATE]   = "operand.int.immediate",
    [CBC_OPERAND_FLOAT_IMMEDIATE] = "operand.float.immediate",
    [CBC_OPERAND_LABEL]           = "operand.label",
    [CBC_OPERAND_FIELD]           = "operand.field",
    [CBC_OPERAND_METHOD]          = "operand.method",
    [CBC_OPERAND_SIGNATURE]       = "operand.signature",
    [CBC_OPERAND_STRING]          = "operand.string",
    [CBC_OPERAND_RAW_DATA]        = "operand.raw.data",
    [CBC_OPERAND_ARGUMENTS]       = "operand.arguments",
    [CBC_OPERAND_LOCATION]        = "operand.location",
    [CBC_OPERAND_TYPE_INFOS]      = "operand.type.infos",
    [CBC_INTEGER_WIDTH]           = "operand.integer.width",
    [CBC_FLOAT_WIDTH]             = "operand.float.width",
    [CBC_ARITHMETIC_WIDTH]        = "operand.arithmetic.width",
    [CBC_CAST_FROM]               = "operand.cast.from",
    [CBC_CAST_TO]                 = "operand.cast.to",
    [CBC_FUNARY_OP]               = "operand.funary.op",
    [CBC_FBIN_OP]                 = "operand.fbin.op",
    [CBC_COMMON_OP]               = "operand.common.op",
    [CBC_CHECKED_OP]              = "operand.checked.op",
    [CBC_SATURATING_OP]           = "operand.saturating.op",
    [CBC_BRANCH_OP]               = "operand.branch.op",
    [CBC_LOAD_ACCESS_KIND]        = "operand.load.access.kind",
    [CBC_STORE_ACCESS_KIND]       = "operand.store.access.kind",
    [CBC_RETURN_OP]               = "operand.return.op",
    [CBC_OPERAND_BITFIELD]        = "operand.bitfield",
    [CBC_OPERAND_OUTER_TI]        = "operand.outer.ti",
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

Entity cbc_encode_label(CbcEncoder* encoder, char const* name) {
    if (!name) xdie("missing label name");
    return cbc_encode_operand(encoder, CBC_OPERAND_LABEL, intern_name(encoder, name));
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

CbcInstructionSchema const* cbc_instruction_schema(CbcInstruction instruction) {
    return instruction < CBC_INSTR_COUNT ? &schemas[instruction] : NULL;
}

char const* cbc_operand_name(CbcOperandKind kind) {
    return kind < CBC_OPERAND_COUNT ? operand_names[kind] : NULL;
}

uint32_t cbc_instruction_arity(CbcInstruction instruction) {
    if (instruction >= CBC_INSTR_COUNT) xdie("invalid instruction kind");
    for (int i = 0; i < CBC_MAX_INSTRUCTION_OPERANDS; i++) {
        if (schemas[instruction].operands[i] == 0) return i;
    }
    return CBC_MAX_INSTRUCTION_OPERANDS;
}

CbcOperandKind cbc_instruction_operand_kind(CbcInstruction instruction, uint32_t index) {
    if (index >= cbc_instruction_arity(instruction)) xdie("invalid operand index");
    return schemas[instruction].operands[index];
}

static Entity encode_selector(CbcEncoder* encoder, CbcOperandKind kind, unsigned value) {
    CbcSelectorSet const* set = &cbc_selector_sets[kind];
    if (value >= set->count) xdie("invalid enum operand value");
    return cbc_encode_operand(encoder, kind, intern_name(encoder, set->values[value].name));
}

static Entity encode_width(CbcEncoder* encoder, CbcOperandKind kind, CbcWidth value) {
    static char const* const names[CBC_WIDTH_COUNT] = {"8", "16", "32", "64"};
    if ((unsigned) value >= CBC_WIDTH_COUNT) xdie("invalid enum operand value");
    return cbc_encode_operand(encoder, kind, intern_name(encoder, names[value]));
}

Entity cbc_encode_integer_width(CbcEncoder* encoder, CbcWidth value) {
    return encode_width(encoder, CBC_INTEGER_WIDTH, value);
}

Entity cbc_encode_float_width(CbcEncoder* encoder, CbcWidth value) {
    return encode_width(encoder, CBC_FLOAT_WIDTH, value);
}

Entity cbc_encode_arithmetic_width(CbcEncoder* encoder, CbcWidth value) {
    return encode_width(encoder, CBC_ARITHMETIC_WIDTH, value);
}

Entity cbc_encode_cast_from(CbcEncoder* encoder, CbcCastType value) {
    return encode_selector(encoder, CBC_CAST_FROM, (unsigned) value);
}

Entity cbc_encode_cast_to(CbcEncoder* encoder, CbcCastType value) {
    return encode_selector(encoder, CBC_CAST_TO, (unsigned) value);
}

Entity cbc_encode_funary_op(CbcEncoder* encoder, CbcFunaryOp value) {
    return encode_selector(encoder, CBC_FUNARY_OP, (unsigned) value);
}

Entity cbc_encode_fbin_op(CbcEncoder* encoder, CbcFbinOp value) {
    return encode_selector(encoder, CBC_FBIN_OP, (unsigned) value);
}

Entity cbc_encode_common_op(CbcEncoder* encoder, CbcCommonOp value) {
    return encode_selector(encoder, CBC_COMMON_OP, (unsigned) value);
}

Entity cbc_encode_checked_op(CbcEncoder* encoder, CbcCheckedOp value) {
    return encode_selector(encoder, CBC_CHECKED_OP, (unsigned) value);
}

Entity cbc_encode_saturating_op(CbcEncoder* encoder, CbcSaturatingOp value) {
    return encode_selector(encoder, CBC_SATURATING_OP, (unsigned) value);
}

Entity cbc_encode_branch_op(CbcEncoder* encoder, CbcBranchOp value) {
    return encode_selector(encoder, CBC_BRANCH_OP, (unsigned) value);
}

Entity cbc_encode_load_access_kind(CbcEncoder* encoder, CbcLoadAccessKind value) {
    return encode_selector(encoder, CBC_LOAD_ACCESS_KIND, (unsigned) value);
}

Entity cbc_encode_store_access_kind(CbcEncoder* encoder, CbcStoreAccessKind value) {
    return encode_selector(encoder, CBC_STORE_ACCESS_KIND, (unsigned) value);
}

Entity cbc_encode_return_op(CbcEncoder* encoder, CbcReturnOp value) {
    return encode_selector(encoder, CBC_RETURN_OP, (unsigned) value);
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
