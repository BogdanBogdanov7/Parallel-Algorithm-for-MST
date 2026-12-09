#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mst
{
    constexpr uint32_t MAGIC_REQUEST = 0x4D535451; //MSTQ
    constexpr uint32_t MAGIC_RESPONSE = 0x4D535452; //MSTR
    constexpr uint32_t PROTOCOL_VERSION = 1;

    //лимити за защита от препълване на паметта
    constexpr uint32_t MAX_VERTICES = 5'000'000;
    constexpr uint32_t MAX_EDGES = 20'000'000;
    constexpr uint32_t MAX_THREADS = 128;

    enum class StatusCode : uint32_t
    {
        OK = 0,
        INVALID_HEADER = 1,
        PAYLOAD_TOO_LARGE = 2,
        INVALID_EDGE_DATA = 3,
        INTERNAL_ERROR = 4
    };

    #pragma pack(push, 1)

    struct RequestHeader
    {
        uint32_t magic;
        uint32_t version;
        uint32_t num_vertices;
        uint32_t num_edges;
        uint32_t num_threads;
    };

    struct Edge
    {
        uint32_t u;
        uint32_t v;
        double weight;
    };

    struct ResponseHeader
    {
        uint32_t magic;
        uint32_t status;
        uint32_t mst_edge_count;
        double total_weight;
        double compute_time_ms; //време на сървъра за алгоритъма (за бенчмарк)
    };

    #pragma pack(pop)

    static_assert(sizeof(RequestHeader) == 20, "RequestHeader must be 20 bytes");
    static_assert(sizeof(Edge) == 16, "Edge must be 16 bytes");
    static_assert(sizeof(ResponseHeader) == 28, "ResponseHeader must be 28 bytes");

    //валидира хедъра преди да задели памет за ребрата сървъра
    StatusCode validate_request_header(const RequestHeader& header, std::size_t& out_payload_bytes);

    //валидира индексите на върховете и крайността на теглата
    StatusCode validate_edges(uint32_t num_vertices, const std::vector<Edge>& edges);

    //помощни функции за сериализация/десериализация към суров байтов буфер
    std::vector<uint8_t> serialize_request(uint32_t num_vertices, uint32_t num_threads, const std::vector<Edge>& edges);
    std::vector<uint8_t> serialize_response(StatusCode status, double total_weight, double compute_time_ms, const std::vector<Edge>& mst_edges);

    std::string status_to_string(StatusCode status);
}