#include "cost_optimizer.hpp"
#include <queue>
#include <limits>
#include <cmath>

namespace AgentScheduler {

double CostOptimizer::compute_critical_path(
    const std::vector<MultiModeTask>& tasks,
    const std::unordered_map<std::string, size_t>& mode_selection,
    std::vector<std::string>& critical_path_out
) {
    critical_path_out.clear();
    if (tasks.empty()) return 0.0;

    std::unordered_map<std::string, const MultiModeTask*> task_map;
    std::unordered_map<std::string, double> duration_map;
    std::unordered_map<std::string, std::vector<std::string>> successors;
    std::unordered_map<std::string, int> indegree;

    for (const auto& t : tasks) {
        task_map[t.task_id] = &t;
        indegree[t.task_id] = 0;
        size_t m_idx = 0;
        auto it = mode_selection.find(t.task_id);
        if (it != mode_selection.end() && it->second < t.modes.size()) {
            m_idx = it->second;
        }
        duration_map[t.task_id] = t.modes.empty() ? 0.0 : t.modes[m_idx].duration;
    }

    for (const auto& t : tasks) {
        for (const auto& dep : t.dependencies) {
            if (task_map.find(dep) != task_map.end()) {
                successors[dep].push_back(t.task_id);
                indegree[t.task_id]++;
            }
        }
    }

    // Kahn's algorithm for topological order
    std::queue<std::string> q;
    for (const auto& t : tasks) {
        if (indegree[t.task_id] == 0) {
            q.push(t.task_id);
        }
    }

    std::vector<std::string> topo_order;
    topo_order.reserve(tasks.size());

    while (!q.empty()) {
        std::string u = q.front();
        q.pop();
        topo_order.push_back(u);

        for (const auto& v : successors[u]) {
            indegree[v]--;
            if (indegree[v] == 0) {
                q.push(v);
            }
        }
    }

    if (topo_order.size() != tasks.size()) {
        // Cycle detected or disconnected tasks
        return 0.0;
    }

    // Forward pass: compute earliest start (ES) and earliest finish (EF)
    std::unordered_map<std::string, double> es, ef;
    double max_ef = 0.0;

    for (const auto& u : topo_order) {
        double max_pred_ef = 0.0;
        const auto& t = *task_map[u];
        for (const auto& dep : t.dependencies) {
            auto it = ef.find(dep);
            if (it != ef.end() && it->second > max_pred_ef) {
                max_pred_ef = it->second;
            }
        }
        es[u] = max_pred_ef;
        ef[u] = max_pred_ef + duration_map[u];
        if (ef[u] > max_ef) {
            max_ef = ef[u];
        }
    }

    // Backward pass: compute latest finish (LF) and latest start (LS)
    std::unordered_map<std::string, double> lf, ls;
    for (const auto& u : topo_order) {
        lf[u] = max_ef;
    }

    for (auto it = topo_order.rbegin(); it != topo_order.rend(); ++it) {
        const std::string& u = *it;
        double min_succ_ls = max_ef;
        bool has_succ = false;
        for (const auto& v : successors[u]) {
            has_succ = true;
            if (ls[v] < min_succ_ls) {
                min_succ_ls = ls[v];
            }
        }
        if (has_succ) {
            lf[u] = min_succ_ls;
        }
        ls[u] = lf[u] - duration_map[u];

        // Tasks with float / slack == 0 are critical
        if (std::abs(ef[u] - lf[u]) < 1e-6) {
            critical_path_out.push_back(u);
        }
    }

    return max_ef;
}

ParetoPoint CostOptimizer::optimize(
    const std::vector<MultiModeTask>& tasks,
    double alpha
) {
    ParetoPoint point;
    point.alpha = std::clamp(alpha, 0.0, 1.0);

    if (tasks.empty()) {
        return point;
    }

    // 1. Initialize each task in its minimum-cost mode
    std::unordered_map<std::string, size_t> current_modes;
    for (const auto& t : tasks) {
        size_t best_m = 0;
        double min_cost = std::numeric_limits<double>::infinity();
        for (size_t m = 0; m < t.modes.size(); ++m) {
            if (t.modes[m].cost < min_cost) {
                min_cost = t.modes[m].cost;
                best_m = m;
            }
        }
        current_modes[t.task_id] = best_m;
    }

    std::vector<std::string> critical_path;
    double current_makespan = compute_critical_path(tasks, current_modes, critical_path);

    // Compute theoretical minimum makespan (all tasks in fastest mode)
    std::unordered_map<std::string, size_t> fastest_modes;
    for (const auto& t : tasks) {
        size_t fastest_m = 0;
        double min_dur = std::numeric_limits<double>::infinity();
        for (size_t m = 0; m < t.modes.size(); ++m) {
            if (t.modes[m].duration < min_dur) {
                min_dur = t.modes[m].duration;
                fastest_m = m;
            }
        }
        fastest_modes[t.task_id] = fastest_m;
    }
    std::vector<std::string> dummy_cp;
    double min_theoretical_makespan = compute_critical_path(tasks, fastest_modes, dummy_cp);

    double target_reduction = point.alpha * (current_makespan - min_theoretical_makespan);

    // 2. Iteratively crash critical-path tasks with maximum efficiency
    struct CandidateUpgrade {
        std::string task_id;
        size_t target_mode = 0;
        double delta_t = 0.0;
        double delta_c = 0.0;
        double efficiency = -1.0;
    };

    while (target_reduction > 1e-6) {
        CandidateUpgrade best_upgrade;

        for (const auto& tid : critical_path) {
            // Find task definition
            const MultiModeTask* task_ptr = nullptr;
            for (const auto& t : tasks) {
                if (t.task_id == tid) {
                    task_ptr = &t;
                    break;
                }
            }
            if (!task_ptr) continue;

            size_t curr_m = current_modes[tid];
            double curr_dur = task_ptr->modes[curr_m].duration;
            double curr_cost = task_ptr->modes[curr_m].cost;

            for (size_t m = 0; m < task_ptr->modes.size(); ++m) {
                if (m == curr_m) continue;
                double cand_dur = task_ptr->modes[m].duration;
                double cand_cost = task_ptr->modes[m].cost;

                if (cand_dur < curr_dur - 1e-6) {
                    double dt = curr_dur - cand_dur;
                    double dc = cand_cost - curr_cost;
                    double eff = 0.0;

                    if (dc > 0.0) {
                        eff = (point.alpha * dt) / ((1.0 - point.alpha + 1e-6) * dc);
                    } else {
                        // Strictly dominant upgrade (faster and same/cheaper cost)
                        eff = 1e9 * dt;
                    }

                    if (eff > best_upgrade.efficiency) {
                        best_upgrade.task_id = tid;
                        best_upgrade.target_mode = m;
                        best_upgrade.delta_t = dt;
                        best_upgrade.delta_c = dc;
                        best_upgrade.efficiency = eff;
                    }
                }
            }
        }

        if (best_upgrade.efficiency < 0.0) {
            // No valid upgrade found
            break;
        }

        // Apply best upgrade
        current_modes[best_upgrade.task_id] = best_upgrade.target_mode;
        target_reduction -= best_upgrade.delta_t;

        // Recompute critical path with updated configuration
        current_makespan = compute_critical_path(tasks, current_modes, critical_path);
    }

    // 3. Compute total financial cost
    double total_cost = 0.0;
    for (const auto& t : tasks) {
        size_t m_idx = current_modes[t.task_id];
        total_cost += t.modes[m_idx].cost;
    }

    point.makespan = current_makespan;
    point.total_cost = total_cost;
    point.selected_modes = current_modes;

    return point;
}

std::vector<ParetoPoint> CostOptimizer::compute_pareto_frontier(
    const std::vector<MultiModeTask>& tasks,
    int num_steps
) {
    std::vector<ParetoPoint> frontier;
    if (tasks.empty()) return frontier;

    if (num_steps < 2) num_steps = 2;
    frontier.reserve(num_steps);

    for (int i = 0; i < num_steps; ++i) {
        double alpha = static_cast<double>(i) / (num_steps - 1);
        ParetoPoint pt = optimize(tasks, alpha);
        frontier.push_back(pt);
    }

    return frontier;
}

} // namespace AgentScheduler

