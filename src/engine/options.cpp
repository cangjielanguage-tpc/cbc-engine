#include "engine/options.h"

#include "engine/field_layout.h"
#include "engine/method_table.h"
#include "interpreter/function_handle.h"
#include "interpreter/loggers.h"
#include "resolution/resolution.h"
#include "runtimesupport/impl/entrypoint.h"

#ifdef CBC_ENGINE_ENABLE_INLINER
#include "inlining/inline_eligibility.h"
#include "inlining/runtime_inliner.h"
#include "profiler/profiler.h"
#endif

#include "utils/options.h"
#include "utils/rt_logger.h"

using Options::Option;
using Options::SetAllLogLevels;
using Options::SetBoolValue;
using Options::SetIntValue;
using Options::SetLogLevelValue;
using Options::SetStringValue;

bool Engine::useShortGCTib = true;

constexpr Option options[] = {
    { "cbc.use.short.gctib", &Engine::useShortGCTib, &SetBoolValue },
#ifdef CBC_ENGINE_ENABLE_INLINER
    { "cbc.profiler", &Cbc::Profiler::enabled, &SetBoolValue },
    { "cbc.log.profiler", &Cbc::Profiler::Log::profiler, &SetLogLevelValue },
    { "cbc.inlining.max.passes", &Cbc::Profiler::maxPasses, &SetIntValue },
    { "cbc.inlining.period", &Cbc::Profiler::collectionPeriodMs, &SetIntValue },
    { "cbc.inlining.buffer.size", &Cbc::Profiler::callBufferSize, &SetIntValue },
    { "cbc.inlining.hot.call.count", &Cbc::Profiler::hotCallCount, &SetIntValue },
    { "cbc.inlining.promote.caller.saves", &Cbc::promoteCallerSaves, &SetBoolValue },
    { "cbc.inlining.max.saved.registers", &Cbc::maxInlineSavedRegisters, &SetIntValue },
    { "cbc.inlining.max.callee.bytes", &Cbc::maxInlineCalleeBytes, &SetIntValue },
    { "cbc.inlining.batch.call.sites", &Cbc::Profiler::batchCallSites, &SetBoolValue },
#endif
    { "cbc.log.resolution", &Resolution::log, &SetLogLevelValue },
    { "cbc.log.int", &Interpretation::Log::interpretation, &SetLogLevelValue },
    { "cbc.log.preparation", &Interpretation::Log::preparation, &SetLogLevelValue },
    { "cbc.log.method.table", &Engine::Log::mt, &SetLogLevelValue },
    { "cbc.log.field.layout", &Engine::Log::fields, &SetLogLevelValue },
    { "cbc.log.root.scan", &RTSupport::Log::gc, &SetLogLevelValue },
    { "cbc.log.runtime", &RTSupport::Log::rt, &SetLogLevelValue },
    { "cbc.log.init", &RTSupport::Log::init, &SetLogLevelValue },
    { "cbc.log.typeinfo", &RTSupport::Log::typeinfo, &SetLogLevelValue },
    { "cbc.log.all", nullptr, &SetAllLogLevels },
    { "cbc.path", &g_cbcPath, &SetStringValue },
    { "cbc.main", &g_mainCbc, &SetStringValue },
    { "cbc.skip.n.int", &Interpretation::Log::skipThreshold, &SetIntValue },
    { "cbc.debug.method.names", &engine_store_debug_names, &SetBoolValue },
};

Options::Table g_table(options);

// zero-initialized
namespace Engine {
Options::Table* g_tables;

OPTIONS_CONSTRUCTOR
static void Init() {
    Options::AddTable(&g_tables, &g_table);
}
}
