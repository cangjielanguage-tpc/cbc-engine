#include "fiber_profile.h"

namespace Cbc::Profiler {

FiberProfile::FiberProfile(uint32_t bufferSize) : bufferSize(bufferSize)
{
    for (auto& buffer : buffers) {
        buffer.records.resize(bufferSize);
    }
}

void FiberProfile::TryPublish()
{
    const auto completedRecordCount =
        recordCount.fetch_add(bufferSize, std::memory_order_relaxed) + bufferSize;
    std::unique_lock<std::mutex> lock(bufferMutex, std::try_to_lock);
    if (!lock.owns_lock()) {
        return;
    }

    const auto currentWriterIndex           = sharedWriterIndex & 1U;
    buffers[currentWriterIndex].recordCount = completedRecordCount;
    count                                   = 0;
    sharedWriterIndex                       = currentWriterIndex ^ 1U;
}

} // namespace Cbc::Profiler
