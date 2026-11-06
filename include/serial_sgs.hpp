#ifndef SERIAL_SGS_HPP
#define SERIAL_SGS_HPP

#include "dag.hpp"
#include "schedule_types.hpp"
#include "greedy.hpp"
#include <string>

// Serial Schedule Generation Scheme (Serial SGS)
// Activity-incrementing scheduler placing tasks at earliest feasible continuous interval
class SerialSGS {
public:
    static ScheduleResult schedule(
        const Workflow& workflow,
        PriorityPolicy policy = PriorityPolicy::CRITICAL_PATH,
        const DAG* prebuilt_dag = nullptr
    );
};

#endif // SERIAL_SGS_HPP

