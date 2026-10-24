#ifndef TOPO_SORT_HPP
#define TOPO_SORT_HPP

#include <string>
#include <vector>
#include "dag.hpp"

// Result of topological sorting
struct TopoResult {
    bool valid = true;
    std::vector<std::string> order;
    std::string error;
};

// Kahn's Algorithm for Topological Sort: O(V + E)
class TopoSort {
public:
    static TopoResult kahn_sort(const DAG& dag);
};

#endif // TOPO_SORT_HPP
