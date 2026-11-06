#ifndef SCHEDULE_CHECKER_HPP
#define SCHEDULE_CHECKER_HPP

#include "dag.hpp"
#include "schedule_types.hpp"
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cmath>

// Schedule validity checker verifying all physical, precedence, and LLM resource constraints
class ScheduleChecker {
public:
    static bool verify(
        const DAG& dag,
        int num_workers,
        const ScheduleResult& sched,
        std::string& error_msg,
        std::optional<int> k_llm_slots = std::nullopt
    ) {
        if (sched.status == "DEADLOCK_DETECTED" || !sched.error.empty()) {
            return false;
        }

        const auto& nodes = dag.get_nodes();
        if (nodes.empty()) {
            return true;
        }

        // 1. Check all tasks scheduled exactly once
        if (sched.tasks.size() != nodes.size()) {
            error_msg = "Task count mismatch: DAG has " + std::to_string(nodes.size()) +
                        " tasks, but schedule contains " + std::to_string(sched.tasks.size());
            return false;
        }

        std::unordered_set<std::string> seen_tasks;
        std::unordered_map<std::string, const ScheduledTask*> task_lookup;

        for (const auto& st : sched.tasks) {
            if (seen_tasks.find(st.task_id) != seen_tasks.end()) {
                error_msg = "Task " + st.task_id + " is scheduled more than once!";
                return false;
            }
            if (!dag.has_task(st.task_id)) {
                error_msg = "Task " + st.task_id + " does not exist in the DAG!";
                return false;
            }
            seen_tasks.insert(st.task_id);
            task_lookup[st.task_id] = &st;

            // Check duration consistency
            double expected_dur = dag.get_task(st.task_id).duration;
            if (std::abs((st.finish_time - st.start_time) - expected_dur) > 1e-9) {
                error_msg = "Task " + st.task_id + " duration mismatch: finish - start = " +
                            std::to_string(st.finish_time - st.start_time) + " vs expected " +
                            std::to_string(expected_dur);
                return false;
            }

            // Check worker index bounds
            if (st.worker_index < 1 || st.worker_index > num_workers) {
                error_msg = "Task " + st.task_id + " has invalid worker index " +
                            std::to_string(st.worker_index) + " (valid: 1.." + std::to_string(num_workers) + ")";
                return false;
            }
        }

        for (const auto& node : nodes) {
            if (seen_tasks.find(node) == seen_tasks.end()) {
                error_msg = "Task " + node + " was not scheduled!";
                return false;
            }
        }

        // 2. Precedence constraint: no task starts before its predecessors finish
        for (const auto& node : nodes) {
            const auto& st = *task_lookup[node];
            for (const auto& pred_id : dag.get_predecessors(node)) {
                const auto& pred_st = *task_lookup[pred_id];
                if (st.start_time < pred_st.finish_time - 1e-9) {
                    error_msg = "Precedence violation: task " + node + " starts at " +
                                std::to_string(st.start_time) + " before predecessor " +
                                pred_id + " finishes at " + std::to_string(pred_st.finish_time);
                    return false;
                }
            }
        }

        // 3. Worker non-overlapping constraint: no two tasks overlap on the same worker
        std::unordered_map<int, std::vector<const ScheduledTask*>> worker_tasks;
        for (const auto& st : sched.tasks) {
            worker_tasks[st.worker_index].push_back(&st);
        }

        for (auto& pair : worker_tasks) {
            auto& list = pair.second;
            std::sort(list.begin(), list.end(), [](const ScheduledTask* a, const ScheduledTask* b) {
                if (std::abs(a->start_time - b->start_time) > 1e-9) {
                    return a->start_time < b->start_time;
                }
                return a->finish_time < b->finish_time;
            });

            for (size_t i = 0; i + 1 < list.size(); ++i) {
                if (list[i]->finish_time > list[i + 1]->start_time + 1e-9) {
                    error_msg = "Worker overlap violation on worker " + std::to_string(pair.first) +
                                ": task " + list[i]->task_id + " [finish=" + std::to_string(list[i]->finish_time) +
                                "] overlaps with task " + list[i + 1]->task_id +
                                " [start=" + std::to_string(list[i + 1]->start_time) + "]";
                    return false;
                }
            }
        }

        // 4. LLM Slot Constraint: At no point in time may more than K LLM tasks run simultaneously
        if (k_llm_slots.has_value()) {
            int k_max = k_llm_slots.value();
            std::vector<double> time_points;
            for (const auto& st : sched.tasks) {
                const auto& t = dag.get_task(st.task_id);
                if (t.uses_llm) {
                    time_points.push_back(st.start_time);
                    time_points.push_back(st.finish_time);
                }
            }
            std::sort(time_points.begin(), time_points.end());

            for (size_t i = 0; i < time_points.size(); ++i) {
                double t_eval = time_points[i] + 1e-6; // Sample slightly inside the interval
                int active_llm = 0;
                for (const auto& st : sched.tasks) {
                    const auto& t = dag.get_task(st.task_id);
                    if (t.uses_llm) {
                        if (st.start_time <= t_eval && t_eval < st.finish_time) {
                            active_llm++;
                        }
                    }
                }
                if (active_llm > k_max) {
                    error_msg = "LLM slot limit exceeded: at time ~" + std::to_string(time_points[i]) +
                                ", " + std::to_string(active_llm) +
                                " LLM tasks running simultaneously (limit K = " +
                                std::to_string(k_max) + ").";
                    return false;
                }
            }
        }

        // 5. Makespan check
        double max_finish = 0.0;
        for (const auto& st : sched.tasks) {
            if (st.finish_time > max_finish) {
                max_finish = st.finish_time;
            }
        }
        if (std::abs(max_finish - sched.makespan) > 1e-9) {
            error_msg = "Reported makespan " + std::to_string(sched.makespan) +
                        " does not match max task finish time " + std::to_string(max_finish);
            return false;
        }

        return true;
    }
};

#endif // SCHEDULE_CHECKER_HPP
