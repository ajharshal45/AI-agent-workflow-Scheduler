#include "critical_path.hpp"
#include "topo_sort.hpp"
#include <cmath>
#include <algorithm>

CriticalPathResult CriticalPathAnalyzer::analyze(const DAG& dag) {
    CriticalPathResult result;
    const auto& nodes = dag.get_nodes();

    if (nodes.empty()) {
        result.valid = true;
        result.project_duration = 0.0;
        return result;
    }

    // 1. Topological Sort (Kahn's Algorithm, O(V + E))
    TopoResult topo = TopoSort::kahn_sort(dag);
    if (!topo.valid) {
        result.valid = false;
        result.error = "Cannot compute Critical Path: " + topo.error;
        return result;
    }
    result.topological_order = topo.order;
    const auto& topo_order = result.topological_order;

    // DP Tables
    std::unordered_map<std::string, double> ES;
    std::unordered_map<std::string, double> EF;
    std::unordered_map<std::string, double> LS;
    std::unordered_map<std::string, double> LF;
    std::unordered_map<std::string, double> slack;

    // 2. Forward Pass: Earliest Start (ES) and Earliest Finish (EF) in O(V + E)
    double project_duration = 0.0;
    for (const auto& u : topo_order) {
        const auto& preds = dag.get_predecessors(u);
        double max_ef = 0.0;
        for (const auto& p : preds) {
            if (EF[p] > max_ef) {
                max_ef = EF[p];
            }
        }
        ES[u] = max_ef;
        EF[u] = ES[u] + dag.get_task(u).duration;
        if (EF[u] > project_duration) {
            project_duration = EF[u];
        }
    }
    result.project_duration = project_duration;

    // 3. Reverse Pass: Latest Finish (LF) and Latest Start (LS) in O(V + E)
    // Simultaneously calculate the longest critical chain pointer for O(V + E) reconstruction
    std::unordered_map<std::string, double> longest_crit_dist;
    std::unordered_map<std::string, std::string> best_crit_succ;

    for (auto it = topo_order.rbegin(); it != topo_order.rend(); ++it) {
        const std::string& u = *it;
        const auto& succs = dag.get_successors(u);
        const auto& task = dag.get_task(u);

        if (succs.empty()) {
            LF[u] = project_duration;
        } else {
            double min_ls = 1e18;
            for (const auto& s : succs) {
                if (LS[s] < min_ls) {
                    min_ls = LS[s];
                }
            }
            LF[u] = min_ls;
        }
        LS[u] = LF[u] - task.duration;
        slack[u] = LS[u] - ES[u];
        if (std::abs(slack[u]) < FLOAT_TOLERANCE) {
            slack[u] = 0.0;
        }

        // Initialize longest critical distance from u to sink
        longest_crit_dist[u] = task.duration;
        best_crit_succ[u] = "";

        // Check critical successors along zero-slack edges: EF[u] == ES[s] and slack[s] == 0
        if (std::abs(slack[u]) < FLOAT_TOLERANCE) {
            double max_sub_dist = -1.0;
            std::string selected_succ = "";

            for (const auto& s : succs) {
                if (std::abs(slack[s]) < FLOAT_TOLERANCE && std::abs(EF[u] - ES[s]) < FLOAT_TOLERANCE) {
                    if (longest_crit_dist[s] > max_sub_dist) {
                        max_sub_dist = longest_crit_dist[s];
                        selected_succ = s;
                    }
                }
            }

            if (!selected_succ.empty()) {
                longest_crit_dist[u] = task.duration + max_sub_dist;
                best_crit_succ[u] = selected_succ;
            }
        }
    }

    // 4. Identify critical tasks
    for (const auto& u : topo_order) {
        if (std::abs(slack[u]) < FLOAT_TOLERANCE) {
            result.critical_tasks.push_back(u);
        }
    }

    // 5. Critical Path Reconstruction in O(V + E):
    // Find the critical node with no critical predecessor (or ES == 0) that maximizes longest_crit_dist
    std::string best_source = "";
    double max_source_dist = -1.0;

    for (const auto& u : result.critical_tasks) {
        // Source on critical path has ES == 0 or no critical predecessors
        bool has_crit_pred = false;
        for (const auto& p : dag.get_predecessors(u)) {
            if (std::abs(slack[p]) < FLOAT_TOLERANCE && std::abs(EF[p] - ES[u]) < FLOAT_TOLERANCE) {
                has_crit_pred = true;
                break;
            }
        }

        if (!has_crit_pred) {
            if (longest_crit_dist[u] > max_source_dist) {
                max_source_dist = longest_crit_dist[u];
                best_source = u;
            }
        }
    }

    // Fallback: if no distinct critical source found, pick critical task with highest dist
    if (best_source.empty() && !result.critical_tasks.empty()) {
        best_source = result.critical_tasks.front();
        for (const auto& u : result.critical_tasks) {
            if (longest_crit_dist[u] > max_source_dist) {
                max_source_dist = longest_crit_dist[u];
                best_source = u;
            }
        }
    }

    // Walk the successor pointers in O(V)
    std::string curr = best_source;
    while (!curr.empty()) {
        result.critical_path.push_back(curr);
        curr = best_crit_succ[curr];
    }

    // 6. Populate TaskMetrics map
    for (const auto& u : topo_order) {
        const auto& t = dag.get_task(u);
        TaskMetrics tm;
        tm.task_id = t.task_id;
        tm.name = t.name;
        tm.duration = t.duration;
        tm.ES = ES[u];
        tm.EF = EF[u];
        tm.LS = LS[u];
        tm.LF = LF[u];
        tm.slack = slack[u];
        tm.is_critical = (std::abs(slack[u]) < FLOAT_TOLERANCE);
        result.task_metrics[u] = tm;
    }

    result.valid = true;
    return result;
}

std::unordered_map<std::string, double> CriticalPathAnalyzer::compute_bottom_levels(
    const DAG& dag,
    const std::vector<std::string>& topo_order
) {
    std::unordered_map<std::string, double> bottom_levels;

    // Traverse in reverse topological order: b(u) = duration(u) + max_{s in succ}(b(s))
    for (auto it = topo_order.rbegin(); it != topo_order.rend(); ++it) {
        const std::string& u = *it;
        const auto& succs = dag.get_successors(u);
        double max_succ_b = 0.0;
        for (const auto& s : succs) {
            auto s_it = bottom_levels.find(s);
            if (s_it != bottom_levels.end() && s_it->second > max_succ_b) {
                max_succ_b = s_it->second;
            }
        }
        bottom_levels[u] = dag.get_task(u).duration + max_succ_b;
    }

    return bottom_levels;
}
