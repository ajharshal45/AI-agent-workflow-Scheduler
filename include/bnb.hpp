#ifndef BNB_HPP
#define BNB_HPP

#include "dag.hpp"
#include "schedule_types.hpp"

// Branch and Bound exact scheduler with lower-bound pruning
class BranchAndBoundScheduler {
public:
    static ScheduleResult schedule(
        const Workflow& workflow,
        long long max_states = 300000,
        double time_limit_sec = 5.0,
        const DAG* prebuilt_dag = nullptr,
        bool enable_llm_bound = true,
        bool use_old_warm_start = false,
        bool use_weak_warm_start = false
    );
};

#endif // BNB_HPP
