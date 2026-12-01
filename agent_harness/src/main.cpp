#include "../include/agent_dispatcher.hpp"
#include "../include/llm_client.hpp"
#include "json_reader.hpp"
#include "greedy.hpp"
#include "bnb.hpp"
#include "json.hpp"
#include "env_loader.hpp"

#include <iostream>
#include <iomanip>
#include <fstream>
#include <string>
#include <memory>

using json = nlohmann::json;
using namespace AgentHarness;

void print_usage(const char* prog) {
    std::cout << "Usage: " << prog << " [options]\n\n"
              << "Options:\n"
              << "  --workflow <file>   Path to workflow JSON (default: agent_harness/sample_workflows/fullstack_ai_team.json)\n"
              << "  --workers <int>     Number of execution workers (overrides workflow, default from JSON)\n"
              << "  --provider <name>   LLM Provider: 'mock' (default), 'gemini', 'openai', 'ollama'\n"
              << "  --api-key <key>     API key for cloud provider (Gemini or OpenAI)\n"
              << "  --model <name>      Model name (e.g. gemini-1.5-flash, gpt-4o-mini, llama3, qwen2.5vl:7b)\n"
              << "  --output <file>     Output trace JSON file (default: agent_harness/execution_trace.json)\n"
              << "  --compare <name>    Benchmark Baseline vs DAA: 'fifo' (LangGraph), 'lpt' (Kubernetes/Ray), 'heft' (Academic)\n"
              << "  --compare-common    Benchmark Default Baseline (LangGraph FIFO) vs DAA Schedule\n"
              << "  --help              Display this help message\n\n"
              << "Examples:\n"
              << "  " << prog << " --provider mock\n"
              << "  " << prog << " --workflow agent_harness/sample_workflows/deep_research_analysis.json --compare lpt\n"
              << "  " << prog << " --workflow agent_harness/sample_workflows/deep_research_analysis.json --compare heft\n"
              << "  " << prog << " --provider ollama --model qwen2.5vl:7b\n";
}

int main(int argc, char* argv[]) {
    std::string workflow_file = "agent_harness/sample_workflows/fullstack_ai_team.json";
    std::string provider = "mock";
    std::string api_key = "";
    std::string model_name = "";
    std::string output_file = "agent_harness/execution_trace.json";
    std::string competitor = "fifo";
    int workers_override = -1;
    bool compare_common = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--workflow" && i + 1 < argc) {
            workflow_file = argv[++i];
        } else if (arg == "--workers" && i + 1 < argc) {
            workers_override = std::stoi(argv[++i]);
        } else if (arg == "--provider" && i + 1 < argc) {
            provider = argv[++i];
        } else if (arg == "--api-key" && i + 1 < argc) {
            api_key = argv[++i];
        } else if (arg == "--model" && i + 1 < argc) {
            model_name = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            output_file = argv[++i];
        } else if (arg == "--compare" && i + 1 < argc) {
            compare_common = true;
            competitor = argv[++i];
        } else if (arg == "--compare-common") {
            compare_common = true;
        } else if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        }
    }

    // Load .env configuration if present
    EnvLoader::load_env_file();
    if (api_key.empty() && provider != "mock") {
        api_key = EnvLoader::get_provider_key(provider);
        if (!api_key.empty()) {
            std::cout << "[EnvLoader] Loaded " << provider << " API key from .env configuration.\n";
        }
    }

    // 1. Load workflow DAG
    Workflow workflow;
    try {
        workflow = WorkflowReader::read_from_file(workflow_file);
    } catch (const std::exception& e) {
        std::cerr << "Error loading workflow file '" << workflow_file << "': " << e.what() << "\n";
        return 1;
    }

    if (workers_override > 0) {
        workflow.number_of_workers = workers_override;
    }

    // 2. Extract agent personas & task prompts from raw JSON
    std::unordered_map<std::string, AgentTaskSpec> task_specs;
    try {
        std::ifstream ifs(workflow_file);
        if (ifs.is_open()) {
            json j = json::parse(ifs);
            if (j.contains("tasks") && j["tasks"].is_array()) {
                for (const auto& item : j["tasks"]) {
                    std::string tid = item.value("task_id", "");
                    if (tid.empty()) continue;
                    AgentTaskSpec spec;
                    spec.task_id = tid;
                    spec.role_name = item.value("name", tid);
                    spec.agent_persona = item.value("agent_persona", "You are an autonomous AI Agent.");
                    spec.task_prompt = item.value("task_prompt", "Complete your assigned task.");
                    spec.planned_duration = item.value("duration", 1.0);
                    if (item.contains("dependencies") && item["dependencies"].is_array()) {
                        for (const auto& d : item["dependencies"]) {
                            if (d.is_string()) spec.dependencies.push_back(d.get<std::string>());
                        }
                    }
                    task_specs[tid] = spec;
                }
            }
        }
    } catch (...) {}

    // 3. Compute mathematically optimal schedule using native C++ engine
    DAG dag(workflow.tasks);
    ScheduleResult planned_schedule = BranchAndBoundScheduler::schedule(workflow, 50000, 5.0, &dag);
    if (planned_schedule.tasks.empty()) {
        planned_schedule = GreedyScheduler::schedule(workflow, PriorityPolicy::CRITICAL_PATH, &dag);
    }

    // Update task_specs with planned worker IDs
    for (const auto& st : planned_schedule.tasks) {
        if (task_specs.find(st.task_id) != task_specs.end()) {
            task_specs[st.task_id].worker_id = st.worker_index;
        }
    }

    // 4. Instantiate LLM Client & Dispatcher
    std::shared_ptr<ILlmClient> client = create_llm_client(provider, api_key, model_name);
    AgentDispatcher dispatcher(client);

    // 5. Execute live multi-agent pipeline
    if (compare_common) {
        ScheduleResult competitor_schedule = AgentDispatcher::build_competitor_schedule(workflow, workflow.number_of_workers, competitor);
        ScheduleComparisonResult comp = dispatcher.execute_comparison(workflow, competitor_schedule, planned_schedule, task_specs, nullptr, competitor);

        std::string comp_file = "agent_harness/comparison_result.json";
        AgentDispatcher::export_comparison_to_json(comp, comp_file);
        std::cout << "-> Head-to-head comparison trace exported to: " << comp_file << "\n\n";

        // Also export optimized trace for default viewer compatibility
        LiveRunMetrics opt_metrics;
        opt_metrics.workflow_id = comp.workflow_id;
        opt_metrics.worker_count = comp.worker_count;
        opt_metrics.provider_name = comp.provider_name;
        opt_metrics.planned_makespan_sec = comp.optimized_planned_makespan_sec;
        opt_metrics.actual_makespan_sec = comp.optimized_actual_makespan_sec;
        opt_metrics.speedup_vs_serial = comp.relative_speedup;
        opt_metrics.task_results = comp.optimized_tasks;
        AgentDispatcher::export_trace_to_json(opt_metrics, output_file);

        return 0;
    }

    LiveRunMetrics metrics = dispatcher.execute_live(workflow, planned_schedule, task_specs);

    // 6. Export trace JSON
    AgentDispatcher::export_trace_to_json(metrics, output_file);
    std::cout << "-> Execution trace exported to: " << output_file << "\n\n";

    // 7. Print Planned vs Actual Comparison Matrix
    std::cout << "--------------------------------------------------------------------------------------\n";
    std::cout << std::left 
              << std::setw(18) << "Task ID"
              << std::setw(8)  << "Worker"
              << std::setw(18) << "Planned [Start-End]"
              << std::setw(18) << "Actual [Start-End]"
              << std::setw(12) << "Tokens"
              << "Status" << "\n";
    std::cout << "--------------------------------------------------------------------------------------\n";

    for (const auto& tr : metrics.task_results) {
        std::stringstream ss_plan, ss_act;
        ss_plan << std::fixed << std::setprecision(1) << tr.planned_start_sec << "s - " << tr.planned_finish_sec << "s";
        ss_act  << std::fixed << std::setprecision(2) << tr.actual_start_sec << "s - " << tr.actual_finish_sec << "s";

        std::cout << std::left
                  << std::setw(18) << tr.task_id
                  << std::setw(8)  << ("W" + std::to_string(tr.worker_id))
                  << std::setw(18) << ss_plan.str()
                  << std::setw(18) << ss_act.str()
                  << std::setw(12) << tr.total_tokens
                  << (tr.success ? "COMPLETED" : "FAILED") << "\n";
    }
    std::cout << "--------------------------------------------------------------------------------------\n";

    return 0;
}
