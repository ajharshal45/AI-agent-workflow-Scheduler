#include "../include/agent_dispatcher.hpp"
#include "json.hpp"

#include <iostream>
#include <iomanip>
#include <fstream>
#include <thread>
#include <atomic>
#include <algorithm>

using json = nlohmann::json;

namespace AgentHarness {

AgentDispatcher::AgentDispatcher(std::shared_ptr<ILlmClient> client)
    : client_(std::move(client)) {}

LiveRunMetrics AgentDispatcher::execute_live(
    const Workflow& workflow,
    const ScheduleResult& planned_schedule,
    const std::unordered_map<std::string, AgentTaskSpec>& task_specs,
    StreamCallback live_stream_cb
) {
    auto wall_start = std::chrono::steady_clock::now();

    LiveRunMetrics metrics;
    metrics.workflow_id = workflow.workflow_id;
    metrics.worker_count = workflow.number_of_workers;
    metrics.provider_name = client_->get_provider_name();
    metrics.planned_makespan_sec = planned_schedule.makespan;

    // Map scheduled tasks by task_id
    std::unordered_map<std::string, ScheduledTask> plan_map;
    for (const auto& st : planned_schedule.tasks) {
        plan_map[st.task_id] = st;
    }

    // Thread synchronization state
    std::mutex cv_mtx;
    std::condition_variable cv;
    std::unordered_map<std::string, std::string> task_outputs;
    std::unordered_map<std::string, bool> task_completed;
    for (const auto& t : workflow.tasks) {
        task_completed[t.task_id] = false;
    }

    std::vector<AgentExecutionResult> results;
    std::mutex results_mtx;

    // Worker queues: list of tasks assigned to worker w in planned execution order
    int num_workers = workflow.number_of_workers;
    std::vector<std::vector<std::string>> worker_task_lists(num_workers + 1);

    // Sort tasks assigned to each worker by planned start time
    std::vector<ScheduledTask> sorted_plan = planned_schedule.tasks;
    std::sort(sorted_plan.begin(), sorted_plan.end(), [](const ScheduledTask& a, const ScheduledTask& b) {
        return a.start_time < b.start_time;
    });

    for (const auto& st : sorted_plan) {
        int w = st.worker_index;
        if (w >= 1 && w <= num_workers) {
            worker_task_lists[w].push_back(st.task_id);
        }
    }

    {
        std::lock_guard<std::mutex> lk(stdout_mtx_);
        std::cout << "\n===================================================================\n";
        std::cout << "      AUTONOMOUS MULTI-AGENT EXECUTION HARNESS (LIVE RUN)\n";
        std::cout << "===================================================================\n";
        std::cout << "Workflow ID:      " << workflow.workflow_id << " (" << workflow.tasks.size() << " agent tasks)\n";
        std::cout << "Execution Engine: Native C++17 Multi-Threaded Dispatcher\n";
        std::cout << "Worker Threads:   " << num_workers << " parallel workers\n";
        std::cout << "LLM Provider:     " << client_->get_provider_name() << "\n";
        std::cout << "Planned Makespan: " << planned_schedule.makespan << "s (Optimality Proven: " 
                  << (planned_schedule.optimality_proven ? "YES" : "NO") << ")\n";
        std::cout << "===================================================================\n\n";
    }

    // Launch W parallel worker threads
    std::vector<std::thread> worker_threads;
    worker_threads.reserve(num_workers);

    for (int w = 1; w <= num_workers; ++w) {
        worker_threads.emplace_back([&, w]() {
            for (const std::string& tid : worker_task_lists[w]) {
                const auto& task_node = workflow.tasks;
                auto it_task = std::find_if(task_node.begin(), task_node.end(), [&](const Task& t) {
                    return t.task_id == tid;
                });
                if (it_task == task_node.end()) continue;

                // Wait until all topological predecessors have finished
                {
                    std::unique_lock<std::mutex> lock(cv_mtx);
                    cv.wait(lock, [&]() {
                        for (const auto& dep : it_task->dependencies) {
                            if (!task_completed[dep]) return false;
                        }
                        return true;
                    });
                }

                // Prepare input context from predecessors
                std::unordered_map<std::string, std::string> pred_ctx;
                {
                    std::lock_guard<std::mutex> lock(cv_mtx);
                    for (const auto& dep : it_task->dependencies) {
                        pred_ctx[dep] = task_outputs[dep];
                    }
                }

                AgentTaskSpec spec;
                auto it_spec = task_specs.find(tid);
                if (it_spec != task_specs.end()) {
                    spec = it_spec->second;
                } else {
                    spec.task_id = tid;
                    spec.role_name = it_task->name;
                    spec.task_prompt = "Execute objective for " + it_task->name;
                }
                spec.worker_id = w;
                spec.planned_duration = it_task->duration;

                ScheduledTask plan_info = plan_map[tid];

                double act_start_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_start).count();

                {
                    std::lock_guard<std::mutex> lk(stdout_mtx_);
                    std::cout << "[T+" << std::fixed << std::setprecision(2) << act_start_sec << "s] "
                              << "Worker W" << w << " >>> STARTING: [" << tid << "] " << spec.role_name << "\n" << std::flush;
                }

                // Execute task via LLM client
                AgentExecutionResult task_res = client_->execute_task(spec, pred_ctx, live_stream_cb);
                double act_finish_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_start).count();

                task_res.planned_start_sec = plan_info.start_time;
                task_res.planned_finish_sec = plan_info.finish_time;
                task_res.actual_start_sec = act_start_sec;
                task_res.actual_finish_sec = act_finish_sec;

                // Store artifact and signal waiting dependent tasks
                {
                    std::lock_guard<std::mutex> lock(cv_mtx);
                    task_outputs[tid] = task_res.generated_output;
                    task_completed[tid] = true;
                }
                cv.notify_all();

                {
                    std::lock_guard<std::mutex> lk(stdout_mtx_);
                    std::cout << "[T+" << std::fixed << std::setprecision(2) << act_finish_sec << "s] "
                              << "Worker W" << w << " <<< COMPLETED: [" << tid << "] " << spec.role_name
                              << " (Duration: " << task_res.actual_duration_sec << "s, Tokens: " 
                              << task_res.total_tokens << ")\n" << std::flush;
                }

                {
                    std::lock_guard<std::mutex> lk(results_mtx);
                    results.push_back(task_res);
                }
            }
        });
    }

    // Join all worker threads
    for (auto& th : worker_threads) {
        if (th.joinable()) th.join();
    }

    auto wall_finish = std::chrono::steady_clock::now();
    metrics.actual_makespan_sec = std::chrono::duration<double>(wall_finish - wall_start).count();
    metrics.task_results = results;

    // Calculate cumulative metrics
    double serial_work_time = 0.0;
    uint32_t total_tokens = 0;
    for (const auto& tr : results) {
        serial_work_time += tr.actual_duration_sec;
        total_tokens += tr.total_tokens;
    }
    metrics.total_tokens_consumed = total_tokens;
    metrics.speedup_vs_serial = metrics.actual_makespan_sec > 0.001 ? (serial_work_time / metrics.actual_makespan_sec) : 1.0;

    {
        std::lock_guard<std::mutex> lk(stdout_mtx_);
        std::cout << "\n===================================================================\n";
        std::cout << "                 LIVE EXECUTION RUN COMPLETED\n";
        std::cout << "===================================================================\n";
        std::cout << "Total Live Makespan:     " << std::fixed << std::setprecision(2) << metrics.actual_makespan_sec << "s\n";
        std::cout << "Planned Makespan (C++):  " << metrics.planned_makespan_sec << "s\n";
        std::cout << "Serial Equivalent Time:  " << serial_work_time << "s\n";
        std::cout << "Observed Speedup:        " << std::setprecision(2) << metrics.speedup_vs_serial << "x (Parallel Worker Gain)\n";
        std::cout << "Total Tokens Consumed:   " << total_tokens << " tokens\n";
        std::cout << "===================================================================\n\n";
    }

    return metrics;
}

void AgentDispatcher::export_trace_to_json(
    const LiveRunMetrics& metrics,
    const std::string& filepath
) {
    json j;
    j["workflow_id"] = metrics.workflow_id;
    j["worker_count"] = metrics.worker_count;
    j["provider_name"] = metrics.provider_name;
    j["planned_makespan_sec"] = metrics.planned_makespan_sec;
    j["actual_makespan_sec"] = metrics.actual_makespan_sec;
    j["speedup_vs_serial"] = metrics.speedup_vs_serial;
    j["total_tokens_consumed"] = metrics.total_tokens_consumed;

    json task_arr = json::array();
    for (const auto& tr : metrics.task_results) {
        json tj;
        tj["task_id"] = tr.task_id;
        tj["role_name"] = tr.role_name;
        tj["worker_id"] = tr.worker_id;
        tj["planned_start_sec"] = tr.planned_start_sec;
        tj["planned_finish_sec"] = tr.planned_finish_sec;
        tj["actual_start_sec"] = tr.actual_start_sec;
        tj["actual_finish_sec"] = tr.actual_finish_sec;
        tj["actual_duration_sec"] = tr.actual_duration_sec;
        tj["total_tokens"] = tr.total_tokens;
        tj["generated_output"] = tr.generated_output;
        task_arr.push_back(tj);
    }
    j["tasks"] = task_arr;

    std::ofstream ofs(filepath);
    if (ofs.is_open()) {
        ofs << j.dump(2);
    }
}

} // namespace AgentHarness
