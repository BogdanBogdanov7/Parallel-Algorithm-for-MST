#include "reactor.hpp"
#include "thread_pool.hpp"

#include <csignal>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

namespace
{
    mst::ReactorServer* g_server = nullptr;

    void signal_handler(int signal)
    {
        if (g_server != nullptr)
        {
            g_server->stop();
            std::cout << "Signal " << signal << " received. Stopping server..." << std::endl;
        }
    }
}

int main(int argc, char* argv[])
{
    uint16_t port = 8080;
    std::size_t pool_threads = std::thread::hardware_concurrency();
    if(pool_threads == 0)
    {
        pool_threads = 4;
    }

    if(argc >= 2)
    {
        port = static_cast<uint16_t>(std::stoi(argv[1]));
    }

    if(argc >= 3)
    {
        pool_threads = static_cast<std::size_t>(std::stoi(argv[2]));
    }

    try
    {
        mst::ThreadPool pool(pool_threads);
        mst::ReactorServer server(port, pool);
        g_server = &server;
        std::signal(SIGINT, signal_handler);

        server.run();
        std::cout << "[Server] Shutdown complete." << std::endl;
    }
    catch(const std::exception& e)
    {
        std::cerr << "[Server] Fatal error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}