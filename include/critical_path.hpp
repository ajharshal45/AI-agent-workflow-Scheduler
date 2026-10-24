#ifndef CRITICAL_PATH_HPP
#define CRITICAL_PATH_HPP

#include <string>
#include <vector>
#include <unordered_map>
#include "dag.hpp"

constexpr double FLOAT_TOLERANCE = 1e-9;

// Metrics for an individual task computed by CPM
struct TaskMetrics {
    std::string task_id;
    std::string name;
    double duration = 0.0;
    double ES = 0.0;    // Earliest Start
    double EF = 0.0;    // Earliest Finish
    double LS = 0.0;    // Latest Start
    double LF = 0.0;    // Latest Finish
    double slack = 0.0; // Total Float / Slack = LS - ES
    bool is_critical = false;
};

// Result of Critical Path Analysis
struct CriticalPathResult {
    bool valid = true;
    std::string error;
    double project_duration = 0.0;
    std::vector<std::string> topological_order;
    std::vector<std::string> critical_tasks; // All tasks where slack < 1e-9
    std::vector<std::string> critical_path;  // Longest critical chain
    std::unordered_map<std::string, TaskMetrics> task_metrics;
};

// Critical Path Method (CPM) using Forward and Reverse DP passes: O(V + E)
class CriticalPathAnalyzer {
public:
    static CriticalPathResult analyze(const DAG& dag);

    // Computes bottom levels: b(u) = duration(u) + max_{v in succ}(b(v)) in O(V + E)
    static std::unordered_map<std::string, double> compute_bottom_levels(
        const DAG& dag,
        const std::vector<std::string>& topo_order
    );
};

#endif // CRITICAL_PATH_HPP
