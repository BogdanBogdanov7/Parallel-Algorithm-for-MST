#include "protocol.hpp"
#include <cassert>
#include <iostream>
#include <limits>

int main()
{
    using namespace mst;

    //test with a valid request
    std::vector<Edge> valid_edges
    {
        {0, 1, 4.5},
        {1, 2, 2.0},
        {0, 2, 3.1}
    };

    auto raw_packet = serialize_request(3, 4, valid_edges);
    RequestHeader parsed_hdr{};
    memcpy(&parsed_hdr, raw_packet.data(), sizeof(RequestHeader));

    std::size_t expected_bytes = 0;
    assert(validate_request_header(parsed_hdr, expected_bytes) == StatusCode::OK);
    assert(expected_bytes == valid_edges.size() * sizeof(Edge));
    assert(validate_edges(parsed_hdr.num_vertices, valid_edges) == StatusCode::OK);
    
    //test with an invalid request
    std::vector<Edge> bad_index = {{0, 5, 1.0}};
    assert(validate_edges(3, bad_index) == StatusCode::INVALID_EDGE_DATA);

    std::vector<Edge> nan_weight = {{0, 1, std::numeric_limits<double>::quiet_NaN()}};
    assert(validate_edges(3, nan_weight) == StatusCode::INVALID_EDGE_DATA);

    std::cout << "Protocol & validation tests passed successfully!\n";

    return 0;
}