#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace gmc {
enum class LogLevel { Info,Warning,Error };
struct LogEntry {
    LogLevel level{LogLevel::Info};
    std::string message;
};
class Log final {
public:
    static void Write(LogLevel level,std::string_view message) noexcept;
    [[nodiscard]] static std::vector<LogEntry> Snapshot();
    static void Clear() noexcept;
};
}
