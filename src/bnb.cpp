#include "bnb.hpp"
#include "greedy.hpp"
#include "critical_path.hpp"
#include <chrono>
#include <cmath>
#include <algorithm>
#include <unordered_set>
#include <unordered_map>

namespace {
    struct RunningTaskRecord {
        double finish_time = 0.0;
        int worker_idx = 0;
        std::string task_id;

        bool operator<(const RunningTaskRecord& other) const {
            if (std::abs(finish_time - other.finish_time) > 1e-9) {
                return finish_time < other.finish_time;
            }
            if (worker_idx != other.worker_idx) {
                return worker_idx < other.worker_idx;
            }
            return task_id < other.task_id;
        }
    };
}

ScheduleResult BranchAndBoundScheduler::schedule(
    const Workflow& workflow,
    long long max_states,
    double time_limit_sec,
    const DAG* prebuilt_dag
) {
    auto start_time_clock = std::chrono::high_resolution_clock::now();

    DAG local_dag;
    const DAG& dag = prebuilt_dag ? *prebuilt_dag : (local_dag = DAG(workflow.tasks), local_dag);

    int num_workers = workflow.number_of_workers;
    size_t tasks_count = workflow.tasks.size();

    ScheduleResult result;
    result.workflow_id = workflow.workflow_id;
    result.algorithm = "Branch and Bound";
    result.number_of_workers = num_workers;

    if (tasks_count == 0) {
        result.status = "OPTIMAL";
        result.optimality_proven = true;
        return result;
    }

    // 1. Critical path and bottom-levels
    CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);
    result.precedence_lower_bound = cp_res.valid ? cp_res.project_duration : 0.0;

    double total_work = 0.0;
    for (const auto& t : workflow.tasks) total_work += t.duration;
    result.workload_lower_bound = total_work / num_workers;
    result.lower_bound = std::max(result.precedence_lower_bound, result.workload_lower_bound);

    std::unordered_map<std::string, double> bottom_levels;
    if (cp_res.valid) {
        bottom_levels = CriticalPathAnalyzer::compute_bottom_levels(dag, cp_res.topological_order);
    } else {
        for (const auto& t : workflow.tasks) bottom_levels[t.task_id] = t.duration;
    }

    std::unordered_set<std::string> critical_set(cp_res.critical_tasks.begin(), cp_res.critical_tasks.end());

    std::unordered_map<std::string, std::vector<std::string>> preds_map;
    for (const auto& node : dag.get_nodes()) {
        preds_map[node] = dag.get_predecessors(node);
    }

    // 2. Warm-start incumbent with Greedy (Upper Bound)
    ScheduleResult greedy_sol = GreedyScheduler::schedule(workflow, PriorityPolicy::CRITICAL_PATH, &dag);
    double best_makespan = 1e18;
    std::vector<ScheduledTask> best_schedule;

    if (greedy_sol.status == "OPTIMAL" || greedy_sol.status == "HEURISTIC") {
        best_makespan = greedy_sol.makespan;
        best_schedule = greedy_sol.tasks;
    }

    // Root check: If greedy equals max(CP, ceil(sum d / m)), return immediately as optimal
    bool all_integer_durations = true;
    for (const auto& t : workflow.tasks) {
        if (std::abs(t.duration - std::round(t.duration)) > 1e-6) {
            all_integer_durations = false;
            break;
        }
    }
    double root_target = result.lower_bound;
    if (all_integer_durations) {
        root_target = std::max(result.precedence_lower_bound, std::ceil(total_work / num_workers));
    }

    if (std::abs(best_makespan - root_target) < 1e-9) {
        auto end_time_clock = std::chrono::high_resolution_clock::now();
        greedy_sol.algorithm = "Branch and Bound";
        greedy_sol.states_explored = 1;
        greedy_sol.states_pruned = 0;
        greedy_sol.optimality_proven = true;
        greedy_sol.status = "OPTIMAL";
        greedy_sol.runtime_us = std::chrono::duration_cast<std::chrono::microseconds>(end_time_clock - start_time_clock).count();
        return greedy_sol;
    }

    long long states_explored = 0;
    long long states_pruned = 0;
    bool limit_reached = false;
    std::string limit_reason = "";

    // Lower-bound evaluation
    auto calculate_lower_bound = [&](double current_time,
                                     const std::vector<RunningTaskRecord>& running_tasks,
                                     const std::unordered_set<std::string>& scheduled_ids) -> double {
        double max_running = current_time;
        std::unordered_map<std::string, double> running_map;
        std::unordered_map<int, double> worker_avail;
        for (int w = 1; w <= num_workers; ++w) {
            worker_avail[w] = current_time;
        }

        for (const auto& r : running_tasks) {
            if (r.finish_time > max_running) {
                max_running = r.finish_time;
            }
            running_map[r.task_id] = r.finish_time;
            worker_avail[r.worker_idx] = r.finish_time;
        }

        // A. Precedence bound (LB_prec)
        double lb_prec = max_running;

        // Running tasks chain projection: finish + bottom_level - duration
        for (const auto& r : running_tasks) {
            double chain_proj = r.finish_time + bottom_levels[r.task_id] - dag.get_task(r.task_id).duration;
            if (chain_proj > lb_prec) {
                lb_prec = chain_proj;
            }
        }

        // Unstarted tasks chain projection: estimated_start + bottom_level
        double unstarted_work = 0.0;
        for (const auto& node : dag.get_nodes()) {
            if (scheduled_ids.find(node) == scheduled_ids.end()) {
                double dur = dag.get_task(node).duration;
                unstarted_work += dur;

                double es_est = current_time;
                for (const auto& p : preds_map[node]) {
                    auto it = running_map.find(p);
                    if (it != running_map.end() && it->second > es_est) {
                        es_est = it->second;
                    }
                }
                double chain_proj = es_est + bottom_levels[node];
                if (chain_proj > lb_prec) {
                    lb_prec = chain_proj;
                }
            }
        }

        // B. Workload bound (LB_work)
        double total_committed = unstarted_work;
        for (int w = 1; w <= num_workers; ++w) {
            total_committed += worker_avail[w];
        }
        double lb_work = total_committed / num_workers;

        return std::max({lb_prec, lb_work, max_running});
    };

    // Recursive search
    auto search = [&](auto& self,
                      double current_time,
                      std::vector<RunningTaskRecord>& running_tasks,
                      std::unordered_set<std::string>& completed,
                      std::vector<ScheduledTask>& scheduled_tasks) -> void {
        states_explored++;

        if (states_explored >= max_states) {
            limit_reached = true;
            limit_reason = "SEARCH_LIMIT_REACHED";
            return;
        }

        auto now_clock = std::chrono::high_resolution_clock::now();
        double elapsed_sec = std::chrono::duration<double>(now_clock - start_time_clock).count();
        if (elapsed_sec >= time_limit_sec) {
            limit_reached = true;
            limit_reason = "TIME_LIMIT_REACHED";
            return;
        }

        // Base case: all tasks scheduled
        if (scheduled_tasks.size() == tasks_count) {
            double final_time = current_time;
            for (const auto& r : running_tasks) {
                if (r.finish_time > final_time) {
                    final_time = r.finish_time;
                }
            }
            if (final_time < best_makespan) {
                best_makespan = final_time;
                best_schedule = scheduled_tasks;
            }
            return;
        }

        std::unordered_set<std::string> scheduled_ids;
        for (const auto& st : scheduled_tasks) {
            scheduled_ids.insert(st.task_id);
        }

        // Lower-bound pruning check
        double lb = calculate_lower_bound(current_time, running_tasks, scheduled_ids);
        if (lb >= best_makespan - 1e-9) {
            states_pruned++;
            return;
        }

        // Identify busy workers and lowest idle worker
        std::unordered_set<int> busy_workers;
        for (const auto& r : running_tasks) {
            busy_workers.insert(r.worker_idx);
        }
        std::vector<int> idle_workers;
        for (int w = 1; w <= num_workers; ++w) {
            if (busy_workers.find(w) == busy_workers.end()) {
                idle_workers.push_back(w);
            }
        }

        // Identify ready tasks
        std::vector<std::string> ready_tasks;
        for (const auto& node : dag.get_nodes()) {
            if (scheduled_ids.find(node) == scheduled_ids.end()) {
                bool all_preds_done = true;
                for (const auto& p : preds_map[node]) {
                    if (completed.find(p) == completed.end()) {
                        all_preds_done = false;
                        break;
                    }
                }
                if (all_preds_done) {
                    ready_tasks.push_back(node);
                }
            }
        }

        // Sort ready tasks by descending bottom-level (most critical first for fast pruning)
        std::sort(ready_tasks.begin(), ready_tasks.end(), [&](const std::string& a, const std::string& b) {
            if (std::abs(bottom_levels[a] - bottom_levels[b]) > 1e-9) {
                return bottom_levels[a] > bottom_levels[b];
            }
            return a < b;
        });

        if (!idle_workers.empty() && !ready_tasks.empty()) {
            int w_idx = idle_workers.front();
            std::string wid = "W" + std::to_string(w_idx);

            // Branch A: Assign one of the ready tasks
            for (const auto& tid : ready_tasks) {
                const auto& task = dag.get_task(tid);
                double start_t = current_time;
                double finish_t = current_time + task.duration;

                ScheduledTask new_st;
                new_st.task_id = tid;
                new_st.name = task.name;
                new_st.worker_index = w_idx;
                new_st.worker_id = wid;
                new_st.start_time = start_t;
                new_st.finish_time = finish_t;
                new_st.duration = task.duration;
                new_st.execution_order = static_cast<int>(scheduled_tasks.size()) + 1;
                new_st.is_critical = (critical_set.find(tid) != critical_set.end());
                new_st.uses_llm = task.uses_llm;

                scheduled_tasks.push_back(new_st);
                RunningTaskRecord rtr{finish_t, w_idx, tid};
                auto insert_pos = std::lower_bound(running_tasks.begin(), running_tasks.end(), rtr);
                running_tasks.insert(insert_pos, rtr);

                self(self, current_time, running_tasks, completed, scheduled_tasks);

                running_tasks.erase(std::find_if(running_tasks.begin(), running_tasks.end(),
                    [&](const RunningTaskRecord& r) { return r.task_id == tid; }));
                scheduled_tasks.pop_back();

                if (limit_reached) return;
            }

            // Branch B ("intentional idle"):
            // Intentionally leave w_idx idle until the earliest running task completes
            if (!running_tasks.empty()) {
                double next_event_time = running_tasks.front().finish_time;
                std::vector<RunningTaskRecord> remaining_running;
                std::vector<std::string> newly_completed;

                for (const auto& r : running_tasks) {
                    if (std::abs(r.finish_time - next_event_time) < 1e-9) {
                        newly_completed.push_back(r.task_id);
                    } else {
                        remaining_running.push_back(r);
                    }
                }

                for (const auto& cid : newly_completed) {
                    completed.insert(cid);
                }

                self(self, next_event_time, remaining_running, completed, scheduled_tasks);

                for (const auto& cid : newly_completed) {
                    completed.erase(cid);
                }
            }
        } else if (!running_tasks.empty()) {
            double next_event_time = running_tasks.front().finish_time;
            std::vector<RunningTaskRecord> remaining_running;
            std::vector<std::string> newly_completed;

            for (const auto& r : running_tasks) {
                if (std::abs(r.finish_time - next_event_time) < 1e-9) {
                    newly_completed.push_back(r.task_id);
                } else {
                    remaining_running.push_back(r);
                }
            }

            for (const auto& cid : newly_completed) {
                completed.insert(cid);
            }

            self(self, next_event_time, remaining_running, completed, scheduled_tasks);

            for (const auto& cid : newly_completed) {
                completed.erase(cid);
            }
        }
    };

    std::vector<RunningTaskRecord> init_running;
    std::unordered_set<std::string> init_completed;
    std::vector<ScheduledTask> init_scheduled;

    search(search, 0.0, init_running, init_completed, init_scheduled);

    auto end_time_clock = std::chrono::high_resolution_clock::now();
    result.runtime_us = std::chrono::duration_cast<std::chrono::microseconds>(end_time_clock - start_time_clock).count();
    result.states_explored = states_explored;
    result.states_pruned = states_pruned;

    if (best_schedule.empty()) {
        result.status = limit_reached ? limit_reason : "DEADLOCK_DETECTED";
        result.optimality_proven = false;
        result.error = "No valid schedule found within search limits.";
        return result;
    }

    result.tasks = best_schedule;
    result.makespan = best_makespan;

    std::vector<std::pair<double, std::string>> order_pairs;
    for (const auto& st : best_schedule) {
        order_pairs.push_back({st.start_time, st.task_id});
    }
    std::sort(order_pairs.begin(), order_pairs.end());
    for (const auto& p : order_pairs) {
        result.execution_order.push_back(p.second);
    }

    // Worker metrics
    std::unordered_map<int, double> worker_busy;
    for (int w = 1; w <= num_workers; ++w) worker_busy[w] = 0.0;
    for (const auto& st : best_schedule) {
        worker_busy[st.worker_index] += st.duration;
    }

    double total_capacity = num_workers * best_makespan;
    double total_busy = 0.0;
    for (int w = 1; w <= num_workers; ++w) {
        std::string wid = "W" + std::to_string(w);
        WorkerMetric wm;
        wm.worker_id = wid;
        wm.busy_time = worker_busy[w];
        wm.idle_time = std::max(0.0, best_makespan - worker_busy[w]);
        wm.utilization = best_makespan > 1e-9 ? (worker_busy[w] / best_makespan) : 0.0;
        result.per_worker_metrics[wid] = wm;
        total_busy += worker_busy[w];
    }
    result.total_busy_time = total_busy;
    result.total_idle_time = std::max(0.0, total_capacity - total_busy);
    result.worker_utilization = total_capacity > 1e-9 ? (total_busy / total_capacity) : 0.0;

    if (limit_reached) {
        result.optimality_proven = false;
        result.status = limit_reason;
    } else {
        result.optimality_proven = true;
        result.status = "OPTIMAL";
    }

    return result;
}
