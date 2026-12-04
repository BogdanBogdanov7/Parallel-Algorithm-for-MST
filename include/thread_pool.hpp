#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

namespace mst
{
    class ThreadPool
    {
        public:
            explicit ThreadPool(std::size_t num_threads = std::thread::hardware_concurrency());
            ~ThreadPool();

            ThreadPool(const ThreadPool&) = delete;
            ThreadPool& operator=(const ThreadPool&) = delete;

            template<typename T, typename... Args>
            auto enqueue(T&& t, Args&&... args) -> std::future<std::invoke_result_t<T, Args...>>
            {
                using ReturnType = std::invoke_result_t<T, Args...>;
                auto task = std::make_shared<std::packaged_task<ReturnType()>>(std::bind(std::forward<T>(t), std::forward<Args>(args)...));

                std::future<ReturnType> result = task->get_future();
                {
                    std::unique_lock<std::mutex> lock(queue_mutex_);
                    if(stop_)
                    {
                        throw std::runtime_error("Cannot enqueue a task on a stopped ThreadPool");
                    }
                    tasks_.emplace([task]()
                    {
                        (*task)();
                    });
                }
                condition_.notify_one();
                return result;
            }
            std::size_t thread_count() const noexcept
            {
                return workers_.size();
            }
        private:
            std::vector<std::thread> workers_;
            std::queue<std::function<void()>> tasks_;

            mutable std::mutex queue_mutex_;
            std::condition_variable condition_;
            bool stop_{false};
    };
}