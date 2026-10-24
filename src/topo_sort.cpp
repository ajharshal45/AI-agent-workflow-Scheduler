#include "topo_sort.hpp"
#include <queue>

TopoResult TopoSort::kahn_sort(const DAG& dag) {
    TopoResult result;
    const auto& nodes = dag.get_nodes();
    size_t V = nodes.size();

    if (V == 0) {
        result.valid = true;
        return result;
    }

    auto indegree = dag.get_indegree_map();
    std::queue<std::string> q;

    // Enqueue all nodes with in-degree 0 (source tasks)
    for (const auto& node : nodes) {
        if (indegree[node] == 0) {
            q.push(node);
        }
    }

    // Process nodes in FIFO order
    while (!q.empty()) {
        std::string u = q.front();
        q.pop();
        result.order.push_back(u);

        for (const auto& v : dag.get_successors(u)) {
            indegree[v]--;
            if (indegree[v] == 0) {
                q.push(v);
            }
        }
    }

    // Check for cycles: if processed count < V, a cycle exists
    if (result.order.size() == V) {
        result.valid = true;
    } else {
        result.valid = false;
        result.error = "Cycle detected in graph: topological sort only ordered " +
                       std::to_string(result.order.size()) + " of " + std::to_string(V) + " tasks.";
        result.order.clear();
    }

    return result;
}
