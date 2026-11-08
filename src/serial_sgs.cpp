#include "serial_sgs.hpp"
#include "critical_path.hpp"
#include "schedule_checker.hpp"
#include <chrono>
#include <cmath>
#include <algorithm>
#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace {
    // Structure holding task attributes for candidate priority evaluation in Serial SGS
    struct SerialCandidate {
        std::string task_id;
        double bottom_level = 0.0;
        double slack = 0.0;
        double duration = 0.0;
        double latest_finish = 0.0;
        int topo_index = 0;
        int input_order = 0;
        PriorityPolicy policy = PriorityPolicy::CRITICAL_PATH;

        // Returns true if candidate 'a' has strictly higher priority than candidate 'b'
        static bool is_higher_priority(const SerialCandidate& a, const SerialCandidate& b) {
            if (a.policy == PriorityPolicy::CRITICAL_PATH) {
                // 1. Highest bottom level first
                if (std::abs(a.bottom_level - b.bottom_level) > 1e-9) {
                    return a.bottom_level > b.bottom_level;
                }
                // 2. Lowest slack first
                if (std::abs(a.slack - b.slack) > 1e-9) {
                    return a.slack < b.slack;
                }
                // 3. Deterministic tie-break task_id ascending
                return a.task_id < b.task_id;
            } else if (a.policy == PriorityPolicy::LPT) {
                if (std::abs(a.duration - b.duration) > 1e-9) {
                    return a.duration > b.duration;
                }
                return a.task_id < b.task_id;
            } else if (a.policy == PriorityPolicy::SPT) {
                if (std::abs(a.duration - b.duration) > 1e-9) {
                    return a.duration < b.duration;
                }
                return a.task_id < b.task_id;
            } else if (a.policy == PriorityPolicy::FIFO) {
                if (a.topo_index != b.topo_index) {
                    return a.topo_index < b.topo_index;
                }
                return a.task_id < b.task_id;
            } else if (a.policy == PriorityPolicy::LIST) {
                if (a.input_order != b.input_order) {
                    return a.input_order < b.input_order;
                }
                return a.task_id < b.task_id;
            } else if (a.policy == PriorityPolicy::LFT) {
                // 1. Lowest latest finish time first
                if (std::abs(a.latest_finish - b.latest_finish) > 1e-9) {
                    return a.latest_finish < b.latest_finish;
                }
                // 2. Tie-break lower slack first
                if (std::abs(a.slack - b.slack) > 1e-9) {
                    return a.slack < b.slack;
                }
                // 3. Deterministic tie-break task_id ascending
                return a.task_id < b.task_id;
            } else if (a.policy == PriorityPolicy::MINSLK) {
                // 1. Lowest slack first
                if (std::abs(a.slack - b.slack) > 1e-9) {
                    return a.slack < b.slack;
                }
                // 2. Tie-break lower latest finish time first
                if (std::abs(a.latest_finish - b.latest_finish) > 1e-9) {
                    return a.latest_finish < b.latest_finish;
                }
                // 3. Deterministic tie-break task_id ascending
                return a.task_id < b.task_id;
            }
            return a.task_id < b.task_id;
        }
    };

    // Intermediate record for a scheduled task before worker assignment
    struct IntervalRecord {
        std::string task_id;
        double start_time = 0.0;
        double finish_time = 0.0;
        double duration = 0.0;
        bool uses_llm = false;
    };
}

ScheduleResult SerialSGS::schedule(
    const Workflow& workflow,
    PriorityPolicy policy,
    const DAG* prebuilt_dag
) {
    auto start_time_clock = std::chrono::high_resolution_clock::now();

    DAG local_dag;
    const DAG& dag = prebuilt_dag ? *prebuilt_dag : (local_dag = DAG(workflow.tasks), local_dag);

    int num_workers = workflow.number_of_workers;
    size_t tasks_count = workflow.tasks.size();

    ScheduleResult result;
    result.workflow_id = workflow.workflow_id;
    result.algorithm = "Serial SGS";
    result.priority_policy = GreedyScheduler::policy_to_string(policy);
    result.number_of_workers = num_workers;

    if (tasks_count == 0) {
        result.status = "OPTIMAL";
        result.optimality_proven = true;
        return result;
    }

    // 1. CPM analysis for lower bounds and task priority metrics
    CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);
    result.precedence_lower_bound = cp_res.valid ? cp_res.project_duration : 0.0;

    bool all_integer_durations = true;
    for (const auto& t : workflow.tasks) {
        if (std::abs(t.duration - std::round(t.duration)) > 1e-6) {
            all_integer_durations = false;
            break;
        }
    }

    double total_work = 0.0;
    double total_llm_work = 0.0;
    for (const auto& t : workflow.tasks) {
        total_work += t.duration;
        if (t.uses_llm) total_llm_work += t.duration;
    }
    result.workload_lower_bound = all_integer_durations ? std::ceil(total_work / num_workers - 1e-9) : (total_work / num_workers);

    if (workflow.k_llm_slots.has_value() && workflow.k_llm_slots.value() > 0) {
        result.llm_lower_bound = all_integer_durations ? std::ceil(total_llm_work / workflow.k_llm_slots.value() - 1e-9) : (total_llm_work / workflow.k_llm_slots.value());
    } else {
        result.llm_lower_bound = 0.0;
    }
    result.lower_bound = std::max({result.precedence_lower_bound, result.workload_lower_bound, result.llm_lower_bound});

    std::unordered_map<std::string, double> bottom_levels;
    if (cp_res.valid) {
        bottom_levels = CriticalPathAnalyzer::compute_bottom_levels(dag, cp_res.topological_order);
    } else {
        for (const auto& t : workflow.tasks) {
            bottom_levels[t.task_id] = t.duration;
        }
    }

    std::unordered_map<std::string, int> topo_idx;
    if (cp_res.valid) {
        for (size_t i = 0; i < cp_res.topological_order.size(); ++i) {
            topo_idx[cp_res.topological_order[i]] = static_cast<int>(i);
        }
    }

    std::unordered_map<std::string, int> input_order_map;
    for (size_t i = 0; i < workflow.tasks.size(); ++i) {
        input_order_map[workflow.tasks[i].task_id] = static_cast<int>(i);
    }

    std::unordered_set<std::string> critical_set(cp_res.critical_tasks.begin(), cp_res.critical_tasks.end());

    // 2. Track scheduled tasks and their finish times
    std::unordered_set<std::string> scheduled_ids;
    std::unordered_map<std::string, double> finish_times;
    std::vector<IntervalRecord> scheduled_intervals;

    // Helper to build candidate priority struct
    auto make_candidate = [&](const std::string& tid) {
        SerialCandidate sc;
        sc.task_id = tid;
        sc.policy = policy;
        sc.duration = dag.get_task(tid).duration;
        sc.bottom_level = bottom_levels.count(tid) ? bottom_levels[tid] : sc.duration;
        sc.slack = (cp_res.valid && cp_res.task_metrics.count(tid)) ? cp_res.task_metrics[tid].slack : 0.0;
        sc.latest_finish = (cp_res.valid && cp_res.task_metrics.count(tid)) ? cp_res.task_metrics[tid].LF : 0.0;
        sc.topo_index = topo_idx.count(tid) ? topo_idx[tid] : 0;
        sc.input_order = input_order_map.count(tid) ? input_order_map[tid] : 0;
        return sc;
    };

    // 3. Repeat n times: schedule one eligible task per iteration
    for (size_t iter = 0; iter < tasks_count; ++iter) {
        // Collect eligible tasks whose predecessors are all scheduled
        std::vector<std::string> eligible;
        for (const auto& node : dag.get_nodes()) {
            if (scheduled_ids.find(node) != scheduled_ids.end()) continue;
            bool all_preds_scheduled = true;
            for (const auto& p : dag.get_predecessors(node)) {
                if (scheduled_ids.find(p) == scheduled_ids.end()) {
                    all_preds_scheduled = false;
                    break;
                }
            }
            if (all_preds_scheduled) {
                eligible.push_back(node);
            }
        }

        if (eligible.empty()) {
            // Cycle or deadlock prevented finding an eligible task
            result.status = "DEADLOCK_DETECTED";
            result.error = "Serial SGS deadlock: no eligible task found.";
            return result;
        }

        // Select the single highest-priority eligible candidate
        std::string best_id = eligible[0];
        SerialCandidate best_cand = make_candidate(best_id);
        for (size_t i = 1; i < eligible.size(); ++i) {
            SerialCandidate cand = make_candidate(eligible[i]);
            if (SerialCandidate::is_higher_priority(cand, best_cand)) {
                best_cand = cand;
                best_id = eligible[i];
            }
        }

        const auto& task = dag.get_task(best_id);
        double dur = task.duration;
        bool uses_llm = task.uses_llm;

        // Earliest precedence finish time
        double t_min = 0.0;
        for (const auto& p : dag.get_predecessors(best_id)) {
            t_min = std::max(t_min, finish_times[p]);
        }

        // Collect all candidate start times >= t_min: t_min and completions of scheduled tasks
        std::vector<double> candidate_times;
        candidate_times.push_back(t_min);
        for (const auto& rec : scheduled_intervals) {
            if (rec.finish_time >= t_min - 1e-9) {
                candidate_times.push_back(rec.finish_time);
            }
        }
        std::sort(candidate_times.begin(), candidate_times.end());
        // Remove duplicates within 1e-9 tolerance
        std::vector<double> unique_times;
        for (double ct : candidate_times) {
            if (unique_times.empty() || std::abs(ct - unique_times.back()) > 1e-9) {
                unique_times.push_back(ct);
            }
        }

        // Find the earliest candidate start time t where [t, t+dur) is resource-feasible
        double chosen_start = -1.0;
        for (double t : unique_times) {
            double start_interval = t;
            double end_interval = t + dur;

            // Collect event points inside [start_interval, end_interval) to evaluate resource usage
            std::vector<double> sample_points;
            sample_points.push_back(start_interval);
            for (const auto& rec : scheduled_intervals) {
                if (rec.start_time >= start_interval - 1e-9 && rec.start_time < end_interval - 1e-9) {
                    sample_points.push_back(rec.start_time);
                }
                if (rec.finish_time > start_interval + 1e-9 && rec.finish_time < end_interval - 1e-9) {
                    sample_points.push_back(rec.finish_time);
                }
            }
            std::sort(sample_points.begin(), sample_points.end());

            bool feasible = true;
            for (double tau : sample_points) {
                // Sample at tau + 1e-6 (strictly inside the slice [tau, next_event))
                double t_eval = tau + 1e-6;
                int running_tasks = 0;
                int running_llm = 0;

                for (const auto& rec : scheduled_intervals) {
                    if (rec.start_time <= t_eval && t_eval < rec.finish_time) {
                        running_tasks++;
                        if (rec.uses_llm) running_llm++;
                    }
                }

                // Check worker capacity
                if (running_tasks + 1 > num_workers) {
                    feasible = false;
                    break;
                }

                // Check LLM slot capacity if applicable
                if (uses_llm && workflow.k_llm_slots.has_value()) {
                    if (running_llm + 1 > workflow.k_llm_slots.value()) {
                        feasible = false;
                        break;
                    }
                }
            }

            if (feasible) {
                chosen_start = t;
                break;
            }
        }

        if (chosen_start < 0.0) {
            // Fallback (theoretically unreachable as candidate_times includes all completion points)
            chosen_start = t_min;
        }

        double chosen_finish = chosen_start + dur;
        scheduled_ids.insert(best_id);
        finish_times[best_id] = chosen_finish;

        IntervalRecord ir;
        ir.task_id = best_id;
        ir.start_time = chosen_start;
        ir.finish_time = chosen_finish;
        ir.duration = dur;
        ir.uses_llm = uses_llm;
        scheduled_intervals.push_back(ir);
    }

    // 4. Assign worker IDs: sort tasks by start_time ascending (tie-break task_id)
    // and give each task the lowest-numbered free worker (Interval Graph Coloring First-Fit)
    std::sort(scheduled_intervals.begin(), scheduled_intervals.end(), [](const IntervalRecord& a, const IntervalRecord& b) {
        if (std::abs(a.start_time - b.start_time) > 1e-9) {
            return a.start_time < b.start_time;
        }
        return a.task_id < b.task_id;
    });

    std::vector<double> worker_available(num_workers + 1, 0.0);
    std::vector<ScheduledTask> scheduled_tasks;
    std::vector<std::string> execution_order;
    std::unordered_map<int, double> worker_busy;
    for (int w = 1; w <= num_workers; ++w) {
        worker_busy[w] = 0.0;
    }

    int seq = 0;
    for (const auto& rec : scheduled_intervals) {
        int assigned_worker = 1;
        for (int w = 1; w <= num_workers; ++w) {
            if (worker_available[w] <= rec.start_time + 1e-9) {
                assigned_worker = w;
                break;
            }
        }
        worker_available[assigned_worker] = rec.finish_time;
        worker_busy[assigned_worker] += rec.duration;

        ScheduledTask st;
        st.task_id = rec.task_id;
        st.name = dag.get_task(rec.task_id).name;
        st.worker_index = assigned_worker;
        st.worker_id = "W" + std::to_string(assigned_worker);
        st.start_time = rec.start_time;
        st.finish_time = rec.finish_time;
        st.duration = rec.duration;
        st.execution_order = ++seq;
        st.is_critical = (critical_set.find(rec.task_id) != critical_set.end());
        st.uses_llm = rec.uses_llm;

        scheduled_tasks.push_back(st);
        execution_order.push_back(rec.task_id);
    }

    auto end_time_clock = std::chrono::high_resolution_clock::now();
    result.runtime_us = std::chrono::duration_cast<std::chrono::microseconds>(end_time_clock - start_time_clock).count();
    result.states_explored = static_cast<long long>(scheduled_tasks.size());
    result.tasks = scheduled_tasks;
    result.execution_order = execution_order;

    double makespan = 0.0;
    for (const auto& st : scheduled_tasks) {
        if (st.finish_time > makespan) {
            makespan = st.finish_time;
        }
    }
    result.makespan = makespan;

    // Metrics
    double total_capacity = num_workers * makespan;
    double total_busy = 0.0;
    for (int w = 1; w <= num_workers; ++w) {
        std::string wid = "W" + std::to_string(w);
        WorkerMetric wm;
        wm.worker_id = wid;
        wm.busy_time = worker_busy[w];
        wm.idle_time = std::max(0.0, makespan - worker_busy[w]);
        wm.utilization = makespan > 1e-9 ? (worker_busy[w] / makespan) : 0.0;
        result.per_worker_metrics[wid] = wm;
        total_busy += worker_busy[w];
    }
    result.total_busy_time = total_busy;
    result.total_idle_time = std::max(0.0, total_capacity - total_busy);
    result.worker_utilization = total_capacity > 1e-9 ? (total_busy / total_capacity) : 0.0;

    // Optimality check against lower bound
    if (std::abs(makespan - result.lower_bound) < 1e-9) {
        result.optimality_proven = true;
        result.status = "OPTIMAL";
    } else {
        result.optimality_proven = false;
        result.status = "HEURISTIC";
    }

    return result;
}

