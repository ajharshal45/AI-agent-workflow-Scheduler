#include "greedy.hpp"
#include "critical_path.hpp"
#include "schedule_checker.hpp"
#include <queue>
#include <chrono>
#include <cmath>
#include <algorithm>

PriorityPolicy GreedyScheduler::parse_policy(const std::string& policy_str) {
    std::string s = policy_str;
    std::transform(s.begin(), s.end(), s.begin(), ::toupper);
    if (s == "LPT") return PriorityPolicy::LPT;
    if (s == "SPT") return PriorityPolicy::SPT;
    if (s == "FIFO") return PriorityPolicy::FIFO;
    if (s == "LIST") return PriorityPolicy::LIST;
    if (s == "LFT") return PriorityPolicy::LFT;
    if (s == "MINSLK") return PriorityPolicy::MINSLK;
    return PriorityPolicy::CRITICAL_PATH;
}

std::string GreedyScheduler::policy_to_string(PriorityPolicy policy) {
    switch (policy) {
        case PriorityPolicy::LPT: return "LPT";
        case PriorityPolicy::SPT: return "SPT";
        case PriorityPolicy::FIFO: return "FIFO";
        case PriorityPolicy::LIST: return "LIST";
        case PriorityPolicy::LFT: return "LFT";
        case PriorityPolicy::MINSLK: return "MINSLK";
        case PriorityPolicy::CRITICAL_PATH:
        default: return "CRITICAL_PATH";
    }
}

namespace {
    struct ReadyTaskItem {
        std::string task_id;
        double bottom_level = 0.0;
        double slack = 0.0;
        double duration = 0.0;
        double latest_finish = 0.0;
        int topo_index = 0;
        int input_order = 0;
        PriorityPolicy policy = PriorityPolicy::CRITICAL_PATH;

        // Strict weak ordering for std::priority_queue (max-heap).
        // Returns true if 'a' has LOWER priority than 'b' (so 'b' is popped first).
        bool operator<(const ReadyTaskItem& other) const {
            if (policy == PriorityPolicy::CRITICAL_PATH) {
                // 1. Highest bottom_level first
                if (std::abs(bottom_level - other.bottom_level) > 1e-9) {
                    return bottom_level < other.bottom_level;
                }
                // 2. Lowest slack first
                if (std::abs(slack - other.slack) > 1e-9) {
                    return slack > other.slack;
                }
                // 3. Lowest task_id first (lexicographical)
                return task_id > other.task_id;
            } else if (policy == PriorityPolicy::LPT) {
                // 1. Highest duration first
                if (std::abs(duration - other.duration) > 1e-9) {
                    return duration < other.duration;
                }
                return task_id > other.task_id;
            } else if (policy == PriorityPolicy::SPT) {
                // 1. Lowest duration first
                if (std::abs(duration - other.duration) > 1e-9) {
                    return duration > other.duration;
                }
                return task_id > other.task_id;
            } else if (policy == PriorityPolicy::FIFO) {
                // 1. Lowest topo_index first
                if (topo_index != other.topo_index) {
                    return topo_index > other.topo_index;
                }
                return task_id > other.task_id;
            } else if (policy == PriorityPolicy::LIST) {
                // 1. Lowest input_order first
                if (input_order != other.input_order) {
                    return input_order > other.input_order;
                }
                return task_id > other.task_id;
            } else if (policy == PriorityPolicy::LFT) {
                // 1. Lowest latest finish time first
                if (std::abs(latest_finish - other.latest_finish) > 1e-9) {
                    return latest_finish > other.latest_finish;
                }
                // 2. Tie-break lower slack first
                if (std::abs(slack - other.slack) > 1e-9) {
                    return slack > other.slack;
                }
                // 3. Deterministic tie-break task_id ascending
                return task_id > other.task_id;
            } else if (policy == PriorityPolicy::MINSLK) {
                // 1. Lowest slack first
                if (std::abs(slack - other.slack) > 1e-9) {
                    return slack > other.slack;
                }
                // 2. Tie-break lower latest finish time first
                if (std::abs(latest_finish - other.latest_finish) > 1e-9) {
                    return latest_finish > other.latest_finish;
                }
                // 3. Deterministic tie-break task_id ascending
                return task_id > other.task_id;
            }
            return task_id > other.task_id;
        }
    };

    struct EventItem {
        double finish_time = 0.0;
        int worker_idx = 0;
        std::string task_id;
        bool uses_llm = false;

        // Min-heap for event queue (earliest event finishes first)
        bool operator>(const EventItem& other) const {
            if (std::abs(finish_time - other.finish_time) > 1e-9) {
                return finish_time > other.finish_time;
            }
            if (worker_idx != other.worker_idx) {
                return worker_idx > other.worker_idx;
            }
            return task_id > other.task_id;
        }
    };
}

ScheduleResult GreedyScheduler::schedule(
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
    result.algorithm = "Greedy List Scheduler";
    result.priority_policy = policy_to_string(policy);
    result.number_of_workers = num_workers;

    if (tasks_count == 0) {
        result.status = "OPTIMAL";
        result.optimality_proven = true;
        return result;
    }

    // 1. CPM analysis for lower bounds and priorities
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

    // 2. Idle workers in a min-heap
    std::priority_queue<int, std::vector<int>, std::greater<int>> idle_workers;
    for (int w = 1; w <= num_workers; ++w) {
        idle_workers.push(w);
    }

    // 3. Track remaining dependencies per task
    std::unordered_map<std::string, int> remaining_predecessors;
    for (const auto& node : dag.get_nodes()) {
        remaining_predecessors[node] = static_cast<int>(dag.get_predecessors(node).size());
    }

    // Helper to build ReadyTaskItem
    auto make_ready_item = [&](const std::string& tid) {
        ReadyTaskItem item;
        item.task_id = tid;
        item.policy = policy;
        item.duration = dag.get_task(tid).duration;
        item.bottom_level = bottom_levels.count(tid) ? bottom_levels[tid] : item.duration;
        item.slack = (cp_res.valid && cp_res.task_metrics.count(tid)) ? cp_res.task_metrics[tid].slack : 0.0;
        item.latest_finish = (cp_res.valid && cp_res.task_metrics.count(tid)) ? cp_res.task_metrics[tid].LF : 0.0;
        item.topo_index = topo_idx.count(tid) ? topo_idx[tid] : 0;
        item.input_order = input_order_map.count(tid) ? input_order_map[tid] : 0;
        return item;
    };

    // 4. Priority Queue for Ready Tasks
    std::priority_queue<ReadyTaskItem> ready_queue;
    for (const auto& pair : remaining_predecessors) {
        if (pair.second == 0) {
            ready_queue.push(make_ready_item(pair.first));
        }
    }

    // 5. Event Queue for Running Tasks: min-heap
    std::priority_queue<EventItem, std::vector<EventItem>, std::greater<EventItem>> event_queue;

    double current_time = 0.0;
    std::vector<ScheduledTask> scheduled_tasks;
    std::vector<std::string> execution_order;
    std::unordered_map<int, double> worker_busy;
    for (int w = 1; w <= num_workers; ++w) {
        worker_busy[w] = 0.0;
    }
    int seq = 0;
    int running_llm_tasks = 0;

    // 6. Simulation Loop
    while (!ready_queue.empty() || !event_queue.empty()) {
        // A. Assign ready tasks to idle workers while both exist
        std::vector<ReadyTaskItem> skipped;
        while (!idle_workers.empty() && !ready_queue.empty()) {
            ReadyTaskItem top_ready = ready_queue.top();
            ready_queue.pop();

            const auto& task = dag.get_task(top_ready.task_id);
            bool can_start = true;
            if (task.uses_llm && workflow.k_llm_slots.has_value()) {
                if (running_llm_tasks >= workflow.k_llm_slots.value()) {
                    can_start = false;
                }
            }

            if (can_start) {
                int worker_idx = idle_workers.top();
                idle_workers.pop();

                if (task.uses_llm && workflow.k_llm_slots.has_value()) {
                    running_llm_tasks++;
                }

                double start_t = current_time;
                double finish_t = current_time + task.duration;

                ScheduledTask st;
                st.task_id = top_ready.task_id;
                st.name = task.name;
                st.worker_index = worker_idx;
                st.worker_id = "W" + std::to_string(worker_idx);
                st.start_time = start_t;
                st.finish_time = finish_t;
                st.duration = task.duration;
                st.execution_order = ++seq;
                st.is_critical = (critical_set.find(top_ready.task_id) != critical_set.end());
                st.uses_llm = task.uses_llm;

                scheduled_tasks.push_back(st);
                execution_order.push_back(top_ready.task_id);
                worker_busy[worker_idx] += task.duration;

                EventItem evt;
                evt.finish_time = finish_t;
                evt.worker_idx = worker_idx;
                evt.task_id = top_ready.task_id;
                evt.uses_llm = task.uses_llm;
                event_queue.push(evt);
            } else {
                // If top-priority task is an LLM task and no slot is free, SKIP it and try next ready task
                skipped.push_back(top_ready);
            }
        }

        // Push all skipped tasks back into ready_queue
        for (const auto& item : skipped) {
            ready_queue.push(item);
        }

        // B. Advance simulation clock to next completion event
        if (!event_queue.empty()) {
            double next_event_time = event_queue.top().finish_time;
            current_time = next_event_time;

            // Handle ALL events completing at current_time (simultaneous completions)
            while (!event_queue.empty() && std::abs(event_queue.top().finish_time - current_time) < 1e-9) {
                EventItem evt = event_queue.top();
                event_queue.pop();

                idle_workers.push(evt.worker_idx);
                if (evt.uses_llm && workflow.k_llm_slots.has_value()) {
                    running_llm_tasks--;
                }

                for (const auto& succ : dag.get_successors(evt.task_id)) {
                    remaining_predecessors[succ]--;
                    if (remaining_predecessors[succ] == 0) {
                        ready_queue.push(make_ready_item(succ));
                    }
                }
            }
        }
    }

    auto end_time_clock = std::chrono::high_resolution_clock::now();
    result.runtime_us = std::chrono::duration_cast<std::chrono::microseconds>(end_time_clock - start_time_clock).count();
    result.states_explored = static_cast<long long>(scheduled_tasks.size());

    // 7. Check for deadlock
    if (scheduled_tasks.size() < tasks_count) {
        result.status = "DEADLOCK_DETECTED";
        result.error = "Deadlock detected: could not schedule all tasks due to unmet dependencies or cycle.";
        return result;
    }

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
