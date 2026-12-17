#include "gmc/core/Log.hpp"
#include <deque>
#include <mutex>
#include <string>
#if defined(__ANDROID__) || defined(GMC_ANDROID)
#include <android/log.h>
#else
#include <iostream>
#endif

namespace gmc {
namespace {
struct LogState {
    std::mutex mutex;
    std::deque<LogEntry> entries;
};
LogState& State() {
    static LogState state;
    return state;
}
constexpr std::size_t MaxEntries=500;
}
void Log::Write(LogLevel level,std::string_view message) noexcept {
    try {
        auto& state=State();
        std::lock_guard lock(state.mutex);
        state.entries.push_back({level,std::string(message)});
        while(state.entries.size()>MaxEntries)state.entries.pop_front();
    } catch (...) {
        // Logging must never terminate the engine because memory is exhausted.
    }
#if defined(__ANDROID__) || defined(GMC_ANDROID)
    int priority=ANDROID_LOG_INFO;
    if(level==LogLevel::Warning)priority=ANDROID_LOG_WARN;
    if(level==LogLevel::Error)priority=ANDROID_LOG_ERROR;
    const std::string copy(message);__android_log_write(priority,"GMC",copy.c_str());
#else
    const char* tag=level==LogLevel::Info?"INFO":level==LogLevel::Warning?"WARN":"ERROR";
    std::clog<<"[GMC]["<<tag<<"] "<<message<<'\\n';
#endif
}
std::vector<LogEntry> Log::Snapshot() {
    auto& state=State();
    std::lock_guard lock(state.mutex);
    return {state.entries.begin(),state.entries.end()};
}
void Log::Clear() noexcept {
    auto& state=State();
    std::lock_guard lock(state.mutex);
    state.entries.clear();
}
}
