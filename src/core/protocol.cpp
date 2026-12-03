#include "protocol.hpp"

#include <cmath>
#include <cstring>

namespace mst
{
    StatusCode validate_request_header(const RequestHeader& header, std::size_t& out_payload_bytes)
    {
        if(header.magic != MAGIC_REQUEST || header.version != PROTOCOL_VERSION)
        {
            return StatusCode::INVALID_HEADER;
        }

        if(header.num_vertices == 0 || header.num_vertices > MAX_VERTICES)
        {
            return StatusCode::INVALID_HEADER;
        }

        if(header.num_threads == 0 || header.num_threads > MAX_THREADS)
        {
            return StatusCode::INVALID_HEADER;
        }

        if(header.num_edges > MAX_EDGES)
        {
            return StatusCode::PAYLOAD_TOO_LARGE;
        }

        //безопасно пресмятане на размера в байтове
        out_payload_bytes = static_cast<std::size_t>(header.num_edges) * sizeof(Edge);
        return StatusCode::OK;
    }

    StatusCode validate_edges(uint32_t num_vertices, const std::vector<Edge>& edges)
    {
        for(const auto& e : edges)
        {
            if(e.u >= num_vertices || e.v >= num_vertices)
            {
                return StatusCode::INVALID_EDGE_DATA;
            }
            if(!std::isfinite(e.weight))
            {
                return StatusCode::INVALID_EDGE_DATA;
            }
        }

        return StatusCode::OK;
    }

    std::vector<uint8_t> serialize_request(uint32_t num_vertices, uint32_t num_threads, const std::vector<Edge>& edges)
    {
        RequestHeader header{};
        header.magic = MAGIC_REQUEST;
        header.version = PROTOCOL_VERSION;
        header.num_vertices = num_vertices;
        header.num_edges = static_cast<uint32_t>(edges.size());
        header.num_threads = num_threads;

        const std::size_t payload_size = edges.size() * sizeof(Edge);
        std::vector<uint8_t> buffer(sizeof(RequestHeader) + payload_size);

        std::memcpy(buffer.data(), &header, sizeof(RequestHeader));
        if(payload_size > 0)
        {
            std::memcpy(buffer.data() + sizeof(RequestHeader), edges.data(), payload_size);
        }

        return buffer;
    }

    std::vector<uint8_t> serialize_response(StatusCode status, double total_weight, double compute_time_ms, const std::vector<Edge>& mst_edges)
    {
        ResponseHeader header{};
        header.magic = MAGIC_RESPONSE;
        header.status = static_cast<uint32_t>(status);
        header.mst_edge_count = static_cast<uint32_t>(mst_edges.size());
        header.total_weight = total_weight;
        header.compute_time_ms = compute_time_ms;

        const std::size_t payload_size = mst_edges.size() * sizeof(Edge);
        std::vector<uint8_t> buffer(sizeof(RequestHeader) + payload_size);

        std::memcpy(buffer.data(), &header, sizeof(RequestHeader));
        if(payload_size > 0)
        {
            std::memcpy(buffer.data() + sizeof(RequestHeader), mst_edges.data(), payload_size);
        }

        return buffer;
    }

    std::string status_to_string(StatusCode status)
    {
        switch(status)
        {
            case StatusCode::OK:
                return "OK";
            case StatusCode::INVALID_HEADER:
                return "INVALID_HEADER";
            case StatusCode::PAYLOAD_TOO_LARGE:
                return "PAYLOAD_TOO_LARGE";
            case StatusCode::INVALID_EDGE_DATA:
                return "INVALID_EDGE_DATA";
            case StatusCode::INTERNAL_ERROR:
                return "INTERNAL_ERROR";
            default:
                return "UNKNOWN_STATUS";
        }
    }
}