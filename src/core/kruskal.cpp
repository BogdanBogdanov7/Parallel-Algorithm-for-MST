#include "kruskal.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <future>

namespace mst
{
DisjointSet::DisjointSet(uint32_t num_vertices) : parent_(num_vertices), rank_(num_vertices, 0)
{
    for(uint32_t i = 0; i < num_vertices; i++)
    {
        parent_[i] = i;
    }
}

uint32_t DisjointSet::find(uint32_t x)
{
    if(parent_[x] != x)
    {
        parent_[x] = find(parent_[x]); //изравнява дървото, за да може търсенето да е по-бързо
    }

    return parent_[x];
}

bool DisjointSet::unite(uint32_t x, uint32_t y)
{
    uint32_t root_x = find(x);
    uint32_t root_y = find(y);

    if(root_x == root_y)
    {
        return false; //false, защото се опитваме да обединим едно и също дърво
    }

    if(rank_[root_x] < rank_[root_y])
    {
        parent_[root_x] = root_y;
    }
    else if(rank_[root_x] > rank_[root_y])
    {
        parent_[root_y] = root_x;
        rank_[root_x]++;
    }
    else
    {
        parent_[root_y] = root_x;
        rank_[root_x]++;
    }

    return true;
}

KruskalResult run_parallel_kruskal(uint32_t num_vertices, std::vector<Edge> edges, uint32_t num_threads, ThreadPool& pool)
{
    const auto start_time = std::chrono::steady_clock::now();

    KruskalResult result;
    if(num_vertices == 0)
    {
        return result;
    }

    const auto edge_compare = [](const Edge& a, const Edge& b)
    {
        return a.weight < b.weight;
    };

    const std::size_t total_edges = edges.size();
    const std::size_t chunks = std::min<std::size_t>(std::max<uint32_t>(1, num_threads), std::max<std::size_t>(1, total_edges));

    if(chunks == 1 || total_edges < 1024)
    {
        std::sort(edges.begin(), edges.end(), edge_compare);
    }
    else
    {
        //разделяме ребрата на равни блокове
        std::vector<std::size_t> bounds(chunks + 1, 0);
        const std::size_t base_size = total_edges / chunks;
        const std::size_t remainder = total_edges % chunks;

        for(std::size_t i = 0; i < chunks; i++)
        {
            bounds[i+1] = bounds[i] + base_size + (i < remainder ? 1 : 0);
        }

        //паралелно сортиране на първите (chunks-1) блока в threadpool
        std::vector<std::future<void>> futures;
        futures.reserve(chunks-1);

        for(std::size_t i = 0; i < chunks-1; i++)
        {
            const std::size_t begin_idx = bounds[i];
            const std::size_t end_idx = bounds[i+1];

            futures.emplace_back(pool.enqueue([&edges, begin_idx, end_idx, &edge_compare]()
            {
                std::sort(edges.begin() + static_cast<std::ptrdiff_t>(begin_idx),
                edges.begin() + static_cast<std::ptrdiff_t>(end_idx),
                edge_compare);
            }));
        }

        //последният блок се сортира от текущата нишка, за да се избегне deadlock
        std::sort(edges.begin() + static_cast<std::ptrdiff_t>(bounds[chunks - 1]),
        edges.begin() + static_cast<std::ptrdiff_t>(bounds[chunks]),
        edge_compare);
        
        for(auto& fut : futures)
        {
            fut.get();
        }

        //тъй като правим MergeSort
        //това е стъпката, в която сливаме (merge-ваме) сортираните блокове
        std::vector<Edge> scratch(total_edges);
        while(bounds.size() > 2)
        {
            std::vector<std::size_t> next_bounds;
            next_bounds.reserve((bounds.size() + 1) / 2);
            next_bounds.push_back(0);

            const std::size_t num_ranges = bounds.size() - 1;

            for(std::size_t i = 0; i < num_ranges; i += 2)
            {
                if(i+1 < num_ranges)
                {
                    const std::size_t left_start = bounds[i];
                    const std::size_t mid = bounds[i+1];
                    const std::size_t right_end = bounds[i+2];

                    std::merge(
                        edges.begin() + static_cast<std::ptrdiff_t>(left_start),
                        edges.begin() + static_cast<std::ptrdiff_t>(mid),
                        edges.begin() + static_cast<std::ptrdiff_t>(mid),
                        edges.begin() + static_cast<std::ptrdiff_t>(right_end),
                        scratch.begin() + static_cast<std::ptrdiff_t>(left_start),
                        edge_compare
                    );
                    next_bounds.push_back(right_end);
                }
                else
                {
                    const std::size_t left_start = bounds[i];
                    const std::size_t left_end = bounds[i+1];
                    std::copy(
                        edges.begin() + static_cast<std::ptrdiff_t>(left_start),
                        edges.begin() + static_cast<std::ptrdiff_t>(left_end),
                        scratch.begin() + static_cast<std::ptrdiff_t>(left_start)
                    );
                    next_bounds.push_back(left_end);
                }
            }
            edges.swap(scratch);
            bounds = std::move(next_bounds);
        }
    }

    //градим mst с union-find
    DisjointSet dsu(num_vertices);
    result.mst_edges.reserve(num_vertices - 1);

    for(const auto& edge : edges)
    {
        if(dsu.unite(edge.u, edge.v))
        {
            result.mst_edges.push_back(edge);
            result.total_weight += edge.weight;

            if(result.mst_edges.size() == static_cast<std::size_t>(num_vertices - 1))
            {
                break;
            }
        }
    }

    result.is_connected = (result.mst_edges.size() == static_cast<std::size_t>(num_vertices - 1));

    const auto end_time = std::chrono::steady_clock::now();
    result.compute_time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();

    return result;
}
}