#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gmc::core {

struct ProfileSample {
    std::string name;
    std::uint64_t calls{};
    double lastMilliseconds{};
    double totalMilliseconds{};
    double minimumMilliseconds{};
    double maximumMilliseconds{};
    [[nodiscard]] double AverageMilliseconds() const noexcept {
        return calls ? totalMilliseconds / static_cast<double>(calls) : 0.0;
    }
};

class Profiler final {
public:
    using Clock = std::chrono::steady_clock;

    class Scope final {
    public:
        explicit Scope(std::string name)
            : name_(std::move(name)), started_(Clock::now()) {}
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
        Scope(Scope&&) = delete;
        Scope& operator=(Scope&&) = delete;
        ~Scope() { Stop(); }

        void Stop() noexcept {
            if (stopped_) return;
            stopped_ = true;
            Profiler::Record(name_, std::chrono::duration<double, std::milli>(Clock::now() - started_).count());
        }

    private:
        std::string name_;
        Clock::time_point started_;
        bool stopped_{false};
    };

    [[nodiscard]] static std::vector<ProfileSample> Snapshot() {
        auto& p = State();
        std::lock_guard lock(p.mutex);
        std::vector<ProfileSample> result;
        result.reserve(p.samples.size());
        for (const auto& [name, sample] : p.samples) {
            auto copy = sample;
            copy.name = name;
            result.push_back(std::move(copy));
        }
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
            return a.name < b.name;
        });
        return result;
    }

    static void Reset() noexcept {
        auto& p = State();
        std::lock_guard lock(p.mutex);
        p.samples.clear();
    }

private:
    struct StateData {
        std::mutex mutex;
        std::unordered_map<std::string, ProfileSample> samples;
    };

    static StateData& State() {
        static StateData state;
        return state;
    }

    static void Record(const std::string& name, double milliseconds) noexcept {
        auto& p = State();
        std::lock_guard lock(p.mutex);
        auto& sample = p.samples[name];
        if (sample.calls == 0) sample.minimumMilliseconds = milliseconds;
        sample.lastMilliseconds = milliseconds;
        sample.totalMilliseconds += milliseconds;
        sample.minimumMilliseconds = std::min(sample.minimumMilliseconds, milliseconds);
        sample.maximumMilliseconds = std::max(sample.maximumMilliseconds, milliseconds);
        ++sample.calls;
    }
};

} // namespace gmc::core
