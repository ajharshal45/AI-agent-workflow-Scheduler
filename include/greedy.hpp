#ifndef GREEDY_HPP
#define GREEDY_HPP

#include "dag.hpp"
#include "schedule_types.hpp"
#include <string>

enum class PriorityPolicy {
    CRITICAL_PATH, // Longest path to sink (bottom-level) descending, slack ascending
    LPT,           // Longest Processing Time descending
    SPT,           // Shortest Processing Time ascending
    FIFO,          // Topological order ascending
    LIST,          // Input definition order ascending
    LFT,           // Latest Finish Time ascending (from CPM backward pass)
    MINSLK         // Minimum Slack ascending (LS - ES)
};

// Event-driven greedy list scheduler using priority queues
class GreedyScheduler {
public:
    static ScheduleResult schedule(
        const Workflow& workflow,
        PriorityPolicy policy = PriorityPolicy::CRITICAL_PATH,
        const DAG* prebuilt_dag = nullptr
    );

    static PriorityPolicy parse_policy(const std::string& policy_str);
    static std::string policy_to_string(PriorityPolicy policy);
};

#endif // GREEDY_HPP
