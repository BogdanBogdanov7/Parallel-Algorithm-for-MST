#include "kruskal.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <random>

//сравнение между T1 и T4

int main()
{
    using namespace mst;

    const uint32_t V = 100'000;
    const uint32_t E = 800'000;

    std::mt19937 rng(42); //бърз генератор за случайни числа, 42 е началната стойност и всеки път ще имаме една и съща последователност от числа
    std::uniform_real_distribution<double> weight_dist(1.0, 1000.0); //задаваме диапазон, в който да се генерират теглата

    std::vector<Edge> edges;
    edges.reserve(E);

    //свързаност чрез начално mst
    for(uint32_t v = 1; v < V; v++)
    {
        std::uniform_int_distribution<uint32_t> parent_dist(0, v-1);
        edges.push_back({parent_dist(rng), v, weight_dist(rng)});
    }

    //добавяме останалите случайни ребра
    std::uniform_int_distribution<uint32_t> vertex_dist(0, V-1);
    while(edges.size() < E)
    {
        uint32_t u = vertex_dist(rng);
        uint32_t v = vertex_dist(rng);

        if(u != v)
        {
            edges.push_back({u, v, weight_dist(rng)});
        }
    }

    ThreadPool pool(8);
    auto res1 = run_parallel_kruskal(V, edges, 1, pool);
    auto res4 = run_parallel_kruskal(V, edges, 4, pool);

    assert(res1.is_connected && res4.is_connected);
    assert(res1.mst_edges.size() == V - 1);
    assert(res4.mst_edges.size() == V - 1);
    assert(std::abs(res1.total_weight - res4.total_weight) < 1e-6);

    std::cout << "MST total weight: " << res1.total_weight << "\n";
    std::cout << "1 thread (T1): " << res1.compute_time_ms << "ms\n";
    std::cout << "4 thread (T4): " << res4.compute_time_ms << "ms\n";
    std::cout << "Speedup (S4): " << (res1.compute_time_ms / res4.compute_time_ms) << "x\n";

    return 0;
}