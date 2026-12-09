#pragma once

#include "thread_pool.hpp"

#include <cstdint>
#include <memory>

//pimpl template
//

namespace mst
{
class ReactorServer
{
public:
    ReactorServer(uint16_t port, ThreadPool& pool);
    ~ReactorServer();

    ReactorServer(const ReactorServer&) = delete;
    ReactorServer& operator=(const ReactorServer&) = delete;

    void run();
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}