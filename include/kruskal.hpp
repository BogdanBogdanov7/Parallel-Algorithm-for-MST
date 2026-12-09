#pragma once

#include "protocol.hpp"
#include "thread_pool.hpp"

#include <cstdint>
#include <vector>

namespace mst
{
class DisjointSet
{
public:
    explicit DisjointSet(uint32_t num_vertices);

    //намира корена на компонентата с path compression
    uint32_t find(uint32_t x);

    //обединява две компоненти с union by rank
    bool unite(uint32_t x, uint32_t y);

private:
    std::vector<uint32_t> parent_;
    std::vector<uint32_t> rank_;
};

struct KruskalResult
{
    std::vector<Edge> mst_edges;
    double total_weight {0.0};
    double compute_time_ms {0.0};
    bool is_connected {false};
};

KruskalResult run_parallel_kruskal(uint32_t num_vertices, std::vector<Edge> edges, uint32_t num_threads, ThreadPool& pool);
}