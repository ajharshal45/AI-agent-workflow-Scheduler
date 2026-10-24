#include "cycle_detect.hpp"
#include <unordered_map>
#include <algorithm>

namespace {
    enum Color {
        WHITE = 0, // Unvisited
        GRAY = 1,  // Currently in DFS recursion stack
        BLACK = 2  // Fully processed
    };

    bool dfs(const std::string& node,
             const DAG& dag,
             std::unordered_map<std::string, Color>& color,
             std::vector<std::string>& path,
             std::vector<std::string>& cycle_out) {
        color[node] = GRAY;
        path.push_back(node);

        for (const auto& succ : dag.get_successors(node)) {
            if (color[succ] == GRAY) {
                // Back-edge found -> cycle detected!
                // Reconstruct cycle: from 'succ' in path to the end, then 'succ'
                auto it = std::find(path.begin(), path.end(), succ);
                if (it != path.end()) {
                    cycle_out.assign(it, path.end());
                    cycle_out.push_back(succ);
                } else {
                    cycle_out = {succ, node, succ};
                }
                return true;
            } else if (color[succ] == WHITE) {
                if (dfs(succ, dag, color, path, cycle_out)) {
                    return true;
                }
            }
        }

        path.pop_back();
        color[node] = BLACK;
        return false;
    }
}

CycleResult CycleDetector::detect_cycle(const DAG& dag) {
    CycleResult result;
    const auto& nodes = dag.get_nodes();
    std::unordered_map<std::string, Color> color;
    for (const auto& node : nodes) {
        color[node] = WHITE;
    }

    std::vector<std::string> path;
    for (const auto& node : nodes) {
        if (color[node] == WHITE) {
            if (dfs(node, dag, color, path, result.cycle_path)) {
                result.has_cycle = true;
                result.error_message = "Directed cycle detected: ";
                for (size_t i = 0; i < result.cycle_path.size(); ++i) {
                    result.error_message += (i > 0 ? " -> " : "") + result.cycle_path[i];
                }
                return result;
            }
        }
    }

    result.has_cycle = false;
    return result;
}
