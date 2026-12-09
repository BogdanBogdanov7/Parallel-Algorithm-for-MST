#include "reactor.hpp"
#include "kruskal.hpp"
#include "protocol.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <atomic>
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
            SOCKET fd {INVALID_SOCKET};
            std::vector<uint8_t> recv_buf;
            std::size_t expected_bytes {sizeof(RequestHeader)};
            bool head_parsed {false};

            std::atomic<bool> processing {false};
            std::atomic<bool> has_response {false};
            std::vector<uint8_t> send_buf;
            std::size_t send_offset {0};

            explicit ClientSession(SOCKET s) : fd(s)
            {
                recv_buf.reserve(sizeof(RequestHeader));
            }

            ~ClientSession()
            {
                if(fd != INVALID_SOCKET)
                {
                    closesocket(fd);
                }
            }
        };

        bool set_non_blocking(SOCKET s)
        {
            u_long mode = 1;
            return ioctlsocket(s, FIONBIO, &mode) == 0;
        }
    }

    struct ReactorServer::Impl
    {
        uint16_t port;
        SOCKET listen_fd {INVALID_SOCKET};
        std::atomic<bool> running {false};
        std::vector<std::shared_ptr<ClientSession>> sessions;

        Impl(uint16_t p, ThreadPool& tp) : port(p), pool(tp)
        {
            WSADATA wsa_data{};
            if(WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0)
            {
                throw std::runtime_error("WSAStartur failed");
            }

            
        }
    };
}

#endif