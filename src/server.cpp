#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#endif

#include "httplib.h"
#include "json.hpp"

#include "server.hpp"
#include "dag.hpp"
#include "validator.hpp"
#include "cycle_detect.hpp"
#include "topo_sort.hpp"
#include "critical_path.hpp"
#include "greedy.hpp"
#include "serial_sgs.hpp"
#include "backtrack.hpp"
#include "bnb.hpp"
#include "random_dag.hpp"
#include "json_reader.hpp"
#include "env_loader.hpp"

#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <filesystem>
#include <algorithm>
#include <cmath>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

template<typename T>
T get_field(const json& j, const std::string& key, const T& default_val) {
    if (!j.contains(key) || j[key].is_null()) {
        return default_val;
    }
    try {
        return j[key].get<T>();
    } catch (...) {
        return default_val;
    }
}

void send_error(httplib::Response& res, int status, const std::string& message, const std::vector<std::string>& errors = {}) {
    json j;
    j["detail"]["message"] = message;
    j["detail"]["errors"] = errors;
    res.status = status;
    res.set_content(j.dump(), "application/json");
}

Workflow parse_workflow(const json& j) {
    Workflow wf;
    wf.workflow_id = get_field<std::string>(j, "workflow_id", "workflow_01");
    wf.name = get_field<std::string>(j, "name", "Workflow");
    wf.number_of_workers = get_field<int>(j, "number_of_workers", 1);
    if (wf.number_of_workers < 1) wf.number_of_workers = 1;

    if (j.contains("k_llm_slots") && !j["k_llm_slots"].is_null()) {
        try {
            wf.k_llm_slots = j["k_llm_slots"].get<int>();
        } catch (...) {
            wf.k_llm_slots = std::nullopt;
        }
    } else {
        wf.k_llm_slots = std::nullopt;
    }

    if (j.contains("tasks") && j["tasks"].is_array()) {
        int order = 0;
        for (const auto& item : j["tasks"]) {
            if (!item.is_object()) continue;
            Task t;
            t.task_id = get_field<std::string>(item, "task_id", "");
            t.name = get_field<std::string>(item, "name", t.task_id);
            t.duration = get_field<double>(item, "duration", 1.0);
            t.priority = get_field<int>(item, "priority", 0);
            t.task_type = get_field<std::string>(item, "task_type", "default");
            t.uses_llm = get_field<bool>(item, "uses_llm", false);
            t.input_order = order++;
            if (item.contains("dependencies") && item["dependencies"].is_array()) {
                for (const auto& dep : item["dependencies"]) {
                    if (dep.is_string()) {
                        t.dependencies.push_back(dep.get<std::string>());
                    }
                }
            }
            wf.tasks.push_back(t);
        }
    }
    return wf;
}

json workflow_to_json(const Workflow& wf) {
    json j;
    j["workflow_id"] = wf.workflow_id;
    j["name"] = wf.name;
    j["number_of_workers"] = wf.number_of_workers;
    if (wf.k_llm_slots.has_value()) {
        j["k_llm_slots"] = wf.k_llm_slots.value();
    } else {
        j["k_llm_slots"] = nullptr;
    }
    j["deadline"] = nullptr;
    j["optimization_mode"] = nullptr;

    json tasks_arr = json::array();
    for (const auto& t : wf.tasks) {
        json tj;
        tj["task_id"] = t.task_id;
        tj["name"] = t.name;
        tj["duration"] = t.duration;
        tj["dependencies"] = t.dependencies;
        tj["cost"] = nullptr;
        tj["priority"] = t.priority;
        tj["task_type"] = t.task_type;
        tj["uses_llm"] = t.uses_llm;
        tasks_arr.push_back(tj);
    }
    j["tasks"] = tasks_arr;
    return j;
}

json schedule_result_to_json(const ScheduleResult& res) {
    json j;
    j["workflow_id"] = res.workflow_id;
    j["algorithm"] = res.algorithm;
    j["priority_policy"] = res.priority_policy.empty() ? nullptr : json(res.priority_policy);
    j["number_of_workers"] = res.number_of_workers;
    j["makespan"] = std::round(res.makespan * 10000.0) / 10000.0;
    j["precedence_lower_bound"] = std::round(res.precedence_lower_bound * 10000.0) / 10000.0;
    j["workload_lower_bound"] = std::round(res.workload_lower_bound * 10000.0) / 10000.0;
    j["llm_lower_bound"] = std::round(res.llm_lower_bound * 10000.0) / 10000.0;
    j["lower_bound"] = std::round(res.lower_bound * 10000.0) / 10000.0;
    j["worker_utilization"] = std::round(res.worker_utilization * 10000.0) / 10000.0;
    j["worker_idle_time"] = std::round(res.total_idle_time * 10000.0) / 10000.0;

    json per_w = json::object();
    for (const auto& pair : res.per_worker_metrics) {
        json wj;
        wj["worker_id"] = pair.second.worker_id;
        wj["busy_time"] = std::round(pair.second.busy_time * 10000.0) / 10000.0;
        wj["idle_time"] = std::round(pair.second.idle_time * 10000.0) / 10000.0;
        wj["utilization_rate"] = std::round(pair.second.utilization * 10000.0) / 10000.0;
        per_w[pair.first] = wj;
    }
    j["per_worker_utilization"] = per_w;

    json tasks_arr = json::array();
    for (const auto& st : res.tasks) {
        json stj;
        stj["task_id"] = st.task_id;
        stj["name"] = st.name;
        stj["worker_id"] = st.worker_id;
        stj["start_time"] = std::round(st.start_time * 10000.0) / 10000.0;
        stj["finish_time"] = std::round(st.finish_time * 10000.0) / 10000.0;
        stj["duration"] = std::round(st.duration * 10000.0) / 10000.0;
        stj["execution_order"] = st.execution_order;
        stj["is_critical"] = st.is_critical;
        stj["uses_llm"] = st.uses_llm;
        tasks_arr.push_back(stj);
    }
    j["tasks"] = tasks_arr;
    j["execution_order"] = res.execution_order;

    j["states_explored"] = res.states_explored;
    j["states_pruned"] = (res.algorithm.find("Greedy") != std::string::npos || res.algorithm.find("Serial") != std::string::npos) ? json(nullptr) : json(res.states_pruned);
    j["optimality_proven"] = res.optimality_proven;
    j["status"] = res.status;
    j["runtime_ms"] = std::round((res.runtime_us / 1000.0) * 1000.0) / 1000.0;
    j["error"] = res.error.empty() ? nullptr : json(res.error);
    return j;
}

json critical_path_result_to_json(const CriticalPathResult& res) {
    json j;
    j["valid"] = res.valid;
    j["topological_order"] = res.topological_order;
    j["project_duration"] = std::round(res.project_duration * 10000.0) / 10000.0;
    j["critical_tasks"] = res.critical_tasks;
    j["critical_path"] = res.critical_path;

    json tm_obj = json::object();
    for (const auto& pair : res.task_metrics) {
        const auto& tm = pair.second;
        json mj;
        mj["task_id"] = tm.task_id;
        mj["name"] = tm.name;
        mj["duration"] = std::round(tm.duration * 10000.0) / 10000.0;
        mj["ES"] = std::round(tm.ES * 10000.0) / 10000.0;
        mj["EF"] = std::round(tm.EF * 10000.0) / 10000.0;
        mj["LS"] = std::round(tm.LS * 10000.0) / 10000.0;
        mj["LF"] = std::round(tm.LF * 10000.0) / 10000.0;
        mj["slack"] = std::round(tm.slack * 10000.0) / 10000.0;
        mj["is_critical"] = tm.is_critical;
        tm_obj[pair.first] = mj;
    }
    j["task_metrics"] = tm_obj;
    j["error"] = res.error.empty() ? nullptr : json(res.error);
    return j;
}

PriorityPolicy parse_policy(const std::string& p) {
    return GreedyScheduler::parse_policy(p);
}

ValidationResult validate_workflow_full(const Workflow& wf) {
    ValidationResult val_res = Validator::validate(wf);
    if (!val_res.valid) return val_res;

    DAG dag(wf.tasks);
    CycleResult cycle_res = CycleDetector::detect_cycle(dag);
    if (cycle_res.has_cycle) {
        val_res.valid = false;
        val_res.message = "Cycle detected in workflow DAG.";
        std::string path_str = "";
        for (size_t i = 0; i < cycle_res.cycle_path.size(); ++i) {
            if (i > 0) path_str += " -> ";
            path_str += cycle_res.cycle_path[i];
        }
        val_res.errors.push_back("Workflow contains a directed cycle: " + path_str);
    }
    return val_res;
}

} // namespace

void start_scheduler_server(const std::string& host, int port) {
    EnvLoader::load_env_file();
    httplib::Server svr;

    // CORS & Preflight handling
    svr.set_pre_routing_handler([](const httplib::Request& req, httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "*");
        if (req.method == "OPTIONS") {
            res.status = 204;
            return httplib::Server::HandlerResponse::Handled;
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });

    svr.set_post_routing_handler([](const httplib::Request& /*req*/, httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "*");
    });

    // 1. Root Health Check
    svr.Get("/", [](const httplib::Request&, httplib::Response& res) {
        try {
            json j = {
                {"project", "AI Agent Workflow Scheduler"},
                {"phase", "COMPLETED (DAG Engine, DP Critical Path, Greedy List Scheduling, Backtracking, Branch & Bound, Benchmark Lab)"},
                {"version", "2.0.0"},
                {"status", "operational"},
                {"documentation", "/docs"}
            };
            res.set_content(j.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 500, e.what());
        }
    });

    // 2. Validate Workflow
    svr.Post("/workflow/validate", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            Workflow wf = parse_workflow(req_json);
            ValidationResult val_res = validate_workflow_full(wf);

            if (!val_res.valid) {
                send_error(res, 400, val_res.message, val_res.errors);
                return;
            }

            json j = {
                {"valid", true},
                {"message", val_res.message},
                {"errors", json::array()},
                {"warnings", val_res.warnings}
            };
            res.set_content(j.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, std::string("Malformed workflow JSON: ") + e.what());
        }
    });

    // 3. Topological Sort
    svr.Post("/workflow/topological-sort", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            Workflow wf = parse_workflow(req_json);
            ValidationResult val_res = validate_workflow_full(wf);

            if (!val_res.valid) {
                send_error(res, 400, val_res.message, val_res.errors);
                return;
            }

            DAG dag(wf.tasks);
            TopoResult topo_res = TopoSort::kahn_sort(dag);

            if (!topo_res.valid) {
                send_error(res, 400, "Workflow contains a cycle", {"Cycle detected during topological sorting"});
                return;
            }

            json j = {
                {"valid", true},
                {"topological_order", topo_res.order},
                {"error", nullptr}
            };
            res.set_content(j.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 4. Critical Path Analysis
    svr.Post("/workflow/critical-path", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            Workflow wf = parse_workflow(req_json);
            ValidationResult val_res = validate_workflow_full(wf);

            if (!val_res.valid) {
                send_error(res, 400, val_res.message, val_res.errors);
                return;
            }

            DAG dag(wf.tasks);
            CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);

            if (!cp_res.valid) {
                send_error(res, 400, cp_res.error, {cp_res.error});
                return;
            }

            res.set_content(critical_path_result_to_json(cp_res).dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 5. Greedy Scheduling
    svr.Post("/schedule/greedy", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            if (!req_json.contains("workflow")) {
                send_error(res, 400, "Missing 'workflow' in request body");
                return;
            }

            Workflow wf = parse_workflow(req_json["workflow"]);
            ValidationResult val_res = validate_workflow_full(wf);

            if (!val_res.valid) {
                send_error(res, 400, val_res.message, val_res.errors);
                return;
            }

            std::string policy_str = get_field<std::string>(req_json, "priority_policy", "CRITICAL_PATH");
            std::string scheme = get_field<std::string>(req_json, "scheme", "parallel");
            std::transform(scheme.begin(), scheme.end(), scheme.begin(), ::tolower);

            DAG dag(wf.tasks);
            ScheduleResult s_res;
            if (scheme == "serial") {
                s_res = SerialSGS::schedule(wf, parse_policy(policy_str), &dag);
            } else {
                s_res = GreedyScheduler::schedule(wf, parse_policy(policy_str), &dag);
            }

            res.set_content(schedule_result_to_json(s_res).dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 6. Backtrack Scheduling
    svr.Post("/schedule/backtrack", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            if (!req_json.contains("workflow")) {
                send_error(res, 400, "Missing 'workflow' in request body");
                return;
            }

            Workflow wf = parse_workflow(req_json["workflow"]);
            ValidationResult val_res = validate_workflow_full(wf);

            if (!val_res.valid) {
                send_error(res, 400, val_res.message, val_res.errors);
                return;
            }

            if (wf.tasks.size() > 50) {
                send_error(res, 400, "Task count exceeds maximum cap (50 tasks) for exact search.");
                return;
            }

            long long max_states = get_field<long long>(req_json, "max_states", 300000LL);
            double time_limit = get_field<double>(req_json, "time_limit_sec", 5.0);

            DAG dag(wf.tasks);
            ScheduleResult s_res = BacktrackScheduler::schedule(wf, max_states, time_limit, &dag);

            res.set_content(schedule_result_to_json(s_res).dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 7. Branch and Bound Scheduling
    svr.Post("/schedule/branch-and-bound", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            if (!req_json.contains("workflow")) {
                send_error(res, 400, "Missing 'workflow' in request body");
                return;
            }

            Workflow wf = parse_workflow(req_json["workflow"]);
            ValidationResult val_res = validate_workflow_full(wf);

            if (!val_res.valid) {
                send_error(res, 400, val_res.message, val_res.errors);
                return;
            }

            if (wf.tasks.size() > 50) {
                send_error(res, 400, "Task count exceeds maximum cap (50 tasks) for exact search.");
                return;
            }

            long long max_states = get_field<long long>(req_json, "max_states", 300000LL);
            double time_limit = get_field<double>(req_json, "time_limit_sec", 5.0);

            DAG dag(wf.tasks);
            ScheduleResult s_res = BranchAndBoundScheduler::schedule(wf, max_states, time_limit, &dag);

            res.set_content(schedule_result_to_json(s_res).dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 8. Multi-Algorithm Comparison
    svr.Post("/schedule/compare", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            if (!req_json.contains("workflow")) {
                send_error(res, 400, "Missing 'workflow' in request body");
                return;
            }

            Workflow wf = parse_workflow(req_json["workflow"]);
            ValidationResult val_res = validate_workflow_full(wf);

            if (!val_res.valid) {
                send_error(res, 400, val_res.message, val_res.errors);
                return;
            }

            if (wf.tasks.size() > 50) {
                send_error(res, 400, "Task count exceeds maximum cap (50 tasks) for comparison.");
                return;
            }

            long long max_states = get_field<long long>(req_json, "max_states", 20000LL);
            double time_limit = get_field<double>(req_json, "time_limit_sec", 3.0);

            DAG dag(wf.tasks);
            CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);
            double prec_lb = cp_res.valid ? cp_res.project_duration : 0.0;
            double sum_d = 0.0;
            for (const auto& t : wf.tasks) sum_d += t.duration;
            double work_lb = wf.number_of_workers > 0 ? (sum_d / wf.number_of_workers) : 0.0;
            double theo_lb = std::max(prec_lb, work_lb);

            ScheduleResult greedy_cp = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
            ScheduleResult greedy_lpt = GreedyScheduler::schedule(wf, PriorityPolicy::LPT, &dag);

            long long eff_states = max_states;
            double eff_timeout = time_limit;
            if (wf.tasks.size() > 16) {
                eff_states = std::min(eff_states, 5000LL);
                eff_timeout = std::min(eff_timeout, 2.0);
            }

            ScheduleResult bnb_res = BranchAndBoundScheduler::schedule(wf, eff_states, eff_timeout, &dag);
            ScheduleResult bt_res = BacktrackScheduler::schedule(wf, eff_states, eff_timeout, &dag);

            std::map<std::string, ScheduleResult> algs = {
                {"Greedy (Critical Path)", greedy_cp},
                {"Greedy (LPT)", greedy_lpt},
                {"Exact Backtracking", bt_res},
                {"Branch and Bound", bnb_res}
            };

            double best_makespan = 1e18;
            std::string best_alg = "Branch and Bound";
            for (const auto& pair : algs) {
                if (pair.second.makespan > 0 && pair.second.makespan < best_makespan) {
                    best_makespan = pair.second.makespan;
                    best_alg = pair.first;
                }
            }
            if (best_makespan > 1e17) best_makespan = 0.0;

            std::vector<std::string> lines;
            std::stringstream ss;
            ss << std::fixed << std::setprecision(2);
            ss << "Theoretical Lower Bound: " << theo_lb << " time units (Precedence LB = " << prec_lb << ", Workload LB = " << work_lb << ").";
            lines.push_back(ss.str());

            if (bnb_res.optimality_proven) {
                std::stringstream ssb;
                ssb << std::fixed << std::setprecision(2);
                ssb << "The global minimum makespan is " << bnb_res.makespan << ", proven by Branch and Bound.";
                lines.push_back(ssb.str());

                if (greedy_cp.makespan > bnb_res.makespan + 1e-9) {
                    double gap = greedy_cp.makespan - bnb_res.makespan;
                    double gap_pct = (gap / bnb_res.makespan) * 100.0;
                    std::stringstream ssg;
                    ssg << std::fixed << std::setprecision(2);
                    ssg << "Greedy List Scheduling (CP) produced a suboptimal schedule of " << greedy_cp.makespan
                        << " (Optimality Gap: +" << gap << " units, " << std::setprecision(1) << gap_pct << "%). "
                        << "This demonstrates that greedy is not optimal, where greedy local choices do not guarantee global optimality.";
                    lines.push_back(ssg.str());
                } else {
                    lines.push_back("Greedy List Scheduling (CP) achieved the optimal makespan on this instance.");
                }
            } else {
                std::stringstream ssb;
                ssb << std::fixed << std::setprecision(2);
                ssb << "Best feasible makespan discovered is " << best_makespan << " by " << best_alg << ".";
                lines.push_back(ssb.str());
            }

            if (bnb_res.states_pruned > 0) {
                std::stringstream ssp;
                ssp << "Branch & Bound successfully pruned " << bnb_res.states_pruned
                    << " subtrees using precedence and workload bounds, evaluating " << bnb_res.states_explored
                    << " states compared to " << bt_res.states_explored << " in exhaustive Backtracking.";
                lines.push_back(ssp.str());
            }

            std::string analysis_str = "";
            for (size_t i = 0; i < lines.size(); ++i) {
                if (i > 0) analysis_str += " ";
                analysis_str += lines[i];
            }

            json cj;
            cj["workflow_id"] = wf.workflow_id;
            cj["number_of_workers"] = wf.number_of_workers;
            cj["precedence_lower_bound"] = std::round(prec_lb * 10000.0) / 10000.0;
            cj["workload_lower_bound"] = std::round(work_lb * 10000.0) / 10000.0;
            cj["theoretical_lower_bound"] = std::round(theo_lb * 10000.0) / 10000.0;

            json algs_obj = json::object();
            for (const auto& pair : algs) {
                algs_obj[pair.first] = schedule_result_to_json(pair.second);
            }
            cj["algorithms"] = algs_obj;
            cj["best_makespan"] = std::round(best_makespan * 10000.0) / 10000.0;
            cj["best_algorithm"] = best_alg;
            cj["analysis"] = analysis_str;

            res.set_content(cj.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 9. Random Workflow Generator
    svr.Post("/workflow/random", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = req.body.empty() ? json::object() : json::parse(req.body);

            int n = get_field<int>(req_json, "num_tasks", 8);
            double density = get_field<double>(req_json, "dependency_density", 0.3);
            double min_d = get_field<double>(req_json, "min_duration", 1.0);
            double max_d = get_field<double>(req_json, "max_duration", 15.0);
            int m = get_field<int>(req_json, "number_of_workers", 2);
            unsigned int seed = get_field<unsigned int>(req_json, "seed", 42u);

            Workflow wf = RandomDAGGenerator::generate(n, density, m, min_d, max_d, seed);

            if (req_json.contains("workflow_id") && !req_json["workflow_id"].is_null()) {
                wf.workflow_id = req_json["workflow_id"].get<std::string>();
            }
            if (req_json.contains("name") && !req_json["name"].is_null()) {
                wf.name = req_json["name"].get<std::string>();
            }

            res.set_content(workflow_to_json(wf).dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 10. Benchmark Suite
    svr.Post("/benchmark/run", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);

            std::vector<int> task_counts = get_field<std::vector<int>>(req_json, "task_counts", std::vector<int>{5, 8, 12});
            std::vector<int> worker_counts = get_field<std::vector<int>>(req_json, "worker_counts", std::vector<int>{2, 3});
            std::vector<double> densities = get_field<std::vector<double>>(req_json, "dependency_densities", std::vector<double>{0.25, 0.5});
            std::vector<std::string> algorithms = get_field<std::vector<std::string>>(req_json, "algorithms", std::vector<std::string>{"greedy_critical_path", "greedy_lpt", "branch_and_bound"});
            int reps = get_field<int>(req_json, "repetitions", 1);
            unsigned int base_seed = get_field<unsigned int>(req_json, "seed", 42u);
            long long bt_limit = get_field<long long>(req_json, "backtrack_state_limit", 10000LL);

            auto start_time = std::chrono::steady_clock::now();
            json results_arr = json::array();

            struct AlgSummary {
                int count = 0;
                double total_runtime_ms = 0.0;
                double total_makespan = 0.0;
                int optimal_count = 0;
                int proven_count = 0;
                int limit_reached_count = 0;
                long long states_explored = 0;
                long long states_pruned = 0;
            };
            std::map<std::string, AlgSummary> summary_map;

            struct SizeStat {
                int total = 0;
                int proven = 0;
                int limit = 0;
            };
            std::map<int, SizeStat> size_stats;

            for (int n : task_counts) {
                int safe_n = std::clamp(n, 2, 50);
                for (int m : worker_counts) {
                    int safe_m = std::clamp(m, 1, 16);
                    for (double d : densities) {
                        double safe_d = std::clamp(d, 0.0, 1.0);
                        for (int r = 0; r < reps; ++r) {
                            unsigned int run_seed = base_seed + safe_n * 100 + safe_m * 10 + r;
                            Workflow wf = RandomDAGGenerator::generate(safe_n, safe_d, safe_m, 1.0, 15.0, run_seed);
                            DAG dag(wf.tasks);

                            CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);
                            double cp = cp_res.project_duration;
                            double sum_d = 0.0;
                            for (const auto& t : wf.tasks) sum_d += t.duration;
                            double lb = std::max(cp, sum_d / safe_m);

                            for (const auto& alg_str : algorithms) {
                                std::string alg_name;
                                ScheduleResult s_res;

                                if (alg_str == "greedy_critical_path" || alg_str == "greedy_cp") {
                                    alg_name = "Greedy (Critical Path)";
                                    s_res = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
                                } else if (alg_str == "greedy_lpt" || alg_str == "lpt") {
                                    alg_name = "Greedy (LPT)";
                                    s_res = GreedyScheduler::schedule(wf, PriorityPolicy::LPT, &dag);
                                } else if (alg_str == "greedy_spt" || alg_str == "spt") {
                                    alg_name = "Greedy (SPT)";
                                    s_res = GreedyScheduler::schedule(wf, PriorityPolicy::SPT, &dag);
                                } else if (alg_str == "exact_backtracking" || alg_str == "backtrack") {
                                    alg_name = "Exact Backtracking";
                                    long long lim = (safe_n > 14) ? std::min(bt_limit, 3000LL) : bt_limit;
                                    s_res = BacktrackScheduler::schedule(wf, lim, 1.5, &dag);
                                } else if (alg_str == "branch_and_bound" || alg_str == "bnb") {
                                    alg_name = "Branch and Bound";
                                    long long lim = (safe_n > 14) ? std::min(bt_limit, 5000LL) : bt_limit;
                                    s_res = BranchAndBoundScheduler::schedule(wf, lim, 2.0, &dag);
                                } else {
                                    continue;
                                }

                                std::string opt_status = s_res.status;
                                if (s_res.optimality_proven) {
                                    opt_status = "PROVEN_OPTIMAL";
                                }

                                json item;
                                item["num_tasks"] = safe_n;
                                item["num_workers"] = safe_m;
                                item["density"] = safe_d;
                                item["seed"] = run_seed;
                                item["algorithm"] = alg_name;
                                item["makespan"] = std::round(s_res.makespan * 100.0) / 100.0;
                                item["runtime_ms"] = std::round((s_res.runtime_us / 1000.0) * 100.0) / 100.0;
                                item["states_explored"] = s_res.states_explored;
                                item["states_pruned"] = (alg_name.find("Branch") != std::string::npos) ? json(s_res.states_pruned) : json(nullptr);
                                item["optimality_status"] = opt_status;
                                item["lower_bound"] = std::round(lb * 100.0) / 100.0;
                                results_arr.push_back(item);

                                auto& s = summary_map[alg_name];
                                s.count++;
                                s.total_runtime_ms += (s_res.runtime_us / 1000.0);
                                s.total_makespan += s_res.makespan;
                                if (opt_status.find("OPTIMAL") != std::string::npos) {
                                    s.optimal_count++;
                                }
                                if (s_res.optimality_proven) {
                                    s.proven_count++;
                                    size_stats[safe_n].proven++;
                                } else if (opt_status.find("LIMIT") != std::string::npos) {
                                    s.limit_reached_count++;
                                    size_stats[safe_n].limit++;
                                }
                                size_stats[safe_n].total++;
                                s.states_explored += s_res.states_explored;
                                s.states_pruned += s_res.states_pruned;
                            }
                        }
                    }
                }
            }

            auto end_time = std::chrono::steady_clock::now();
            double total_time_ms = std::chrono::duration<double, std::milli>(end_time - start_time).count();

            json summary_json = json::object();
            for (const auto& pair : summary_map) {
                const auto& s = pair.second;
                json sj;
                sj["count"] = s.count;
                sj["avg_runtime_ms"] = s.count > 0 ? std::round((s.total_runtime_ms / s.count) * 1000.0) / 1000.0 : 0.0;
                sj["avg_makespan"] = s.count > 0 ? std::round((s.total_makespan / s.count) * 100.0) / 100.0 : 0.0;
                sj["optimal_count"] = s.optimal_count;
                sj["proven_count"] = s.proven_count;
                sj["limit_reached_count"] = s.limit_reached_count;
                sj["total_states_explored"] = s.states_explored;
                sj["total_states_pruned"] = s.states_pruned;
                summary_json[pair.first] = sj;
            }

            json size_stats_json = json::object();
            for (const auto& pair : size_stats) {
                json sz_j;
                sz_j["total"] = pair.second.total;
                sz_j["proven_count"] = pair.second.proven;
                sz_j["limit_reached_count"] = pair.second.limit;
                size_stats_json[std::to_string(pair.first)] = sz_j;
            }
            summary_json["task_size_stats"] = size_stats_json;

            json resp;
            resp["results"] = results_arr;
            resp["total_runs"] = results_arr.size();
            resp["total_runtime_ms"] = std::round(total_time_ms * 1000.0) / 1000.0;
            resp["summary"] = summary_json;

            res.set_content(resp.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, e.what());
        }
    });

    // 11. List Sample Workflows
    svr.Get("/sample-workflows", [](const httplib::Request&, httplib::Response& res) {
        try {
            json samples = json::array();
            fs::path sample_dir = "sample_data";
            if (fs::exists(sample_dir) && fs::is_directory(sample_dir)) {
                for (const auto& entry : fs::directory_iterator(sample_dir)) {
                    if (entry.is_regular_file() && entry.path().extension() == ".json") {
                        std::string fname = entry.path().filename().string();
                        try {
                            std::ifstream f(entry.path());
                            json data = json::parse(f);
                            json s;
                            s["filename"] = fname;
                            s["workflow_id"] = get_field<std::string>(data, "workflow_id", fname);
                            s["name"] = get_field<std::string>(data, "name", fname);
                            s["tasks_count"] = data.contains("tasks") && data["tasks"].is_array() ? data["tasks"].size() : 0;
                            s["number_of_workers"] = get_field<int>(data, "number_of_workers", 2);
                            samples.push_back(s);
                        } catch (...) {
                            // Skip unparseable files
                        }
                    }
                }
            }
            // Sort samples by filename for stable display
            std::sort(samples.begin(), samples.end(), [](const json& a, const json& b) {
                return a["filename"].get<std::string>() < b["filename"].get<std::string>();
            });

            json resp;
            resp["samples"] = samples;
            res.set_content(resp.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 500, e.what());
        }
    });

    // 12. Load Specific Sample Workflow
    svr.Get(R"(/sample-workflows/([^/]+))", [](const httplib::Request& req, httplib::Response& res) {
        try {
            std::string filename = req.matches[1];
            fs::path safe_name = fs::path(filename).filename();
            if (safe_name.extension() != ".json") {
                safe_name += ".json";
            }

            fs::path full_path = fs::path("sample_data") / safe_name;
            if (!fs::exists(full_path)) {
                send_error(res, 404, "Sample workflow '" + filename + "' not found.");
                return;
            }

            std::ifstream f(full_path);
            if (!f.is_open()) {
                send_error(res, 500, "Could not open sample workflow file: " + full_path.string());
                return;
            }

            json data = json::parse(f);
            res.set_content(data.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, "Error parsing sample workflow: " + std::string(e.what()));
        }
    });

    // 13. Get Latest Agent Harness Trace
    svr.Get("/harness/latest-trace", [](const httplib::Request&, httplib::Response& res) {
        try {
            fs::path trace_path = "agent_harness/execution_trace.json";
            if (!fs::exists(trace_path)) {
                send_error(res, 404, "No execution trace found. Run the agent harness first.");
                return;
            }
            std::ifstream f(trace_path);
            if (!f.is_open()) {
                send_error(res, 500, "Could not open trace file.");
                return;
            }
            json data = json::parse(f);
            res.set_content(data.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 500, "Error reading trace: " + std::string(e.what()));
        }
    });

    // 14. Dispatch Live Agent Harness
    svr.Post("/harness/run", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            std::string provider = req_json.value("provider", "mock");
            std::string model = req_json.value("model", "");
            std::string api_key = req_json.value("api_key", "");
            if (api_key.empty() && provider != "mock") {
                api_key = EnvLoader::get_provider_key(provider);
            }
            std::string workflow_file = req_json.value("workflow", "agent_harness/sample_workflows/fullstack_ai_team.json");
            int workers = req_json.value("workers", 2);

            std::string runner_exe = "agent_harness_runner.exe";
            if (!fs::exists(runner_exe)) {
                runner_exe = "agent_harness/build/agent_harness_runner.exe";
            }
            if (!fs::exists(runner_exe)) {
                send_error(res, 500, "agent_harness_runner.exe not found on server.");
                return;
            }

            std::string cmd = runner_exe + " --workflow \"" + workflow_file + "\" --provider " + provider + " --workers " + std::to_string(workers);
            if (!model.empty()) {
                cmd += " --model \"" + model + "\"";
            }
            if (!api_key.empty()) {
                cmd += " --api-key \"" + api_key + "\"";
            }

            int exit_code = std::system(cmd.c_str());
            if (exit_code != 0) {
                send_error(res, 500, "Harness runner exited with error code " + std::to_string(exit_code));
                return;
            }

            fs::path trace_path = "agent_harness/execution_trace.json";
            if (!fs::exists(trace_path)) {
                send_error(res, 500, "Harness finished but execution_trace.json was not created.");
                return;
            }

            std::ifstream f(trace_path);
            json trace = json::parse(f);
            res.set_content(trace.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, "Error running agent harness: " + std::string(e.what()));
        }
    });

    // 15. Benchmark Comparison: Common Naive Flow vs DAA Optimized Scheduler
    svr.Post("/harness/compare", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            std::string provider = req_json.value("provider", "mock");
            std::string model = req_json.value("model", "");
            std::string api_key = req_json.value("api_key", "");
            if (api_key.empty() && provider != "mock") {
                api_key = EnvLoader::get_provider_key(provider);
            }
            std::string workflow_file = req_json.value("workflow", "agent_harness/sample_workflows/deep_research_analysis.json");
            int workers = req_json.value("workers", 2);
            std::string competitor = req_json.value("competitor", "fifo");

            std::string runner_exe = "agent_harness_runner.exe";
            if (!fs::exists(runner_exe)) {
                runner_exe = "agent_harness/build/agent_harness_runner.exe";
            }
            if (!fs::exists(runner_exe)) {
                send_error(res, 500, "agent_harness_runner.exe not found on server.");
                return;
            }

            std::string cmd = runner_exe + " --workflow \"" + workflow_file + "\" --provider " + provider + " --workers " + std::to_string(workers) + " --compare " + competitor;
            if (!model.empty()) {
                cmd += " --model \"" + model + "\"";
            }
            if (!api_key.empty()) {
                cmd += " --api-key \"" + api_key + "\"";
            }

            int exit_code = std::system(cmd.c_str());
            if (exit_code != 0) {
                send_error(res, 500, "Comparison runner exited with error code " + std::to_string(exit_code));
                return;
            }

            fs::path comp_path = "agent_harness/comparison_result.json";
            if (!fs::exists(comp_path)) {
                send_error(res, 500, "Comparison finished but comparison_result.json was not created.");
                return;
            }

            std::ifstream f(comp_path);
            json comp_data = json::parse(f);
            res.set_content(comp_data.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, "Error running comparison: " + std::string(e.what()));
        }
    });

    // 16. Get Latest Comparison Result
    svr.Get("/harness/latest-comparison", [](const httplib::Request&, httplib::Response& res) {
        try {
            fs::path comp_path = "agent_harness/comparison_result.json";
            if (!fs::exists(comp_path)) {
                send_error(res, 404, "No comparison trace found. Run comparison first.");
                return;
            }
            std::ifstream f(comp_path);
            if (!f.is_open()) {
                send_error(res, 500, "Could not open comparison file.");
                return;
            }
            json data = json::parse(f);
            res.set_content(data.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 500, "Error reading comparison: " + std::string(e.what()));
        }
    });

    // 17. Launch Visible External Terminal Running Exact CLI Command
    svr.Post("/harness/open-terminal", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json req_json = json::parse(req.body);
            std::string provider = req_json.value("provider", "mock");
            std::string model = req_json.value("model", "");
            std::string api_key = req_json.value("api_key", "");
            if (api_key.empty() && provider != "mock") {
                api_key = EnvLoader::get_provider_key(provider);
            }
            std::string workflow_file = req_json.value("workflow", "agent_harness/sample_workflows/deep_research_analysis.json");
            int workers = req_json.value("workers", 2);
            bool compare = req_json.value("compare", true);
            std::string competitor = req_json.value("competitor", "fifo");

            std::string runner_exe = ".\\agent_harness_runner.exe";
            std::string cmd = runner_exe + " --workflow \"" + workflow_file + "\" --provider " + provider + " --workers " + std::to_string(workers);
            if (compare) {
                cmd += " --compare " + competitor;
            }
            if (!model.empty()) {
                cmd += " --model \"" + model + "\"";
            }
            if (!api_key.empty()) {
                cmd += " --api-key \"" + api_key + "\"";
            }

            std::string sys_cmd = "cmd.exe /c start powershell.exe -NoExit -Command \"Write-Host '===================================================' -ForegroundColor Cyan; Write-Host '  LAUNCHING C++ AGENT HARNESS VIA WEB DASHBOARD' -ForegroundColor Cyan; Write-Host '===================================================' -ForegroundColor Cyan; " + cmd + "\"";
            std::system(sys_cmd.c_str());

            json resp = {
                {"status", "launched"},
                {"command", cmd}
            };
            res.set_content(resp.dump(), "application/json");
        } catch (const std::exception& e) {
            send_error(res, 400, "Error spawning terminal: " + std::string(e.what()));
        }
    });

    std::cout << "===================================================================\n";
    std::cout << "    AI Agent Workflow Scheduler - C++17 REST API Server\n";
    std::cout << "===================================================================\n";
    std::cout << "Listening on http://" << host << ":" << port << "\n";
    std::cout << "Hand-crafted algorithms running directly in native C++17.\n";
    std::cout << "Press Ctrl+C to terminate server.\n\n";

    svr.listen(host, port);
}

#ifndef NO_SERVER_MAIN
int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    int port = 8000;

    if (argc >= 2) host = argv[1];
    if (argc >= 3) port = std::atoi(argv[2]);

    start_scheduler_server(host, port);
    return 0;
}
#endif
