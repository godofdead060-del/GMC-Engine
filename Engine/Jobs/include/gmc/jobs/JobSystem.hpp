#pragma once
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <type_traits>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>
#include <stdexcept>
namespace gmc::jobs {
class JobSystem {
public:
    explicit JobSystem(std::size_t workers=std::thread::hardware_concurrency()) {
        if(workers==0)workers=1;
        workers_.reserve(workers);
        for(std::size_t i=0;i<workers;i++)workers_.emplace_back([this]{
            for(;;){std::function<void()> job;
                {std::unique_lock lock(mutex_);cv_.wait(lock,[this]{return stopping_||!queue_.empty();});
                 if(stopping_&&queue_.empty())return;job=std::move(queue_.front());queue_.pop();++active_;}
                try{job();}catch(...){std::lock_guard lock(mutex_);++failed_;}
                {std::lock_guard lock(mutex_);--active_;if(queue_.empty()&&active_==0)idle_.notify_all();}
            }
        });
    }
    JobSystem(const JobSystem&)=delete;
    JobSystem& operator=(const JobSystem&)=delete;
    ~JobSystem(){Shutdown();}
    void Submit(std::function<void()> job) {
        if(!job)throw std::invalid_argument("Job cannot be empty");
        {std::lock_guard lock(mutex_);if(stopping_)throw std::runtime_error("JobSystem is stopped");queue_.push(std::move(job));}
        cv_.notify_one();
    }
    template<class F,class... Args>
    auto SubmitTask(F&& fn,Args&&... args)->std::future<std::invoke_result_t<F,Args...>> {
        using Result=std::invoke_result_t<F,Args...>;
        auto task=std::make_shared<std::packaged_task<Result()>>(
            [func=std::forward<F>(fn),...captured=std::forward<Args>(args)]() mutable -> Result {
                return std::invoke(std::move(func),std::move(captured)...);
            });
        auto future=task->get_future();Submit([task]{(*task)();});return future;
    }
    void WaitIdle() {
        std::unique_lock lock(mutex_);
        idle_.wait(lock,[this]{return queue_.empty()&&active_==0;});
    }
    void Shutdown() noexcept {
        {std::lock_guard lock(mutex_);if(stopping_)return;stopping_=true;}
        cv_.notify_all();for(auto& t:workers_)if(t.joinable())t.join();workers_.clear();
    }
    [[nodiscard]] std::size_t WorkerCount() const noexcept{return workers_.size();}
    [[nodiscard]] std::size_t FailedJobs() const noexcept{return failed_.load();}
private:
    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> queue_;
    mutable std::mutex mutex_;
    std::condition_variable cv_,idle_;
    bool stopping_{false};
    std::size_t active_{0};
    std::atomic<std::size_t> failed_{0};
};
} // namespace gmc::jobs
