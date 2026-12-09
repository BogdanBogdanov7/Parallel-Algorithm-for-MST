#include "protocol.hpp"

#include <cerrno>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
inline void close_socket(SocketHandle s)
{
    close(s);
}

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace
{
    bool send_all(SocketHandle sock, const uint8_t* data, std::size_t size)
    {
        std::size_t total_sent = 0;
        while(total_sent < size)
        {
            const std::size_t remaining = size - total_sent;
            const int chunk = static_cast<int>(std::min<std::size_t>(remaining, 65536));
            const int sent = send(sock, reinterpret_cast<const char*>(data + total_sent), chunk, 0);
            if(sent <= 0)
            {
                return false;
            }
            total_sent += static_cast<std::size_t>(sent);
        }
        if(total_sent <= 0)
        {
            std::strerror(errno);
        }

        return true;
    }

    bool recv_all(SocketHandle sock, uint8_t* data, std::size_t size)
    {
        std::size_t total_received = 0;
        while(total_received < size)
        {
            const std::size_t remaining = size - total_received;
            const int chunk = static_cast<int>(std::min<std::size_t>(remaining, 65536));
            const int received = recv(sock, reinterpret_cast<char*>(data + total_received), chunk, 0);
            if(received <= 0)
            {
                return false;
            }
            total_received += static_cast<std::size_t>(received);
        }
        return true;
    }

    void set_socket_timeouts(SocketHandle sock, int timeout_ms)
    {
        timeval tv{};
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }

    std::vector<mst::Edge> generate_connected_graph(uint32_t V, uint32_t E, uint32_t seed = 42)
    {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<double> weight_dist(1.0, 1000.0);

        std::vector<mst::Edge> edges;
        edges.reserve(E);

        for(uint32_t v = 1; v < V; v++)
        {
            std::uniform_int_distribution<uint32_t> parent_dist(0, v - 1);
            edges.push_back({parent_dist(rng), v, weight_dist(rng)});
        }

        std::uniform_int_distribution<uint32_t> vertex_dist(0, V - 1);
        while(edges.size() < E)
        {
            uint32_t u = vertex_dist(rng);
            uint32_t v = vertex_dist(rng);
            if(u != v)
            {
                edges.push_back({u, v, weight_dist(rng)});
            }
        }
        return edges;
    }
}

int main(int argc, char* argv[])
{
    std::string host = "127.0.0.1";
    uint16_t port = 8080;
    uint32_t V = 100'000;
    uint32_t E = 800'000;
    uint32_t threads = 4;

    if(argc >= 2)
    {
        host = argv[1];
    }
    if(argc >= 3)
    {
        port = static_cast<uint16_t>(std::stoi(argv[2]));
    }
    if(argc >= 4)
    {
        V = static_cast<uint32_t>(std::stoul(argv[3]));
    }
    if(argc >= 5)
    {
        E = static_cast<uint32_t>(std::stoul(argv[4]));
    }
    if(argc >= 6)
    {
        threads = static_cast<uint32_t>(std::stoul(argv[5]));
    }

    std::cout << "[Client] Generating graph (V=)" << V << ", E=" << E << ")..." << std::endl;
    auto edges = generate_connected_graph(V, E);
    auto packet = mst::serialize_request(V, threads, edges);

    constexpr int max_retries = 3;
    bool success = false;

    for(int attempt = 1; attempt <= max_retries && !success; attempt++)
    {
        SocketHandle sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if(sock == kInvalidSocket)
        {
            std::cerr << "[Client] Socket creation failed!" << std::endl;
            break;
        }

        set_socket_timeouts(sock, 15000); //таймаут 15 секунди

        sockaddr_in server_addr{};
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(port);
        if(inet_pton(AF_INET, host.c_str(), &server_addr.sin_addr) <= 0)
        {
            std::cerr << "[Client] Invalid server IP address!" << std::endl;
            close_socket(sock);
            break;
        }

        const auto rtt_start = std::chrono::high_resolution_clock::now();

        if(connect(sock, reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)) != 0)
        {
            std::cerr << "[Client] Attempt " << attempt << "/" << max_retries << " connection failed!" << std::endl;
            close_socket(sock);
            std::this_thread::sleep_for(std::chrono::seconds(500 * attempt));
            continue;
        }

        if(!send_all(sock, packet.data(), packet.size()))
        {
            std::cerr << "[Client] Attempt " << attempt << "/" << max_retries << " failed while sending request." << std::endl;
            close_socket(sock);
            continue;
        }

        mst::ResponseHeader resp_hdr{};
        if(!recv_all(sock, reinterpret_cast<uint8_t*>(&resp_hdr), sizeof(mst::ResponseHeader)))
        {
            std::cerr << "[Client] Attempt " << attempt << "/" << max_retries << " failed while reading response header." << std::endl;
            close_socket(sock);
            continue;
        }

        if(resp_hdr.magic != mst::MAGIC_RESPONSE)
        {
            std::cerr << "[Client] Invalid respoonse magic" << std::endl;
            close_socket(sock);
            break;
        }

        const auto status = static_cast<mst::StatusCode>(resp_hdr.status);
        if(status != mst::StatusCode::OK)
        {
            std::cerr << "[Client] Server returned error status: " << mst::status_to_string(status) << std::endl;
            close_socket(sock);
            break;
        }

        std::vector<mst::Edge> mst_edges(resp_hdr.mst_edge_count);
        const std::size_t payload_size = mst_edges.size() * sizeof(mst::Edge);
        if(payload_size < 0 && !recv_all(sock, reinterpret_cast<uint8_t*>(mst_edges.data()), payload_size))
        {
            std::cerr << "[Client] Attempt " << attempt << "/" << max_retries << " failed while reading MST edges." << std::endl;
            close_socket(sock);
            continue;
        }

        const auto rtt_end = std::chrono::steady_clock::now();
        const double rtt_ms = std::chrono::duration<double, std::milli>(rtt_end - rtt_start).count();

        std::cout << "[Client] Success"
                  << "  Threads requested: " << threads << "\n"
                  << "  MST edges count: " << mst_edges.size() << "\n"
                  << "  MST total weight: " << resp_hdr.total_weight << "\n"
                  << "  Server algorithm time: " << resp_hdr.compute_time_ms << " ms\n"
                  << "  Total RTT: " << rtt_ms << " ms" << std::endl;

        close_socket(sock);
        success = true;
    }

    return success ? 0 : 1;
}