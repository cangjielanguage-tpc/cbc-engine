#pragma once

#include <string_view>

namespace RTSupport {

constexpr std::string_view CORE_FUTURE_TYPE_NAME         = "std.core:Future";
constexpr std::string_view STD_REF_WEAK_REF_TYPE_NAME    = "std.ref:WeakRef";
constexpr std::string_view STD_SYNC_MUTEX_TYPE_NAME      = "std.sync:Mutex";
constexpr std::string_view STD_SYNC_MONITOR_TYPE_NAME    = "std.sync:Monitor";
constexpr std::string_view STD_SYNC_WAIT_QUEUE_TYPE_NAME = "std.sync:WaitQueue";

} // namespace RTSupport
