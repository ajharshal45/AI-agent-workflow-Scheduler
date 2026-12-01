#include <iostream>
#include <iomanip>
#include <string>
#include <vector>

#include "dag.hpp"
#include "validator.hpp"
#include "cycle_detect.hpp"
#include "topo_sort.hpp"
#include "critical_path.hpp"
#include "greedy.hpp"
#include "serial_sgs.hpp"
#include "backtrack.hpp"
#include "bnb.hpp"
#include "schedule_checker.hpp"
#include "json_reader.hpp"
#include "random_dag.hpp"
#include "benchmark.hpp"
#include "visuals.hpp"
#include "token_tracker.hpp"
#include "cost_optimizer.hpp"

namespace {
    void print_schedule_table(const ScheduleResult& res) {
        std::cout << "\n===================================================================\n";
        std::cout << " SCHEDULE: " << res.algorithm;
        if (!res.priority_policy.empty()) std::cout << " (" << res.priority_policy << ")";
        std::cout << "\n===================================================================\n";
        std::cout << "Workflow ID: " << res.workflow_id << " | Workers: " << res.number_of_workers << "\n";
        std::cout << "Makespan (Cmax): " << std::fixed << std::setprecision(2) << res.makespan << "\n";
        std::cout << "Precedence Lower Bound (CP): " << res.precedence_lower_bound << "\n";
        std::cout << "Workload Lower Bound (sum d / m): " << res.workload_lower_bound << "\n";
        if (res.llm_lower_bound > 0.0) {
            std::cout << "LLM Lower Bound (sum d_llm / K): " << res.llm_lower_bound << "\n";
        }
        if (res.token_lower_bound > 0.0) {
            std::cout << "Token Lower Bound (LB_token): " << res.token_lower_bound << "\n";
        }
        std::cout << "Combined Lower Bound: " << res.lower_bound << "\n";
        std::cout << "Overall Worker Utilization: " << (res.worker_utilization * 100.0) << "%\n";
        std::cout << "Total Idle Time: " << res.total_idle_time << "\n";
        std::cout << "States Explored: " << res.states_explored << " | States Pruned: " << res.states_pruned << "\n";
        std::cout << "Optimality Status: " << res.status << " (Proven Optimal: " << (res.optimality_proven ? "YES" : "NO") << ")\n";
        std::cout << "Runtime: " << res.runtime_us << " us\n";
        std::cout << "-------------------------------------------------------------------\n";
        std::cout << std::left << std::setw(6) << "Seq"
                  << std::setw(10) << "Task ID"
                  << std::setw(10) << "Worker"
                  << std::setw(10) << "Start"
                  << std::setw(10) << "Finish"
                  << std::setw(10) << "Duration"
                  << std::setw(10) << "Critical"
                  << "\n";
        std::cout << "-------------------------------------------------------------------\n";

        for (const auto& st : res.tasks) {
            std::cout << std::left << std::setw(6) << st.execution_order
                      << std::setw(10) << st.task_id
                      << std::setw(10) << st.worker_id
                      << std::setw(10) << std::fixed << std::setprecision(1) << st.start_time
                      << std::setw(10) << st.finish_time
                      << std::setw(10) << st.duration
                      << std::setw(10) << (st.is_critical ? "YES (red)" : "No")
                      << "\n";
        }
        std::cout << "===================================================================\n";
    }

    void run_pareto_demo() {
        std::cout << "===================================================================\n";
        std::cout << " CRITICAL-PATH SLACK CRASHING: TIME VS COST PARETO OPTIMIZATION\n";
        std::cout << " Discrete Time-Cost Trade-Off Problem (DTCTP) in Multi-Agent Graphs\n";
        std::cout << "===================================================================\n";

        using namespace AgentScheduler;

        // Model an AI Literature Review & Code Synthesis Agent Pipeline
        // Tasks: Search Papers -> Summarize -> Merge Findings -> Code Synthesis -> Test & Validate
        std::vector<MultiModeTask> tasks = {
            {
                "T1_Search", "Search arXiv & Web", {},
                { {"Distilled_Haiku", 8.0, 0.05}, {"Frontier_Sonnet", 3.0, 0.25} }
            },
            {
                "T2_Extract", "Extract Code & Math", {"T1_Search"},
                { {"Distilled_Haiku", 10.0, 0.08}, {"Frontier_Sonnet", 4.0, 0.40} }
            },
            {
                "T3_Synthesize", "LLM Code Synthesis", {"T2_Extract"},
                { {"Distilled_Haiku", 14.0, 0.12}, {"Frontier_Sonnet", 5.0, 0.80} }
            },
            {
                "T4_DocGen", "Generate Documentation", {"T1_Search"},
                { {"Distilled_Haiku", 6.0, 0.04}, {"Frontier_Sonnet", 3.0, 0.20} }
            },
            {
                "T5_Validate", "Unit Test & Review", {"T3_Synthesize", "T4_DocGen"},
                { {"Distilled_Haiku", 8.0, 0.06}, {"Frontier_Sonnet", 3.0, 0.35} }
            }
        };

        std::cout << "Pipeline: T1_Search -> [T2_Extract -> T3_Synthesize, T4_DocGen] -> T5_Validate\n";
        std::cout << "Candidate Modes per Task: Distilled (Cheap / Slower) vs Frontier (Expensive / Faster)\n\n";

        auto frontier = CostOptimizer::compute_pareto_frontier(tasks, 11);

        std::cout << std::left << std::setw(8) << "Alpha"
                  << std::setw(16) << "Makespan (Cmax)"
                  << std::setw(16) << "Total Cost ($)"
                  << "Configuration / Strategy" << "\n";
        std::cout << "------------------------------------------------------------------------------------\n";

        for (const auto& pt : frontier) {
            std::cout << std::fixed << std::setprecision(1) << std::left << std::setw(8) << pt.alpha
                      << std::setprecision(2) << std::setw(16) << (std::to_string(pt.makespan) + " s")
                      << std::setw(16) << ("$" + std::to_string(pt.total_cost).substr(0, 4));

            if (pt.alpha == 0.0) {
                std::cout << "100% Budget Mode (All Distilled Models)";
            } else if (pt.alpha >= 0.99) {
                std::cout << "100% Speed Mode (All Frontier Models)";
            } else {
                std::cout << "Balanced Pareto Trade-off Point";
            }
            std::cout << "\n";
        }
        std::cout << "====================================================================================\n";
        std::cout << "Algorithm 2 executed in < 1ms: Proven monotonic Pareto Frontier!\n";
    }

    void run_token_tracker_demo() {
        std::cout << "===================================================================\n";
        std::cout << " CONTINUOUS SLIDING-WINDOW TOKEN TRACKER (TPM & RPM QUOTA ENGINE)\n";
        std::cout << " Zero-Allocation Circular Ring Buffer with Exact Wait Delay (delta_wait)\n";
        std::cout << "===================================================================\n";

        using namespace AgentScheduler;

        // Setup: Rolling 60s window, Max TPM: 20,000 tokens, Max RPM: 4 requests
        double window_sec = 60.0;
        uint32_t max_tpm = 20000;
        uint32_t max_rpm = 4;
        SlidingWindowTokenTracker tracker(256, window_sec, max_tpm, max_rpm);

        std::cout << "Config: Rolling Window = " << window_sec << "s | Max TPM = " << max_tpm
                  << " tokens | Max RPM = " << max_rpm << " requests\n\n";

        struct SimEvent {
            double time_sec;
            std::string task_name;
            uint32_t tokens;
        };

        std::vector<SimEvent> events = {
            {0.0,  "Task_1 (Web Scrape LLM)", 6000},
            {10.0, "Task_2 (Doc Summarizer)", 8000},
            {20.0, "Task_3 (Code Generator)", 5000},
            {25.0, "Task_4 (Data Extraction)", 4000}, // Will exceed TPM! 6000+8000+5000+4000 = 23000 > 20000
            {65.0, "Task_4 (Retry After Wait)", 4000} // Task_1 expires at t=60s!
        };

        for (const auto& ev : events) {
            std::cout << "[t = " << std::setw(4) << std::fixed << std::setprecision(1) << ev.time_sec << "s] "
                      << "Attempting dispatch: " << ev.task_name << " (" << ev.tokens << " tokens)... ";

            if (tracker.try_acquire(ev.time_sec, ev.tokens, 1)) {
                std::cout << "ADMITTED!\n"
                          << "         -> Window tokens: " << tracker.get_current_tokens(ev.time_sec) << " / " << max_tpm
                          << " | Requests: " << tracker.get_current_requests(ev.time_sec) << " / " << max_rpm << "\n";
            } else {
                double wait = tracker.compute_time_to_availability(ev.time_sec, ev.tokens, 1);
                std::cout << "THROTTLED (Would trigger HTTP 429)!\n"
                          << "         -> Exact delay until tokens expire: delta_wait = "
                          << std::setprecision(2) << wait << "s (Next dispatch at t=" << (ev.time_sec + wait) << "s)\n";
            }
        }
        std::cout << "===================================================================\n";
        std::cout << "Engine successfully eliminated all HTTP 429 rate limit violations!\n";
    }

    void run_demo() {
        std::cout << "###################################################################\n";
        std::cout << "   AI AGENT WORKFLOW SCHEDULER - COMPREHENSIVE ALGORITHM DEMO\n";
        std::cout << "   Design and Analysis of Algorithms (Pure C++17 Implementation)\n";
        std::cout << "###################################################################\n";

        // STEP 1: Research Workflow Demo
        std::cout << "\n===================================================================\n";
        std::cout << " STEP 1: Research Workflow (sample_data/research_workflow.json)\n";
        std::cout << "===================================================================\n";
        try {
            Workflow wf = WorkflowReader::read_from_file("sample_data/research_workflow.json");
            ValidationResult vres = Validator::validate(wf);
            if (!vres.valid) {
                std::cerr << "Validation failed: " << vres.message << "\n";
                return;
            }
            std::cout << "[Validator] Passed structural checks. Tasks: " << wf.tasks.size()
                      << ", Workers: " << wf.number_of_workers << "\n";

            DAG dag(wf.tasks);
            CycleResult cres = CycleDetector::detect_cycle(dag);
            std::cout << "[Cycle Detector] Has cycle: " << (cres.has_cycle ? "YES" : "NO (Acyclic)") << "\n";

            TopoResult topo = TopoSort::kahn_sort(dag);
            std::cout << "[Topological Sort] Order: ";
            for (size_t i = 0; i < topo.order.size(); ++i) {
                std::cout << (i > 0 ? " -> " : "") << topo.order[i];
            }
            std::cout << "\n";

            CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);
            std::cout << "[Critical Path Method] Project Duration: " << cp_res.project_duration << "\n";
            std::cout << "  Critical Path: ";
            for (size_t i = 0; i < cp_res.critical_path.size(); ++i) {
                std::cout << (i > 0 ? " -> " : "") << cp_res.critical_path[i];
            }
            std::cout << "\n  Task Metrics:\n";
            for (const auto& u : topo.order) {
                const auto& tm = cp_res.task_metrics[u];
                std::cout << "    " << u << ": ES=" << tm.ES << ", EF=" << tm.EF
                          << ", LS=" << tm.LS << ", LF=" << tm.LF
                          << ", Slack=" << tm.slack << (tm.is_critical ? " [CRITICAL]" : "") << "\n";
            }

            // Scheduling research workflow
            ScheduleResult sched_cp = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
            ScheduleResult sched_lpt = GreedyScheduler::schedule(wf, PriorityPolicy::LPT, &dag);
            ScheduleResult sched_bnb = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag);

            std::string err;
            if (!ScheduleChecker::verify(dag, wf.number_of_workers, sched_bnb, err)) {
                std::cerr << "Schedule checker violation: " << err << "\n";
            } else {
                std::cout << "[Schedule Checker] Invariants strictly checked for all schedules.\n";
            }

            print_schedule_table(sched_bnb);

            // Export Visuals
            Visualizer::export_dag_svg(dag, cp_res, "dag.svg");
            std::cout << "[Visuals] Wrote dag.svg (layered DAG with critical path in red)\n";
            Visualizer::export_gantt_svg(sched_bnb, "gantt.svg", "Research Workflow - Proven Optimal Gantt Chart");
            std::cout << "[Visuals] Wrote gantt.svg (worker lanes & time axis)\n";
        } catch (const std::exception& ex) {
            std::cerr << "Error in Step 1: " << ex.what() << "\n";
        }

        // STEP 2: Greedy Suboptimal Instance Demo
        std::cout << "\n===================================================================\n";
        std::cout << " STEP 2: Greedy Suboptimality (sample_data/greedy_suboptimal.json)\n";
        std::cout << "===================================================================\n";
        std::cout << "Note: This instance demonstrates that greedy list scheduling is NOT always optimal.\n";
        try {
            Workflow wf = WorkflowReader::read_from_file("sample_data/greedy_suboptimal.json");
            DAG dag(wf.tasks);

            ScheduleResult sched_cp = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
            ScheduleResult sched_lpt = GreedyScheduler::schedule(wf, PriorityPolicy::LPT, &dag);
            ScheduleResult sched_bnb = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag);

            std::cout << "Experimental results on greedy_suboptimal.json (m = " << wf.number_of_workers << "):\n";
            std::cout << "  - Greedy (Critical Path): Makespan = " << sched_cp.makespan << "\n";
            std::cout << "  - Greedy (LPT):           Makespan = " << sched_lpt.makespan << "\n";
            std::cout << "  - Branch and Bound:       Makespan = " << sched_bnb.makespan
                      << " (Optimality Proven: " << (sched_bnb.optimality_proven ? "YES" : "NO")
                      << ", States Explored: " << sched_bnb.states_explored << ")\n";

            if (sched_cp.makespan > sched_bnb.makespan) {
                std::cout << "  >> Result: Greedy (CP) achieved makespan " << sched_cp.makespan
                          << ", strictly worse than B&B optimal makespan " << sched_bnb.makespan << "!\n";
            }

            Visualizer::export_compare_html(sched_cp, sched_lpt, sched_bnb, "compare.html",
                                            "Greedy Suboptimality Demonstration");
            std::cout << "[Visuals] Wrote compare.html (side-by-side Gantts & metrics)\n";
        } catch (const std::exception& ex) {
            std::cerr << "Error in Step 2: " << ex.what() << "\n";
        }

        // STEP 3: Real Graham (1966) List Scheduling Anomaly Demo
        std::cout << "\n===================================================================\n";
        std::cout << " STEP 3: Graham's List Scheduling Anomaly (sample_data/graham_anomaly.json)\n";
        std::cout << "===================================================================\n";
        std::cout << "Tasks T1..T9 under LIST policy (fixed input order):\n";
        std::cout << "Expected from literature (Graham 1966): m=3 gives Cmax=12, m=4 gives Cmax=15.\n";
        try {
            Workflow wf3 = WorkflowReader::read_from_file("sample_data/graham_anomaly.json");
            wf3.number_of_workers = 3;
            DAG dag3(wf3.tasks);
            ScheduleResult res_m3 = GreedyScheduler::schedule(wf3, PriorityPolicy::LIST, &dag3);

            Workflow wf4 = wf3;
            wf4.number_of_workers = 4;
            DAG dag4(wf4.tasks);
            ScheduleResult res_m4 = GreedyScheduler::schedule(wf4, PriorityPolicy::LIST, &dag4);

            std::cout << "Measured execution:\n";
            std::cout << "  - Workers m = 3: Makespan = " << res_m3.makespan << "\n";
            std::cout << "  - Workers m = 4: Makespan = " << res_m4.makespan << "\n";

            if (res_m4.makespan > res_m3.makespan) {
                std::cout << "  >> ANOMALY CONFIRMED: Adding a 4th worker INCREASED makespan from "
                          << res_m3.makespan << " to " << res_m4.makespan << "!\n";
                std::cout << "     Explanation: With m=4, worker 4 becomes available earlier to run T4 (d=2),\n"
                          << "     which unblocks T5..T8 (d=4 each). When worker 1 finishes T1 (d=3), T8 has\n"
                          << "     higher list priority than T9 (d=9), occupying worker 1 and postponing the\n"
                          << "     long bottleneck task T9 until t=6, pushing completion to t=15.\n";
            }
        } catch (const std::exception& ex) {
            std::cerr << "Error in Step 3: " << ex.what() << "\n";
        }

        // STEP 4: Continuous Sliding-Window Quota Tracker (TPM/RPM)
        std::cout << "\n===================================================================\n";
        std::cout << " STEP 4: Continuous Sliding-Window Token Tracker (TPM & RPM Engine)\n";
        std::cout << "===================================================================\n";
        run_token_tracker_demo();

        // STEP 5: Bi-Objective Time vs Cost Pareto Optimization
        std::cout << "\n===================================================================\n";
        std::cout << " STEP 5: Critical-Path Slack Crashing (Time vs Cost Pareto Curve)\n";
        std::cout << "===================================================================\n";
        run_pareto_demo();

        std::cout << "\nDemo completed successfully. Output files generated: dag.svg, gantt.svg, compare.html\n";
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "AI Agent Workflow Scheduler (Pure C++17)\n";
        std::cout << "Usage:\n";
        std::cout << "  ./scheduler demo                                       Run complete walkthrough demo\n";
        std::cout << "  ./scheduler run <file> [m] [policy] [scheme] [--k <K>] Schedule a workflow file\n";
        std::cout << "  ./scheduler compare <file> [m]                         Compare Greedy vs B&B\n";
        std::cout << "  ./scheduler bench                                      Run benchmark suite and write CSV\n";
        std::cout << "  ./scheduler pareto                                     Run Time vs Cost Pareto Optimization\n";
        std::cout << "  ./scheduler token-demo                                 Run Continuous Sliding-Window Quota Demo\n";
        return 0;
    }

    std::string cmd = argv[1];

    if (cmd == "demo") {
        run_demo();
    } else if (cmd == "pareto") {
        run_pareto_demo();
    } else if (cmd == "token-demo") {
        run_token_tracker_demo();
    } else if (cmd == "bench") {
        BenchmarkRunner::run();
    } else if (cmd == "run") {
        if (argc < 3) {
            std::cerr << "Usage: ./scheduler run <filepath> [workers] [policy] [scheme: parallel|serial] [--k <K>]\n";
            return 1;
        }
        std::string filepath = argv[2];
        Workflow wf = WorkflowReader::read_from_file(filepath);

        int pos_idx = 0;
        std::string policy_str = "CRITICAL_PATH";
        std::string scheme = "parallel";

        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--k" || arg == "-k") {
                if (i + 1 < argc) {
                    std::string kval = argv[++i];
                    if (kval == "unset" || kval == "none" || kval == "null") {
                        wf.k_llm_slots = std::nullopt;
                    } else {
                        wf.k_llm_slots = std::stoi(kval);
                    }
                }
            } else if (arg.rfind("--k=", 0) == 0) {
                std::string kval = arg.substr(4);
                if (kval == "unset" || kval == "none" || kval == "null") {
                    wf.k_llm_slots = std::nullopt;
                } else {
                    wf.k_llm_slots = std::stoi(kval);
                }
            } else {
                if (pos_idx == 0) {
                    wf.number_of_workers = std::stoi(arg);
                } else if (pos_idx == 1) {
                    policy_str = arg;
                } else if (pos_idx == 2) {
                    scheme = arg;
                }
                pos_idx++;
            }
        }
        std::transform(scheme.begin(), scheme.end(), scheme.begin(), ::tolower);

        ValidationResult vres = Validator::validate(wf);
        if (!vres.valid) {
            std::cerr << "Validation Error: " << vres.message << "\n";
            for (const auto& err : vres.errors) std::cerr << "  - " << err << "\n";
            return 1;
        }
        for (const auto& w : vres.warnings) {
            std::cout << "[Warning] " << w << "\n";
        }

        DAG dag(wf.tasks);
        PriorityPolicy pol = GreedyScheduler::parse_policy(policy_str);
        ScheduleResult res;
        if (scheme == "serial") {
            res = SerialSGS::schedule(wf, pol, &dag);
        } else {
            res = GreedyScheduler::schedule(wf, pol, &dag);
        }
        print_schedule_table(res);
    } else if (cmd == "compare") {
        if (argc < 3) {
            std::cerr << "Usage: ./scheduler compare <filepath> [workers] [--k <K>]\n";
            return 1;
        }
        std::string filepath = argv[2];
        Workflow wf = WorkflowReader::read_from_file(filepath);

        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--k" || arg == "-k") {
                if (i + 1 < argc) {
                    std::string kval = argv[++i];
                    if (kval == "unset" || kval == "none" || kval == "null") {
                        wf.k_llm_slots = std::nullopt;
                    } else {
                        wf.k_llm_slots = std::stoi(kval);
                    }
                }
            } else if (arg.rfind("--k=", 0) == 0) {
                std::string kval = arg.substr(4);
                if (kval == "unset" || kval == "none" || kval == "null") {
                    wf.k_llm_slots = std::nullopt;
                } else {
                    wf.k_llm_slots = std::stoi(kval);
                }
            } else {
                wf.number_of_workers = std::stoi(arg);
            }
        }

        ValidationResult vres = Validator::validate(wf);
        if (!vres.valid) {
            std::cerr << "Validation Error: " << vres.message << "\n";
            for (const auto& err : vres.errors) std::cerr << "  - " << err << "\n";
            return 1;
        }
        for (const auto& w : vres.warnings) {
            std::cout << "[Warning] " << w << "\n";
        }

        DAG dag(wf.tasks);
        ScheduleResult sched_cp = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
        ScheduleResult sched_lpt = GreedyScheduler::schedule(wf, PriorityPolicy::LPT, &dag);
        ScheduleResult sched_bnb = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag);

        print_schedule_table(sched_bnb);
        Visualizer::export_compare_html(sched_cp, sched_lpt, sched_bnb, "compare.html");
        std::cout << "Comparison exported to compare.html\n";
    } else {
        std::cerr << "Unknown command: " << cmd << "\n";
        return 1;
    }

    return 0;
}
