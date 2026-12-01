#include "bnb.hpp"
#include "greedy.hpp"
#include "serial_sgs.hpp"
#include "critical_path.hpp"
#include <chrono>
#include <cmath>
#include <algorithm>
#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace {
    struct RunningTaskRecord {
        double finish_time = 0.0;
        int worker_idx = 0;
        std::string task_id;
        bool uses_llm = false;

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

    // Helper function: round a root bound up ONLY when every task duration is an integer,
    // because rounding up is invalid for fractional/decimal task durations.
    inline double apply_root_integer_ceil(double bound, bool all_integer_durations) {
        if (all_integer_durations) {
            return std::ceil(bound - 1e-9);
        }
        return bound;
    }
}

ScheduleResult BranchAndBoundScheduler::schedule(
    const Workflow& workflow,
    long long max_states,
    double time_limit_sec,
    const DAG* prebuilt_dag,
    bool enable_llm_bound,
    bool use_old_warm_start,
    bool use_weak_warm_start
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

    // Check if all task durations are integers
    bool all_integer_durations = true;
    for (const auto& t : workflow.tasks) {
        if (std::abs(t.duration - std::round(t.duration)) > 1e-6) {
            all_integer_durations = false;
            break;
        }
    }

    // 1. Critical path and bottom-levels
    CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);
    result.precedence_lower_bound = cp_res.valid ? cp_res.project_duration : 0.0;

    double total_work = 0.0;
    for (const auto& t : workflow.tasks) total_work += t.duration;
    result.workload_lower_bound = apply_root_integer_ceil(total_work / num_workers, all_integer_durations);

    // LLM lower bound at root
    if (workflow.k_llm_slots.has_value() && workflow.k_llm_slots.value() > 0) {
        double total_llm_work = 0.0;
        for (const auto& t : workflow.tasks) {
            if (t.uses_llm) total_llm_work += t.duration;
        }
        result.llm_lower_bound = apply_root_integer_ceil(total_llm_work / workflow.k_llm_slots.value(), all_integer_durations);
    } else {
        result.llm_lower_bound = 0.0;
    }

    // Token sliding-window lower bound at root (LB_token)
    if (workflow.m_tpm.has_value() && workflow.m_tpm.value() > 0) {
        uint64_t total_tokens = 0;
        double min_duration = 1e18;
        for (const auto& t : workflow.tasks) {
            total_tokens += t.estimated_tokens;
            if (t.duration < min_duration) min_duration = t.duration;
        }
        if (tasks_count == 0) min_duration = 0.0;
        if (total_tokens > 0) {
            double num_windows = std::ceil(static_cast<double>(total_tokens) / workflow.m_tpm.value());
            double window_bound = (num_windows > 1.0) ? (num_windows - 1.0) * workflow.window_duration_sec : 0.0;
            result.token_lower_bound = window_bound + (min_duration < 1e17 ? min_duration : 0.0);
        } else {
            result.token_lower_bound = 0.0;
        }
    } else {
        result.token_lower_bound = 0.0;
    }

    result.lower_bound = std::max({result.precedence_lower_bound, result.workload_lower_bound, result.llm_lower_bound, result.token_lower_bound});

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
    // Requirement 4: best makespan among all K-respecting greedy schedules (parallel and serial, all 7 policies)
    ScheduleResult best_greedy_res;
    double best_makespan = 1e18;
    std::vector<ScheduledTask> best_schedule;

    if (use_weak_warm_start) {
        // Weak warm start: initial upper bound is sum of all task durations plus 1, with no initial schedule
        best_makespan = total_work + 1.0;
    } else if (use_old_warm_start) {
        // OLD warm start: only the CRITICAL_PATH parallel greedy schedule
        best_greedy_res = GreedyScheduler::schedule(workflow, PriorityPolicy::CRITICAL_PATH, &dag);
        if (best_greedy_res.status == "OPTIMAL" || best_greedy_res.status == "HEURISTIC") {
            best_makespan = best_greedy_res.makespan;
            best_schedule = best_greedy_res.tasks;
        }
    } else {
        // NEW default warm start: best of all K-respecting greedy schedules (parallel and serial, all 7 policies)
        std::vector<PriorityPolicy> policies = {
            PriorityPolicy::CRITICAL_PATH,
            PriorityPolicy::LPT,
            PriorityPolicy::SPT,
            PriorityPolicy::FIFO,
            PriorityPolicy::LIST,
            PriorityPolicy::LFT,
            PriorityPolicy::MINSLK
        };
        for (auto pol : policies) {
            ScheduleResult r_par = GreedyScheduler::schedule(workflow, pol, &dag);
            if ((r_par.status == "OPTIMAL" || r_par.status == "HEURISTIC") && r_par.makespan < best_makespan) {
                best_makespan = r_par.makespan;
                best_schedule = r_par.tasks;
                best_greedy_res = r_par;
            }
            ScheduleResult r_ser = SerialSGS::schedule(workflow, pol, &dag);
            if ((r_ser.status == "OPTIMAL" || r_ser.status == "HEURISTIC") && r_ser.makespan < best_makespan) {
                best_makespan = r_ser.makespan;
                best_schedule = r_ser.tasks;
                best_greedy_res = r_ser;
            }
        }
    }

    // Root check: If not in weak warm start and greedy equals combined lower bound, return immediately as optimal
    if (!use_weak_warm_start && std::abs(best_makespan - result.lower_bound) < 1e-9) {
        auto end_time_clock = std::chrono::high_resolution_clock::now();
        best_greedy_res.algorithm = "Branch and Bound";
        best_greedy_res.states_explored = 1;
        best_greedy_res.states_pruned = 0;
        best_greedy_res.optimality_proven = true;
        best_greedy_res.status = "OPTIMAL";
        best_greedy_res.precedence_lower_bound = result.precedence_lower_bound;
        best_greedy_res.workload_lower_bound = result.workload_lower_bound;
        best_greedy_res.llm_lower_bound = result.llm_lower_bound;
        best_greedy_res.lower_bound = result.lower_bound;
        best_greedy_res.runtime_us = std::chrono::duration_cast<std::chrono::microseconds>(end_time_clock - start_time_clock).count();
        return best_greedy_res;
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

        double running_llm_remaining = 0.0;
        for (const auto& r : running_tasks) {
            if (r.finish_time > max_running) {
                max_running = r.finish_time;
            }
            running_map[r.task_id] = r.finish_time;
            worker_avail[r.worker_idx] = r.finish_time;
            if (r.uses_llm) {
                running_llm_remaining += std::max(0.0, r.finish_time - current_time);
            }
        }

        // A. Precedence bound (LB_prec)
        double lb_prec = max_running;
        for (const auto& r : running_tasks) {
            double chain_proj = r.finish_time + bottom_levels[r.task_id] - dag.get_task(r.task_id).duration;
            if (chain_proj > lb_prec) {
                lb_prec = chain_proj;
            }
        }

        double unstarted_work = 0.0;
        double unstarted_llm_work = 0.0;
        for (const auto& node : dag.get_nodes()) {
            if (scheduled_ids.find(node) == scheduled_ids.end()) {
                const auto& t = dag.get_task(node);
                double dur = t.duration;
                unstarted_work += dur;
                if (t.uses_llm) {
                    unstarted_llm_work += dur;
                }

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

        // C. LLM bound (LB_llm)
        double lb_llm = 0.0;
        if (workflow.k_llm_slots.has_value() && workflow.k_llm_slots.value() > 0 && enable_llm_bound) {
            lb_llm = current_time + (running_llm_remaining + unstarted_llm_work) / workflow.k_llm_slots.value();
        }

        // D. Token sliding-window bound (LB_token)
        double lb_token = 0.0;
        if (workflow.m_tpm.has_value() && workflow.m_tpm.value() > 0) {
            uint64_t unstarted_tokens = 0;
            double min_unstarted_dur = 1e18;
            for (const auto& node : dag.get_nodes()) {
                if (scheduled_ids.find(node) == scheduled_ids.end()) {
                    const auto& t = dag.get_task(node);
                    unstarted_tokens += t.estimated_tokens;
                    if (t.duration < min_unstarted_dur) {
                        min_unstarted_dur = t.duration;
                    }
                }
            }
            if (unstarted_tokens > 0) {
                double num_windows = std::ceil(static_cast<double>(unstarted_tokens) / workflow.m_tpm.value());
                double window_bound = (num_windows > 1.0) ? (num_windows - 1.0) * workflow.window_duration_sec : 0.0;
                lb_token = current_time + window_bound + (min_unstarted_dur < 1e17 ? min_unstarted_dur : 0.0);
            }
        }

        return std::max({lb_prec, lb_work, lb_llm, lb_token, max_running});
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
        int running_llm_count = 0;
        for (const auto& r : running_tasks) {
            busy_workers.insert(r.worker_idx);
            if (r.uses_llm) {
                running_llm_count++;
            }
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

        // Filter startable tasks respecting K
        std::vector<std::string> startable_tasks;
        for (const auto& tid : ready_tasks) {
            const auto& task = dag.get_task(tid);
            if (!task.uses_llm || !workflow.k_llm_slots.has_value() || running_llm_count < workflow.k_llm_slots.value()) {
                startable_tasks.push_back(tid);
            }
        }

        // Sort startable tasks by descending bottom-level (most critical first for fast pruning), tie-break task_id
        std::sort(startable_tasks.begin(), startable_tasks.end(), [&](const std::string& a, const std::string& b) {
            if (std::abs(bottom_levels[a] - bottom_levels[b]) > 1e-9) {
                return bottom_levels[a] > bottom_levels[b];
            }
            return a < b;
        });

        if (!idle_workers.empty() && !startable_tasks.empty()) {
            int w_idx = idle_workers.front();
            std::string wid = "W" + std::to_string(w_idx);

            // Branch A: Assign one of the startable tasks
            for (const auto& tid : startable_tasks) {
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
                RunningTaskRecord rtr{finish_t, w_idx, tid, task.uses_llm};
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
