#ifndef SCHEDULE_TYPES_HPP
#define SCHEDULE_TYPES_HPP

#include <string>
#include <vector>
#include <unordered_map>

// Assignment of a task to a worker with start and finish times
struct ScheduledTask {
    std::string task_id;
    std::string name;
    std::string worker_id; // "W1", "W2", ...
    int worker_index = 1;  // 1-based worker index
    double start_time = 0.0;
    double finish_time = 0.0;
    double duration = 0.0;
    int execution_order = 0;
    bool is_critical = false;
    bool uses_llm = false; // Carries LLM flag for Gantt rendering and verification
};

// Summary metrics per worker
struct WorkerMetric {
    std::string worker_id;
    double busy_time = 0.0;
    double idle_time = 0.0;
    double utilization = 0.0; // busy_time / makespan
    int tasks_executed = 0;
};

// Overall result of running any scheduling algorithm
struct ScheduleResult {
    std::string workflow_id;
    std::string algorithm;       // e.g. "Greedy List Scheduler", "Exact Backtracking", "Branch and Bound"
    std::string priority_policy; // e.g. "CRITICAL_PATH", "LPT", "SPT", "FIFO", "LIST"
    int number_of_workers = 1;

    double makespan = 0.0;
    double precedence_lower_bound = 0.0;
    double workload_lower_bound = 0.0;
    double llm_lower_bound = 0.0;
    double token_lower_bound = 0.0; // Admissible sliding-window token lower bound
    double lower_bound = 0.0; // max(precedence, workload, llm, token)

    double worker_utilization = 0.0; // overall utilization [0..1]
    double total_busy_time = 0.0;
    double total_idle_time = 0.0;
    std::unordered_map<std::string, WorkerMetric> per_worker_metrics;

    std::vector<ScheduledTask> tasks;
    std::vector<std::string> execution_order;

    long long states_explored = 0;
    long long states_pruned = 0;
    bool optimality_proven = false;
    std::string status; // "OPTIMAL", "HEURISTIC", "DEADLOCK_DETECTED", "SEARCH_LIMIT_REACHED", "TIME_LIMIT_REACHED"
    long long runtime_us = 0; // Runtime in microseconds
    std::string error;
};

#endif // SCHEDULE_TYPES_HPP
