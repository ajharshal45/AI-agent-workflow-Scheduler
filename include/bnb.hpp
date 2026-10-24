#ifndef BNB_HPP
#define BNB_HPP

#include "dag.hpp"
#include "schedule_types.hpp"

// Branch and Bound exact scheduler with lower-bound pruning
class BranchAndBoundScheduler {
public:
    static ScheduleResult schedule(
        const Workflow& workflow,
        long long max_states = 50000,
        double time_limit_sec = 5.0,
        const DAG* prebuilt_dag = nullptr
    );
};

#endif // BNB_HPP
