#include "profiler.h"

#include "cbc/formater_rt.h"
#include "cbc/isa_rt.h"
#include "inlining/inline_eligibility.h"
#include "inlining/inline_plan.h"
#include "interpreter/function_handle.h"
#include "profiler/profiler_logger.h"
#include "utils/assertion.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace Cbc::Profiler {

using Interpretation::ResolveFunctionName;

bool enabled = true;
int64_t maxPasses = -1;
int64_t collectionPeriodMs = 10;
int64_t callBufferSize = FiberProfile::DEFAULT_BUFFER_SIZE;
int64_t hotCallCount = 100;

struct InlineRequest {
    Interpretation::DynamicFunctionHandle* callerFuh;
    Interpretation::ExecBytecodeInfo* expectedBytecode;
    Interpretation::DynamicFunctionHandle* calleeFuh;
    uint32_t cbcCallSiteOffset;
    uint32_t runtimeCallSiteOffset;
    uint64_t count;
    uint64_t expectedVersion;
};

struct InlinePlanKey {
    Interpretation::DynamicFunctionHandle* callerFuh;
    Interpretation::ExecBytecodeInfo* expectedBytecode;
    uint64_t expectedVersion;

    bool operator==(const InlinePlanKey& other) const
    {
        return callerFuh == other.callerFuh && expectedBytecode == other.expectedBytecode &&
               expectedVersion == other.expectedVersion;
    }
};

struct InlinePlanKeyHash {
    size_t operator()(const InlinePlanKey& key) const
    {
        const auto callerHash   = std::hash<Interpretation::DynamicFunctionHandle*> {}(key.callerFuh);
        const auto bytecodeHash = std::hash<Interpretation::ExecBytecodeInfo*> {}(key.expectedBytecode);
        const auto versionHash  = std::hash<uint64_t> {}(key.expectedVersion);
        return callerHash ^ (bytecodeHash << 1) ^ (versionHash << 2);
    }
};

class FiberProfileManager {
public:
    static FiberProfileManager& Instance()
    {
        static FiberProfileManager instance;
        return instance;
    }

    FiberProfileHandle RegisterFiber()
    {
        std::lock_guard<std::mutex> lock(profilesMutex);
        if (collectionFinished) {
            return nullptr;
        }

        auto profile = std::make_shared<FiberProfile>(bufferSize);
        activeProfiles.emplace_back(profile);
        return profile;
    }

private:
    struct CallEdge {
        FunctionId caller;
        CallSiteId callSite;

        bool operator==(const CallEdge& other) const { return caller == other.caller && callSite == other.callSite; }
    };

    struct CallEdgeHash {
        size_t operator()(const CallEdge& edge) const
        {
            const auto callerHash   = std::hash<FunctionId> {}(edge.caller);
            const auto callSiteHash = std::hash<CallSiteId> {}(edge.callSite);
            return callerHash ^ (callSiteHash << 1);
        }
    };

    using CallCounters = std::unordered_map<CallEdge, uint64_t, CallEdgeHash>;

    FiberProfileManager() : worker(&FiberProfileManager::Run, this) {}

    ~FiberProfileManager()
    {
        {
            std::lock_guard<std::mutex> lock(profilesMutex);
            stopping = true;
        }
        wakeup.notify_one();
        worker.join();
    }

    ProfiledCall ParseProfiledCall(Engine::Session& session, const InlineRequest& request) const
    {
        return {
            reinterpret_cast<FunctionId>(request.callerFuh),
            ResolveFunctionName(session, *request.callerFuh),
            reinterpret_cast<uintptr_t>(request.expectedBytecode),
            reinterpret_cast<uintptr_t>(request.expectedBytecode->code.bytecode),
            static_cast<uint32_t>(request.expectedBytecode->code.bytecodeSize),
            request.cbcCallSiteOffset,
            request.runtimeCallSiteOffset,
            reinterpret_cast<FunctionId>(request.calleeFuh),
            ResolveFunctionName(session, *request.calleeFuh),
            request.count,
            request.count >= hotThreshold,
            request.expectedVersion,
        };
    }

    std::optional<InlineRequest> ResolveCall(
        const Interpretation::FunctionHandleManager& manager, const CallEdge& edge, uint64_t count
    ) const
    {
        auto* callerFuh = reinterpret_cast<Interpretation::DynamicFunctionHandle*>(edge.caller);
        auto* bytecode  = callerFuh->bytecode.load();
        ASSERT(bytecode != nullptr);

        const auto bytecodeStart = reinterpret_cast<uintptr_t>(bytecode->code.bytecode);
        const auto bytecodeEnd   = bytecodeStart + bytecode->code.bytecodeSize;

        if (edge.callSite < bytecodeStart || edge.callSite >= bytecodeEnd ||
            bytecodeEnd - edge.callSite < Cbc::RT::B3xi12::SIZE) {
            return std::nullopt;
        }

        auto* callSite = reinterpret_cast<uint8_t*>(edge.callSite);
        Decoder::ByteReader reader(callSite, bytecode->code.bytecode, reinterpret_cast<uint8_t*>(bytecodeEnd));
        if (Cbc::RT::Opcode(reader.PeekOpcode()) != Cbc::RT::Opcode::DIRECT_CALL_2I) {
            return std::nullopt;
        }
        const auto args = Cbc::RT::B3xi12::Decode(reader);

        const auto callee                = bytecode->code.literals->at(args.xi12.imm12).uintptr;
        auto* calleeFuh                  = reinterpret_cast<Interpretation::DynamicFunctionHandle*>(callee);
        const auto runtimeCallSiteOffset = static_cast<uint32_t>(edge.callSite - bytecodeStart);
        const auto cbcCallSiteOffset     = manager.FindInlineCallOffset(*bytecode, runtimeCallSiteOffset);
        if (!cbcCallSiteOffset.has_value()) {
            return std::nullopt;
        }

        return InlineRequest {
            callerFuh, bytecode, calleeFuh, *cbcCallSiteOffset, runtimeCallSiteOffset, count, bytecode->version,
        };
    }

    static std::vector<InlinePlan> BuildInlinePlans(
        Engine::Session& session, const std::vector<InlineRequest>& requests
    )
    {
        std::vector<InlinePlan> plans;
        std::unordered_map<InlinePlanKey, size_t, InlinePlanKeyHash> planIndices;

        for (const auto& request : requests) {
            auto* expectedCalleeBytecode = request.calleeFuh->bytecode.load();
            const auto rejection = CheckInlineEligibility(
                session, *request.expectedBytecode, request.runtimeCallSiteOffset, request.calleeFuh, expectedCalleeBytecode
            );
            if (rejection != InlineRejectionReason::NONE) {
                Log::profiler.Log(Logging::Level::DEBUG, [&](Stream::Output& out) {
                    out.PrintLn(
                        "Inline rejected: caller {} ({}), callee {} ({}), cbc offset {}: {}",
                        static_cast<const void*>(request.callerFuh),
                        ResolveFunctionName(session, *request.callerFuh),
                        static_cast<const void*>(request.calleeFuh),
                        ResolveFunctionName(session, *request.calleeFuh),
                        request.cbcCallSiteOffset,
                        rejection
                    );
                });
                continue;
            }

            const InlinePlanKey key { request.callerFuh, request.expectedBytecode, request.expectedVersion };
            const auto [it, inserted] = planIndices.emplace(key, plans.size());
            if (inserted) {
                plans.push_back(InlinePlan {
                    request.callerFuh,
                    request.expectedBytecode,
                    request.expectedVersion,
                    {},
                });
            }
            plans[it->second].callSites.push_back(InlineCallSite {
                request.calleeFuh,
                expectedCalleeBytecode,
                expectedCalleeBytecode->version,
                request.cbcCallSiteOffset,
                request.runtimeCallSiteOffset,
            });
        }

        for (auto& plan : plans) {
            std::sort(plan.callSites.begin(), plan.callSites.end(), [](const auto& lhs, const auto& rhs) {
                return lhs.runtimeCallSiteOffset < rhs.runtimeCallSiteOffset;
            });
        }
        return plans;
    }

    void ProcessCollectedCalls(const CallCounters& counters, uint64_t recordedCallCount, uint64_t scanTimeUs)
    {
        Engine::Session session(Engine::GetEngineInstance());
        const auto& manager = Interpretation::FunctionHandleManager::Of(session);
        const bool logPass = Log::profiler.GetLogLevel() >= Logging::Level::DEBUG;
        std::vector<ProfiledCall> callsForLog;
        std::vector<InlineRequest> callsForInline;
        for (const auto& [edge, count] : counters) {
            auto call = ResolveCall(manager, edge, count);
            if (!call.has_value()) {
                continue;
            }

            if (logPass) {
                callsForLog.emplace_back(ParseProfiledCall(session, *call));
            }
            if (count >= hotThreshold) {
                callsForInline.emplace_back(*call);
            }
        }
        if (logPass) {
            LogProfilerPass(callsForLog, recordedCallCount, scanTimeUs);
        }
        ApplyInlinePlans(session, BuildInlinePlans(session, callsForInline));
    }

    void ApplyInlinePlans(Engine::Session& session, const std::vector<InlinePlan>& plans)
    {
        auto& manager = Interpretation::FunctionHandleManager::Of(session);
        for (const auto& plan : plans) {
            Log::profiler.Log(Logging::Level::DEBUG, [&](Stream::Output& out) {
                out.PrintLn("Inlining {} for {}", plan, ResolveFunctionName(session, *plan.callerFuh));
                for (const auto& site : plan.callSites) {
                    out.PrintLn(
                        "  callee {} at cbc +{} (rt +{})",
                        ResolveFunctionName(session, *site.calleeFuh),
                        site.cbcCallSiteOffset,
                        site.runtimeCallSiteOffset
                    );
                }
            });

            auto* published = manager.RebuildAndPublish(session, plan);
            if (published != nullptr) {
                Log::profiler.Log(Logging::Level::TRACE, [&](Stream::Output& out) {
                    out.PrintLn(
                        "Inlined bytecode version {} for {}: {}+{}",
                        published->version,
                        ResolveFunctionName(session, *plan.callerFuh),
                        static_cast<const void*>(published->code.bytecode),
                        published->code.bytecodeSize
                    );
                    out << *published;
                    RT::Log(published->code, out);
                });
            }
            Log::profiler.Log(Logging::Level::DEBUG, [&](Stream::Output& out) {
                if (published != nullptr) {
                    out.PrintLn(
                        "Rebuild succeeded: function {} bytecode {} version {}, code {}+{}",
                        ResolveFunctionName(session, *plan.callerFuh),
                        reinterpret_cast<const void*>(published),
                        published->version,
                        reinterpret_cast<const void*>(published->code.bytecode),
                        published->code.bytecodeSize
                    );
                } else {
                    out.PrintLn(
                        "Rebuild failed: function {} bytecode {} version {} was stale or the runtime transformation "
                        "was rejected",
                        ResolveFunctionName(session, *plan.callerFuh),
                        reinterpret_cast<const void*>(plan.expectedBytecode),
                        plan.expectedVersion
                    );
                }
            });
        }
    }

    void ProcessBuffer(const FiberProfile::CallBuffer& buffer, uint32_t start, uint32_t count, CallCounters& counters)
    {
        auto index = start;
        for (uint32_t i = 0; i < count; ++i) {
            const auto& record = buffer.records[index];
            ++counters[CallEdge { record.caller, record.callSite }];
            if (++index == bufferSize) {
                index = 0;
            }
        }
    }

    void ConsumePublished(FiberProfile& profile, CallCounters& counters)
    {
        std::lock_guard<std::mutex> lock(profile.bufferMutex);

        const auto writerIndex = profile.sharedWriterIndex;
        if (writerIndex != FiberProfile::NO_PUBLISHED_BUFFER) {
            const auto readerIndex = writerIndex ^ 1U;
            const auto& buffer     = profile.buffers[readerIndex];
            if (buffer.recordCount != profile.processedCount) {
                ProcessBuffer(buffer, 0, bufferSize, counters);
                profile.processedCount = buffer.recordCount;
            }
        }
    }

    bool ConsumeProfile(FiberProfile& profile, CallCounters& counters, uint64_t& recordedCallCount)
    {
        const bool finished = !profile.active.load();

        const auto currentRecordCount =
            profile.recordCount.load(std::memory_order_relaxed) + (finished ? profile.cursor : 0);
        recordedCallCount     += currentRecordCount - profile.observedCount;
        profile.observedCount  = currentRecordCount;

        ConsumePublished(profile, counters);

        if (finished) {
            const auto writerIndex = profile.sharedWriterIndex & 1U;
            auto& current          = profile.buffers[writerIndex];
            const uint32_t start   = profile.count == bufferSize ? profile.cursor : 0;
            ProcessBuffer(current, start, profile.count, counters);
        }

        return finished;
    }

    bool ConsumeActiveProfiles()
    {
        CallCounters counters;
        uint64_t recordedCallCount = 0;
        const auto scanStart       = std::chrono::steady_clock::now();

        std::unique_lock<std::mutex> lock(profilesMutex);
        for (auto it = activeProfiles.begin(); it != activeProfiles.end();) {
            auto profile = *it;

            lock.unlock();
            const bool finished = ConsumeProfile(*profile, counters, recordedCallCount);
            lock.lock();

            if (finished) {
                it = activeProfiles.erase(it);
            } else {
                ++it;
            }
        }
        lock.unlock();

        const auto scanTime =
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - scanStart);
        ProcessCollectedCalls(counters, recordedCallCount, scanTime.count());
        return !counters.empty();
    }

    void Run()
    {
        std::unique_lock<std::mutex> lock(profilesMutex);
        int64_t passes = 0;
        while (!collectionFinished) {
            wakeup.wait_for(lock, collectionPeriod, [&] { return stopping; });

            if (stopping) {
                return;
            }

            lock.unlock();
            const bool hadCalls = ConsumeActiveProfiles();
            lock.lock();
            if (passLimit >= 0 && hadCalls && ++passes == passLimit) {
                collectionFinished = true;
                activeProfiles.clear();
            }
        }
    }

    const int64_t passLimit = maxPasses;
    const std::chrono::milliseconds collectionPeriod { collectionPeriodMs };
    const uint32_t bufferSize = static_cast<uint32_t>(callBufferSize);
    const uint64_t hotThreshold = static_cast<uint64_t>(hotCallCount);

    std::mutex profilesMutex;
    std::condition_variable wakeup;
    std::list<FiberProfileHandle> activeProfiles; // guarded by profilesMutex
    bool stopping { false };                     // guarded by profilesMutex
    bool collectionFinished = passLimit == 0;     // guarded by profilesMutex

    std::thread worker;
};

FiberProfileHandle CreateFiberProfile() { return FiberProfileManager::Instance().RegisterFiber(); }

void DestroyFiberProfile(FiberProfileHandle& profile)
{
    if (profile) {
        profile->active.store(false);
        profile.reset();
    }
}

} // namespace Cbc::Profiler
