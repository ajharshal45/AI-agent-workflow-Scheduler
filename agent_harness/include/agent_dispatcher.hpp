#ifndef AGENT_DISPATCHER_HPP
#define AGENT_DISPATCHER_HPP

#include "agent_types.hpp"
#include "llm_client.hpp"
#include "dag.hpp"
#include "schedule_types.hpp"

#include <vector>
#include <unordered_map>
#include <string>
#include <memory>
#include <mutex>
#include <condition_variable>

namespace AgentHarness {

// Dispatches scheduled agent tasks to live workers following the optimal C++ timetable
class AgentDispatcher {
public:
    explicit AgentDispatcher(std::shared_ptr<ILlmClient> client);

    // Executes the scheduled workflow live with real-time multi-threaded concurrency
    LiveRunMetrics execute_live(
        const Workflow& workflow,
        const ScheduleResult& planned_schedule,
        const std::unordered_map<std::string, AgentTaskSpec>& task_specs,
        StreamCallback live_stream_cb = nullptr
    );

    // Exports the execution results and metrics to a structured JSON file
    static void export_trace_to_json(
        const LiveRunMetrics& metrics,
        const std::string& filepath
    );

private:
    std::shared_ptr<ILlmClient> client_;
    std::mutex stdout_mtx_;
};

} // namespace AgentHarness

#endif // AGENT_DISPATCHER_HPP
