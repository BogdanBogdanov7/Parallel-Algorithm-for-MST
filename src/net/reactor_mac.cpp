#include "reactor.hpp"
#include "kruskal.hpp"
#include "protocol.hpp"
#include "thread_pool.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace mst
{

namespace
{
struct ClientSession
{

    int fd{-1};
    std::vector<uint8_t> recv_buf;
    std::size_t expected_bytes{sizeof(RequestHeader)};
    bool header_parsed{false};

    std::atomic<bool> processing{false};
    std::atomic<bool> has_response{false};
    std::vector<uint8_t> send_buf;
    std::size_t send_offset{0};

    explicit ClientSession(int s) : fd(s)
    {
        recv_buf.reserve(sizeof(RequestHeader));
    }

    ~ClientSession()
    {
        if(fd != -1)
        {
            close(fd);
        }
    }
};

bool set_non_blocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if(flags == -1)
    {
        return false;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}
}

struct ReactorServer::Impl
{
    uint16_t port;
    ThreadPool& pool;
    int listen_fd{-1};
    std::atomic<bool> running{false};
    std::vector<std::shared_ptr<ClientSession>> sessions;

    Impl(uint16_t p, ThreadPool& tp) : port(p), pool(tp) 
    {
        std::signal(SIGPIPE, SIG_IGN); //игнориране на SIGPIPE

        listen_fd = socket(AF_INET, SOCK_STREAM, 0);
        if(listen_fd == -1)
        {
            throw std::runtime_error("Failed to create listening socket");
        }

        int opt = 1;
        setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        if(!set_non_blocking(listen_fd))
        {
            close(listen_fd);
            throw std::runtime_error("Failed to set listening socket to non-blocking mode");
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(port);

        if(bind(listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1)
        {
            close(listen_fd);
            throw std::runtime_error("Failed to bind port: " + std::to_string(port));
        }

        if(listen(listen_fd, SOMAXCONN) == -1)
        {
            close(listen_fd);
            throw std::runtime_error("Failed to listen on socket");
        }
    }

    ~Impl()
    {
        if(listen_fd != -1)
        {
            close(listen_fd);
        }
    }

    void accept_new_clients()
    {
        while(true)
        {
            sockaddr_in client_addr{};
            socklen_t addr_len = sizeof(client_addr);
            int client_fd = accept(listen_fd, reinterpret_cast<sockaddr*>(&client_addr), &addr_len);
            if(client_fd == -1)
            {
                if(errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    break; //няма повече клиенти за приемане
                }
                if(errno == EINTR)
                {
                    continue; //прекъснато от сигнал, опитай отново
                }
                std::cerr << "[Reactor] accept() error: " << std::strerror(errno) << std::endl;
                break;
            }

            int opt = 1;
            setsockopt(client_fd, SOL_SOCKET, SO_NOSIGPIPE, &opt, sizeof(opt));

            if(!set_non_blocking(client_fd))
            {
                close(client_fd);
                continue;
            }

            sessions.push_back(std::make_shared<ClientSession>(client_fd));
        }
    }

    void dispatch_to_worker(const std::shared_ptr<ClientSession>& session)
    {
        session->processing.store(true, std::memory_order_release);

        pool.enqueue([this, session]()
        {
            RequestHeader hdr{};
            std::memcpy(&hdr, session->recv_buf.data(), sizeof(RequestHeader));

            const std::size_t payload_bytes = session->recv_buf.size() - sizeof(RequestHeader);
            std::vector<Edge> edges(payload_bytes / sizeof(Edge));
            if(payload_bytes > 0)
            {
                std::memcpy(edges.data(), session->recv_buf.data() + sizeof(RequestHeader), payload_bytes);
            }

            session->recv_buf.clear();
            session->recv_buf.shrink_to_fit();

            StatusCode status = validate_edges(hdr.num_vertices, edges);

            if(status != StatusCode::OK)
            {
                session->send_buf = serialize_response(status, 0.0, 0.0, {});
            }
            else
            {
                KruskalResult result = run_parallel_kruskal(
                    hdr.num_vertices,
                    std::move(edges),
                    hdr.num_threads,
                    pool
                );
                session->send_buf = serialize_response(
                    StatusCode::OK,
                    result.total_weight,
                    result.compute_time_ms,
                    result.mst_edges
                );
            }

            session->processing.store(false, std::memory_order_release);
            session->has_response.store(true, std::memory_order_release);
        });
    }

    bool handle_read(const std::shared_ptr<ClientSession>& session)
    {
        uint8_t temp[65536];
        while(session->recv_buf.size() < session->expected_bytes)
        {
            const std::size_t needed = session->expected_bytes - session->recv_buf.size();
            const std::size_t to_read = std::min<std::size_t>(needed, sizeof(temp));

            ssize_t received = recv(session->fd, temp, to_read, 0);
            if(received > 0)
            {
                session->recv_buf.insert(session->recv_buf.end(), temp, temp + received);

                if(!session->header_parsed && session->recv_buf.size() >= sizeof(RequestHeader))
                {
                    RequestHeader hdr{};
                    std::memcpy(&hdr, session->recv_buf.data(), sizeof(RequestHeader));
                    
                    std::size_t payload_bytes = 0;
                    StatusCode status = validate_request_header(hdr, payload_bytes);
                    if(status != StatusCode::OK)
                    {
                        std::cerr << "[Reactor] Rejected header: " << status_to_string(status)
                                  << " (magic=" << std::hex << hdr.magic << std::dec
                                  << ", ver=" << hdr.version
                                  << ", V=" << hdr.num_vertices
                                  << ", E=" << hdr.num_edges
                                  << ", threads=" << hdr.num_threads << ")" << std::endl;

                        session->send_buf = serialize_response(status, 0.0, 0.0, {});
                        session->has_response.store(true, std::memory_order_release);
                        return true;
                    }

                    session->header_parsed = true;
                    session->expected_bytes = sizeof(RequestHeader) + payload_bytes;
                    session->recv_buf.reserve(session->expected_bytes);
                }
            }
            else if(received == 0)
            {
                return false; //клиентът е затворил връзката
            }
            else
            {
                if(errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    return true; // Връщаме true, за да продължи изпращането при следващия POLLOUT
                }
                if(errno == EINTR)
                {
                    continue; //прекъснато от сигнал, опитай отново
                }
                return false; //грешка при четене
            }
        }

        if(session->header_parsed && session->recv_buf.size() == session->expected_bytes)
        {
            dispatch_to_worker(session);
        }
        return true;
    }

    bool handle_write(const std::shared_ptr<ClientSession>& session)
    {
        while(session->send_offset < session->send_buf.size())
        {
            const std::size_t remaining = session->send_buf.size() - session->send_offset;
            const std::size_t to_send = std::min<std::size_t>(remaining, 65536);

            ssize_t sent = send(session->fd, session->send_buf.data() + session->send_offset, to_send, 0);

            if(sent > 0)
            {
                session->send_offset += static_cast<std::size_t>(sent);
            }
            else if(sent == -1)
            {
                if(errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    return true; // Връщаме true, за да продължи изпращането при следващия POLLOUT
                }
                if(errno == EINTR)
                {
                    continue; //прекъснато от сигнал, опитай отново
                }
                return false; //грешка при писане
            }
        }
        return false; //всичко е изпратено, може да се затвори сесията
    }

    void run()
    {
        running.store(true, std::memory_order_release);
        std::cout << "[Reactor] Server listening on port: " << port <<
        " with " << pool.thread_count() << " worker threads..." << std::endl;

        while(running.load(std::memory_order_acquire))
        {
            std::vector<pollfd> poll_fds;
            poll_fds.reserve(sessions.size() + 1);

            pollfd listen_pfd{};
            listen_pfd.fd = listen_fd;
            listen_pfd.events = POLLIN;
            poll_fds.push_back(listen_pfd);

            for(const auto& s : sessions)
            {
                pollfd pfd{};
                pfd.fd = s->fd;

                if(s->has_response.load(std::memory_order_acquire))
                {
                    pfd.events = POLLOUT;
                }
                else if (!s->processing.load(std::memory_order_acquire))
                {
                    pfd.events = POLLIN;
                }
                else
                {
                    pfd.events = 0; //не прави нищо, чака да завърши обработката
                }
                poll_fds.push_back(pfd);
            }

            int ready = poll(poll_fds.data(), static_cast<nfds_t>(poll_fds.size()), 10);
            if(ready < 0)
            {
                if(errno == EINTR)
                {
                    continue; //прекъснато от сигнал, опитай отново
                }
                std::cerr << "[Reactor] poll() error: " << std::strerror(errno) << std::endl;
                break;
            }

            if(poll_fds[0].revents & POLLIN)
            {
                accept_new_clients();
            }

            for(std::size_t i = 0; i < sessions.size(); )
            {
                const short revents = poll_fds[i+1].revents;
                auto& session = sessions[i];
                bool keep_alive = true;

                if(revents & (POLLERR | POLLHUP | POLLNVAL))
                {
                    if(!session->processing.load(std::memory_order_acquire))
                    {
                        keep_alive = false;
                    }
                }
                else if(revents & POLLIN)
                {
                    keep_alive = handle_read(session);
                }
                else if(revents & POLLOUT)
                {
                    keep_alive = handle_write(session);
                }

                if(!keep_alive)
                {
                    sessions.erase(sessions.begin() + static_cast<std::ptrdiff_t>(i));
                }
                else
                {
                    i++;
                }
            }
        }
    }
};

ReactorServer::ReactorServer(uint16_t port, ThreadPool& pool) : impl_(std::make_unique<Impl>(port, pool)) {}
ReactorServer::~ReactorServer() = default;

void ReactorServer::run()
{
    impl_->run();
}

void ReactorServer::stop()
{
    impl_->running.store(false, std::memory_order_release);
}

}