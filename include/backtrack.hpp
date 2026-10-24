#ifndef BACKTRACK_HPP
#define BACKTRACK_HPP

#include "dag.hpp"
#include "schedule_types.hpp"

// Exact Backtracking Scheduler without pruning
class BacktrackScheduler {
public:
    static ScheduleResult schedule(
        const Workflow& workflow,
        long long max_states = 50000,
        double time_limit_sec = 5.0,
        const DAG* prebuilt_dag = nullptr
    );
};

#endif // BACKTRACK_HPP
