#ifndef COST_OPTIMIZER_HPP
#define COST_OPTIMIZER_HPP

#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

namespace AgentScheduler {

// Represents one candidate execution mode for a task (e.g. distilled vs frontier model)
struct TaskExecutionMode {
    std::string mode_id;
    double duration = 0.0; // In seconds
    double cost = 0.0;     // In USD
};

// Represents a task with multiple candidate execution modes
struct MultiModeTask {
    std::string task_id;
    std::string name;
    std::vector<std::string> dependencies;
    std::vector<TaskExecutionMode> modes;
};

// Result of bi-objective optimization for a specific preference weight alpha
struct ParetoPoint {
    double alpha = 0.0;        // Weight in [0.0, 1.0]: 0.0 = min cost, 1.0 = min makespan
    double makespan = 0.0;     // Critical path duration in seconds
    double total_cost = 0.0;   // Cumulative financial expenditure in USD
    std::unordered_map<std::string, size_t> selected_modes; // task_id -> mode index
};

// Critical-Path Slack Crashing Heuristic (Algorithm 2)
// Solves the Discrete Time-Cost Trade-Off Problem (DTCTP) in sub-10ms time without external solvers.
class CostOptimizer {
public:
    // Solves for a single preference weight alpha in [0.0, 1.0]
    static ParetoPoint optimize(
        const std::vector<MultiModeTask>& tasks,
        double alpha
    );

    // Sweeps alpha in num_steps across [0.0, 1.0] to compute the full Pareto Frontier
    static std::vector<ParetoPoint> compute_pareto_frontier(
        const std::vector<MultiModeTask>& tasks,
        int num_steps = 11
    );

    // Helper: compute makespan and identify critical path tasks under a given mode assignment
    static double compute_critical_path(
        const std::vector<MultiModeTask>& tasks,
        const std::unordered_map<std::string, size_t>& mode_selection,
        std::vector<std::string>& critical_path_out
    );
};

} // namespace AgentScheduler

#endif // COST_OPTIMIZER_HPP

