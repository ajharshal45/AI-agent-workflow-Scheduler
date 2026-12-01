#include <iostream>
#include <cassert>
#include <cmath>
#include <vector>
#include <string>
#include <iomanip>
#include <random>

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
#include "token_tracker.hpp"
#include "cost_optimizer.hpp"
#include <stdexcept>

struct TestFailureRecord {
    std::string test_name;
    std::string message;
};

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::string fail_msg = std::string(msg) + " at " + __FILE__ + ":" + std::to_string(__LINE__); \
            std::cerr << "FAILED ASSERTION: " << fail_msg << std::endl; \
            throw std::runtime_error(fail_msg); \
        } \
    } while (0)

void test_kahn_topological_sort() {
    std::cout << "[TEST] Running Kahn's Algorithm tests (chain, parallel, diamond, cycle)...\n";

    // 1. Chain: A -> B -> C -> D
    {
        std::vector<Task> tasks = {
            {"A", "A", 2.0, {}, 0, "c", 0},
            {"B", "B", 3.0, {"A"}, 0, "c", 1},
            {"C", "C", 4.0, {"B"}, 0, "c", 2},
            {"D", "D", 1.0, {"C"}, 0, "c", 3}
        };
        DAG dag(tasks);
        TopoResult res = TopoSort::kahn_sort(dag);
        TEST_ASSERT(res.valid, "Chain DAG must be valid");
        TEST_ASSERT(res.order.size() == 4, "Chain DAG order size must be 4");
        TEST_ASSERT(res.order[0] == "A" && res.order[1] == "B" && res.order[2] == "C" && res.order[3] == "D",
                    "Chain must be strictly A, B, C, D");
    }

    // 2. Parallel: A, B, C
    {
        std::vector<Task> tasks = {
            {"A", "A", 2.0, {}, 0, "c", 0},
            {"B", "B", 3.0, {}, 0, "c", 1},
            {"C", "C", 4.0, {}, 0, "c", 2}
        };
        DAG dag(tasks);
        TopoResult res = TopoSort::kahn_sort(dag);
        TEST_ASSERT(res.valid, "Parallel DAG must be valid");
        TEST_ASSERT(res.order.size() == 3, "Parallel DAG order size must be 3");
    }

    // 3. Diamond: A -> B, A -> C, B -> D, C -> D
    {
        std::vector<Task> tasks = {
            {"A", "A", 2.0, {}, 0, "c", 0},
            {"B", "B", 3.0, {"A"}, 0, "c", 1},
            {"C", "C", 4.0, {"A"}, 0, "c", 2},
            {"D", "D", 1.0, {"B", "C"}, 0, "c", 3}
        };
        DAG dag(tasks);
        TopoResult res = TopoSort::kahn_sort(dag);
        TEST_ASSERT(res.valid, "Diamond DAG must be valid");
        TEST_ASSERT(res.order.front() == "A", "A must be first in diamond");
        TEST_ASSERT(res.order.back() == "D", "D must be last in diamond");
    }

    // 4. Cycle rejection: A -> B -> C -> A
    {
        std::vector<Task> tasks = {
            {"A", "A", 2.0, {"C"}, 0, "c", 0},
            {"B", "B", 3.0, {"A"}, 0, "c", 1},
            {"C", "C", 4.0, {"B"}, 0, "c", 2}
        };
        DAG dag(tasks);
        TopoResult res = TopoSort::kahn_sort(dag);
        TEST_ASSERT(!res.valid, "Cycle must be rejected by Kahn's algorithm");
        TEST_ASSERT(res.order.empty(), "Cycle must produce empty order on failure");

        CycleResult cres = CycleDetector::detect_cycle(dag);
        TEST_ASSERT(cres.has_cycle, "CycleDetector must find cycle");
        TEST_ASSERT(!cres.cycle_path.empty(), "Cycle path must not be empty");
    }

    std::cout << "  -> Kahn topological sort & cycle tests PASSED.\n";
}

void test_validator() {
    std::cout << "[TEST] Running Validator tests (missing dep, duplicate id, self-dependency, non-positive dur)...\n";

    // 1. Missing dependency
    {
        Workflow wf;
        wf.number_of_workers = 2;
        wf.tasks = {
            {"T1", "T1", 5.0, {"NON_EXISTENT"}, 0, "c", 0}
        };
        ValidationResult res = Validator::validate(wf);
        TEST_ASSERT(!res.valid, "Missing dependency must fail validation");
    }

    // 2. Duplicate task IDs
    {
        Workflow wf;
        wf.number_of_workers = 2;
        wf.tasks = {
            {"T1", "T1", 5.0, {}, 0, "c", 0},
            {"T1", "T1 clone", 3.0, {}, 0, "c", 1}
        };
        ValidationResult res = Validator::validate(wf);
        TEST_ASSERT(!res.valid, "Duplicate ID must fail validation");
    }

    // 3. Self-dependency
    {
        Workflow wf;
        wf.number_of_workers = 2;
        wf.tasks = {
            {"T1", "T1", 5.0, {"T1"}, 0, "c", 0}
        };
        ValidationResult res = Validator::validate(wf);
        TEST_ASSERT(!res.valid, "Self-dependency must fail validation");
    }

    // 4. Non-positive duration
    {
        Workflow wf;
        wf.number_of_workers = 2;
        wf.tasks = {
            {"T1", "T1", 0.0, {}, 0, "c", 0}
        };
        ValidationResult res = Validator::validate(wf);
        TEST_ASSERT(!res.valid, "Zero duration must fail validation");

        wf.tasks[0].duration = -5.0;
        ValidationResult res2 = Validator::validate(wf);
        TEST_ASSERT(!res2.valid, "Negative duration must fail validation");
    }

    // 5. Worker count < 1
    {
        Workflow wf;
        wf.number_of_workers = 0;
        wf.tasks = {
            {"T1", "T1", 5.0, {}, 0, "c", 0}
        };
        ValidationResult res = Validator::validate(wf);
        TEST_ASSERT(!res.valid, "Worker count < 1 must fail validation");
    }

    std::cout << "  -> Validator tests PASSED.\n";
}

void test_critical_path_research_workflow() {
    std::cout << "[TEST] Running Critical Path test on sample_data/research_workflow.json...\n";

    Workflow wf = WorkflowReader::read_from_file("sample_data/research_workflow.json");
    DAG dag(wf.tasks);
    CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);

    TEST_ASSERT(cp_res.valid, "CPM analysis must succeed on research_workflow.json");

    // Project duration must be 30.0
    TEST_ASSERT(std::abs(cp_res.project_duration - 30.0) < 1e-9,
                "Research workflow duration must be 30.0 (got " + std::to_string(cp_res.project_duration) + ")");

    // Critical path sequence: T2, T3, T4, T5
    std::vector<std::string> expected_path = {"T2", "T3", "T4", "T5"};
    TEST_ASSERT(cp_res.critical_path == expected_path,
                "Critical path must be T2 -> T3 -> T4 -> T5");

    // T1 slack must be 3.0
    TEST_ASSERT(cp_res.task_metrics.count("T1") > 0, "TaskMetrics must contain T1");
    double t1_slack = cp_res.task_metrics["T1"].slack;
    TEST_ASSERT(std::abs(t1_slack - 3.0) < 1e-9,
                "T1 slack must be 3.0 (got " + std::to_string(t1_slack) + ")");

    std::cout << "  -> Critical path test on research_workflow.json PASSED (Duration 30.0, Path T2->T3->T4->T5, T1 Slack 3.0).\n";
}

void test_schedule_checker() {
    std::cout << "[TEST] Running Schedule Validity Checker tests...\n";

    Workflow wf = WorkflowReader::read_from_file("sample_data/research_workflow.json");
    DAG dag(wf.tasks);

    ScheduleResult sched = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
    std::string err;
    TEST_ASSERT(ScheduleChecker::verify(dag, wf.number_of_workers, sched, err),
                "Greedy schedule must pass schedule checker: " + err);

    // Corrupt schedule: make a task start before its predecessor finishes
    ScheduleResult bad_sched = sched;
    for (auto& st : bad_sched.tasks) {
        if (st.task_id == "T3") {
            st.start_time = 0.0; // T3 depends on T1 (finishes at 5) and T2 (finishes at 8)
            st.finish_time = st.duration;
        }
    }
    TEST_ASSERT(!ScheduleChecker::verify(dag, wf.number_of_workers, bad_sched, err),
                "Checker must detect predecessor violation");

    // Corrupt schedule: overlap two tasks on worker 1
    ScheduleResult overlap_sched = sched;
    if (overlap_sched.tasks.size() >= 2) {
        overlap_sched.tasks[1].worker_index = overlap_sched.tasks[0].worker_index;
        overlap_sched.tasks[1].start_time = overlap_sched.tasks[0].start_time;
        overlap_sched.tasks[1].finish_time = overlap_sched.tasks[1].start_time + overlap_sched.tasks[1].duration;
    }
    TEST_ASSERT(!ScheduleChecker::verify(dag, wf.number_of_workers, overlap_sched, err),
                "Checker must detect worker overlap violation");

    std::cout << "  -> Schedule validity checker tests PASSED.\n";
}

void test_search_limits() {
    std::cout << "[TEST] Running Search Limit tests (max_states = 5)...\n";

    Workflow wf = RandomDAGGenerator::generate(12, 0.2, 2, 2.0, 10.0, 9999);
    DAG dag(wf.tasks);

    ScheduleResult res = BacktrackScheduler::schedule(wf, 5, 5.0, &dag);
    TEST_ASSERT(!res.optimality_proven, "When max_states=5, optimality_proven must be false");
    TEST_ASSERT(res.status == "SEARCH_LIMIT_REACHED", "Status must be SEARCH_LIMIT_REACHED");

    std::cout << "  -> Search limit test PASSED.\n";
}

void test_randomized_cross_check_and_bnb_pruning() {
    std::cout << "[TEST] Running Randomized Cross-Check on >= 200 random small DAGs (<= 9 tasks)...\n";

    const int TOTAL_RANDOM_RUNS = 200;
    int bnb_fewer_or_equal_states_count = 0;

    for (int i = 0; i < TOTAL_RANDOM_RUNS; ++i) {
        int n = 4 + (i % 6); // 4..9 tasks
        int m = 2 + (i % 2); // 2..3 workers
        double density = (i % 3 == 0) ? 0.2 : (i % 3 == 1 ? 0.4 : 0.6);
        unsigned int seed = 12345 + i * 37;

        Workflow wf = RandomDAGGenerator::generate(n, density, m, 1.0, 10.0, seed);
        DAG dag(wf.tasks);

        CriticalPathResult cp_res = CriticalPathAnalyzer::analyze(dag);
        double cp = cp_res.project_duration;
        double sum_d = 0.0;
        for (const auto& t : wf.tasks) sum_d += t.duration;
        double lower_bound = std::max(cp, std::ceil(sum_d / m));

        // Run Backtracking, B&B, and Greedy
        ScheduleResult res_greedy = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
        ScheduleResult res_bt = BacktrackScheduler::schedule(wf, 50000, 2.0, &dag);
        ScheduleResult res_bnb = BranchAndBoundScheduler::schedule(wf, 50000, 2.0, &dag);

        // Verify valid schedules
        std::string err;
        TEST_ASSERT(ScheduleChecker::verify(dag, m, res_greedy, err), "Greedy schedule invalid: " + err);
        TEST_ASSERT(ScheduleChecker::verify(dag, m, res_bt, err), "Backtracking schedule invalid: " + err);
        TEST_ASSERT(ScheduleChecker::verify(dag, m, res_bnb, err), "B&B schedule invalid: " + err);


        // Both exact algorithms must find the exact same makespan
        TEST_ASSERT(std::abs(res_bt.makespan - res_bnb.makespan) < 1e-9,
                    "Exact makespan mismatch! Backtrack=" + std::to_string(res_bt.makespan) +
                    " vs B&B=" + std::to_string(res_bnb.makespan) + " on instance " + std::to_string(i));

        // Greedy >= exact makespan >= lower_bound
        TEST_ASSERT(res_greedy.makespan >= res_bnb.makespan - 1e-9,
                    "Greedy makespan cannot be strictly better than exact makespan");
        TEST_ASSERT(res_bnb.makespan >= (lower_bound - 1e-9) || res_bnb.makespan >= (std::max(cp, sum_d / m) - 1e-9),
                    "Exact makespan cannot be less than theoretical lower bound");

        // B&B explores <= states than plain backtracking on the same instance
        TEST_ASSERT(res_bnb.states_explored <= res_bt.states_explored,
                    "B&B must explore <= states than backtracking (B&B: " +
                    std::to_string(res_bnb.states_explored) + " vs BT: " + std::to_string(res_bt.states_explored) + ")");

        if (res_bnb.states_explored <= res_bt.states_explored) {
            bnb_fewer_or_equal_states_count++;
        }
    }

    TEST_ASSERT(bnb_fewer_or_equal_states_count == TOTAL_RANDOM_RUNS, "All runs satisfied B&B <= BT states");
    std::cout << "  -> 200/200 Randomized cross-checks PASSED: Backtrack == B&B makespan, B&B states <= BT states, Greedy >= Optimal.\n";
}

void test_greedy_suboptimal_instance() {
    std::cout << "[TEST] Running Greedy Suboptimal Instance verification (sample_data/greedy_suboptimal.json)...\n";

    Workflow wf = WorkflowReader::read_from_file("sample_data/greedy_suboptimal.json");
    DAG dag(wf.tasks);

    ScheduleResult sched_cp = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
    ScheduleResult sched_lpt = GreedyScheduler::schedule(wf, PriorityPolicy::LPT, &dag);
    ScheduleResult sched_bnb = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag);

    std::cout << "  [Measured Numbers on sample_data/greedy_suboptimal.json]:\n";
    std::cout << "    Greedy (Critical Path): " << sched_cp.makespan << "\n";
    std::cout << "    Greedy (LPT):           " << sched_lpt.makespan << "\n";
    std::cout << "    Branch and Bound (Opt): " << sched_bnb.makespan << "\n";

    // Requirement: verify that B&B gives 9
    TEST_ASSERT(std::abs(sched_bnb.makespan - 9.0) < 1e-9,
                "B&B must give makespan 9 on greedy_suboptimal.json (got " + std::to_string(sched_bnb.makespan) + ")");

    std::cout << "  -> Greedy suboptimal test PASSED (B&B proven optimal = 9.0).\n";
}

void test_graham_anomaly() {
    std::cout << "[TEST] Running Complete Graham's List Scheduling Anomaly Suite (All 4 Cases)...\n";

    // Baseline: m=3 gives 12.0 under LIST policy
    Workflow wf_base = WorkflowReader::read_from_file("sample_data/graham_anomaly.json");
    wf_base.number_of_workers = 3;
    DAG dag_base(wf_base.tasks);
    ScheduleResult sched_base = GreedyScheduler::schedule(wf_base, PriorityPolicy::LIST, &dag_base);
    ScheduleResult bnb_base = BranchAndBoundScheduler::schedule(wf_base, 50000, 5.0, &dag_base);

    TEST_ASSERT(std::abs(sched_base.makespan - 12.0) < 1e-9,
                "Baseline Graham anomaly m=3 must give 12.0 (got " + std::to_string(sched_base.makespan) + ")");
    TEST_ASSERT(std::abs(bnb_base.makespan - 12.0) < 1e-9,
                "B&B on Baseline m=3 must give exactly 12.0 (got " + std::to_string(bnb_base.makespan) + ")");
    TEST_ASSERT(bnb_base.optimality_proven,
                "B&B on Baseline m=3 must be proven optimal");

    // Case 1: Adding workers (m=4 increases LIST makespan to 15.0)
    Workflow wf_c1 = wf_base;
    wf_c1.number_of_workers = 4;
    DAG dag_c1(wf_c1.tasks);
    ScheduleResult sched_c1 = GreedyScheduler::schedule(wf_c1, PriorityPolicy::LIST, &dag_c1);
    ScheduleResult bnb_c1 = BranchAndBoundScheduler::schedule(wf_c1, 50000, 5.0, &dag_c1);

    std::cout << "  [Case 1 - Adding Workers]:\n";
    std::cout << "    m=3 (LIST): " << sched_base.makespan << "s | m=4 (LIST): " << sched_c1.makespan << "s (Expected: 15.0s)\n";
    std::cout << "    B&B Optimal m=4: " << bnb_c1.makespan << "s (Proven Optimal: " << (bnb_c1.optimality_proven ? "YES" : "NO") << ")\n";
    TEST_ASSERT(std::abs(sched_c1.makespan - 15.0) < 1e-9, "Case 1 m=4 must give 15.0");
    TEST_ASSERT(sched_c1.makespan > sched_base.makespan, "Anomaly 1: m=4 must be worse than m=3");
    TEST_ASSERT(std::abs(bnb_c1.makespan - 12.0) < 1e-9, "B&B on Case 1 (m=4) must give exactly 12.0 (got " + std::to_string(bnb_c1.makespan) + ")");
    TEST_ASSERT(bnb_c1.optimality_proven, "B&B on Case 1 (m=4) must be proven optimal");

    // Case 2: Shortening durations by 1 (m=3 increases LIST makespan to 13.0)
    Workflow wf_c2 = WorkflowReader::read_from_file("sample_data/graham_reduced_durations.json");
    wf_c2.number_of_workers = 3;
    DAG dag_c2(wf_c2.tasks);
    ScheduleResult sched_c2 = GreedyScheduler::schedule(wf_c2, PriorityPolicy::LIST, &dag_c2);
    ScheduleResult bnb_c2 = BranchAndBoundScheduler::schedule(wf_c2, 50000, 5.0, &dag_c2);

    std::cout << "  [Case 2 - Reduced Durations]:\n";
    std::cout << "    m=3 (LIST): " << sched_c2.makespan << "s (Expected: 13.0s) | B&B Optimal: " << bnb_c2.makespan << "s (Proven Optimal: " << (bnb_c2.optimality_proven ? "YES" : "NO") << ")\n";
    TEST_ASSERT(std::abs(sched_c2.makespan - 13.0) < 1e-9, "Case 2 reduced durations must give 13.0");
    TEST_ASSERT(sched_c2.makespan > sched_base.makespan, "Anomaly 2: reduced durations must give > 12.0");
    TEST_ASSERT(std::abs(bnb_c2.makespan - 10.0) < 1e-9, "B&B on Case 2 must give exactly 10.0 (got " + std::to_string(bnb_c2.makespan) + ")");
    TEST_ASSERT(bnb_c2.optimality_proven, "B&B on Case 2 must be proven optimal");

    // Case 3: Removing precedence edges from T4 (m=3 increases LIST makespan to 16.0)
    Workflow wf_c3 = WorkflowReader::read_from_file("sample_data/graham_removed_edges.json");
    wf_c3.number_of_workers = 3;
    DAG dag_c3(wf_c3.tasks);
    ScheduleResult sched_c3 = GreedyScheduler::schedule(wf_c3, PriorityPolicy::LIST, &dag_c3);
    ScheduleResult bnb_c3 = BranchAndBoundScheduler::schedule(wf_c3, 50000, 5.0, &dag_c3);

    std::cout << "  [Case 3 - Removed Precedence Edges]:\n";
    std::cout << "    m=3 (LIST): " << sched_c3.makespan << "s (Expected: 16.0s) | B&B Optimal: " << bnb_c3.makespan << "s (Proven Optimal: " << (bnb_c3.optimality_proven ? "YES" : "NO") << ")\n";
    TEST_ASSERT(std::abs(sched_c3.makespan - 16.0) < 1e-9, "Case 3 removed edges must give 16.0");
    TEST_ASSERT(sched_c3.makespan > sched_base.makespan, "Anomaly 3: removed edges must give > 12.0");
    TEST_ASSERT(std::abs(bnb_c3.makespan - 12.0) < 1e-9, "B&B on Case 3 must give exactly 12.0 (got " + std::to_string(bnb_c3.makespan) + ")");
    TEST_ASSERT(bnb_c3.optimality_proven, "B&B on Case 3 must be proven optimal");

    // Case 4: Permuting list order (m=3 increases LIST makespan to 14.0)
    Workflow wf_c4 = WorkflowReader::read_from_file("sample_data/graham_reordered_list.json");
    wf_c4.number_of_workers = 3;
    DAG dag_c4(wf_c4.tasks);
    ScheduleResult sched_c4 = GreedyScheduler::schedule(wf_c4, PriorityPolicy::LIST, &dag_c4);
    ScheduleResult bnb_c4 = BranchAndBoundScheduler::schedule(wf_c4, 50000, 5.0, &dag_c4);

    std::cout << "  [Case 4 - Permuted List Order]:\n";
    std::cout << "    m=3 (LIST): " << sched_c4.makespan << "s (Expected: 14.0s) | B&B Optimal: " << bnb_c4.makespan << "s (Proven Optimal: " << (bnb_c4.optimality_proven ? "YES" : "NO") << ")\n";
    TEST_ASSERT(std::abs(sched_c4.makespan - 14.0) < 1e-9, "Case 4 permuted order must give 14.0");
    TEST_ASSERT(sched_c4.makespan > sched_base.makespan, "Anomaly 4: permuted order must give > 12.0");
    TEST_ASSERT(std::abs(bnb_c4.makespan - 12.0) < 1e-9, "B&B on Case 4 must give exactly 12.0 (got " + std::to_string(bnb_c4.makespan) + ")");
    TEST_ASSERT(bnb_c4.optimality_proven, "B&B on Case 4 must be proven optimal");

    std::cout << "  -> All 4 Graham 1966 Anomaly tests PASSED (Greedy worsened, B&B exact optimal proven).\n";
}

void test_regression_known_makespans() {
    std::cout << "[TEST] Running Regression Guard for Known Makespans (m = 1, 2, 3, 4)...\n";

    // 1. diamond under CRITICAL_PATH: 20, 15, 15, 15
    {
        Workflow wf = WorkflowReader::read_from_file("sample_data/diamond_workflow.json");
        std::vector<double> expected = {20.0, 15.0, 15.0, 15.0};
        for (int m = 1; m <= 4; ++m) {
            wf.number_of_workers = m;
            DAG dag(wf.tasks);
            ScheduleResult res = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
            TEST_ASSERT(std::abs(res.makespan - expected[m - 1]) < 1e-9,
                        "diamond m=" + std::to_string(m) + " expected " + std::to_string(expected[m - 1]) + " got " + std::to_string(res.makespan));
        }
    }

    // 2. contention under CRITICAL_PATH: 31, 18, 16, 13
    {
        Workflow wf = WorkflowReader::read_from_file("sample_data/contention_workflow.json");
        std::vector<double> expected = {31.0, 18.0, 16.0, 13.0};
        for (int m = 1; m <= 4; ++m) {
            wf.number_of_workers = m;
            DAG dag(wf.tasks);
            ScheduleResult res = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
            TEST_ASSERT(std::abs(res.makespan - expected[m - 1]) < 1e-9,
                        "contention m=" + std::to_string(m) + " expected " + std::to_string(expected[m - 1]) + " got " + std::to_string(res.makespan));
        }
    }

    // 3. parallel under LPT: 33, 17, 11, 9
    {
        Workflow wf = WorkflowReader::read_from_file("sample_data/parallel_workflow.json");
        std::vector<double> expected = {33.0, 17.0, 11.0, 9.0};
        for (int m = 1; m <= 4; ++m) {
            wf.number_of_workers = m;
            DAG dag(wf.tasks);
            ScheduleResult res = GreedyScheduler::schedule(wf, PriorityPolicy::LPT, &dag);
            TEST_ASSERT(std::abs(res.makespan - expected[m - 1]) < 1e-9,
                        "parallel LPT m=" + std::to_string(m) + " expected " + std::to_string(expected[m - 1]) + " got " + std::to_string(res.makespan));
        }
    }

    // 4. graham_anomaly under CRITICAL_PATH: 34, 18, 12, 12
    {
        Workflow wf = WorkflowReader::read_from_file("sample_data/graham_anomaly.json");
        std::vector<double> expected = {34.0, 18.0, 12.0, 12.0};
        for (int m = 1; m <= 4; ++m) {
            wf.number_of_workers = m;
            DAG dag(wf.tasks);
            ScheduleResult res = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
            TEST_ASSERT(std::abs(res.makespan - expected[m - 1]) < 1e-9,
                        "graham_anomaly CP m=" + std::to_string(m) + " expected " + std::to_string(expected[m - 1]) + " got " + std::to_string(res.makespan));
        }
    }

    // 5. research under CRITICAL_PATH: 35, 30, 30, 30
    {
        Workflow wf = WorkflowReader::read_from_file("sample_data/research_workflow.json");
        std::vector<double> expected = {35.0, 30.0, 30.0, 30.0};
        for (int m = 1; m <= 4; ++m) {
            wf.number_of_workers = m;
            DAG dag(wf.tasks);
            ScheduleResult res = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);
            TEST_ASSERT(std::abs(res.makespan - expected[m - 1]) < 1e-9,
                        "research CP m=" + std::to_string(m) + " expected " + std::to_string(expected[m - 1]) + " got " + std::to_string(res.makespan));
        }
    }

    std::cout << "  -> Regression guard PASSED for all 5 workflows across m=1,2,3,4.\n";
}

void test_json_null_handling() {
    std::cout << "[TEST] Running JSON Parser Null-Safety and Absent Fields Test...\n";

    std::string json_with_nulls = R"({
        "workflow_id": null,
        "name": null,
        "number_of_workers": null,
        "tasks": [
            {
                "task_id": "T1",
                "name": null,
                "duration": null,
                "priority": null,
                "task_type": null,
                "dependencies": []
            },
            {
                "task_id": "T2",
                "dependencies": ["T1"]
            }
        ]
    })";

    Workflow wf = WorkflowReader::parse_json(json_with_nulls);
    TEST_ASSERT(!wf.workflow_id.empty(), "Workflow ID should default to a valid string");
    TEST_ASSERT(wf.number_of_workers >= 1, "Workers should default to >= 1");
    TEST_ASSERT(wf.tasks.size() == 2, "Tasks count should be 2");
    TEST_ASSERT(wf.tasks[0].task_id == "T1", "Task 1 ID must be T1");
    TEST_ASSERT(wf.tasks[0].priority == 0, "Null priority should default to 0");
    TEST_ASSERT(wf.tasks[0].duration == 1.0, "Null duration should default to 1.0");

    DAG dag(wf.tasks);
    ScheduleResult res = GreedyScheduler::schedule(wf, PriorityPolicy::FIFO, &dag);
    TEST_ASSERT(res.makespan > 0.0, "Schedule must compute successfully for null-filled workflow");

    std::cout << "  -> JSON Null-Safety Test PASSED.\n";
}

void test_task3_llm_slots_and_serial_sgs() {
    std::cout << "[TEST] Running Task 3 LLM-slot, Serial SGS, LFT/MINSLK, and Skip-Case Tests...\n";

    // 1. Validator tests for K
    {
        Workflow wf_k0;
        wf_k0.workflow_id = "test_k0";
        wf_k0.number_of_workers = 2;
        wf_k0.k_llm_slots = 0;
        wf_k0.tasks.push_back({"T1", "T1", 2.0, {}, 0, "default", 0, false});
        ValidationResult res_k0 = Validator::validate(wf_k0);
        TEST_ASSERT(!res_k0.valid, "Validator must reject k_llm_slots = 0");

        Workflow wf_k_neg = wf_k0;
        wf_k_neg.k_llm_slots = -1;
        ValidationResult res_neg = Validator::validate(wf_k_neg);
        TEST_ASSERT(!res_neg.valid, "Validator must reject negative k_llm_slots");

        Workflow wf_k_warn = wf_k0;
        wf_k_warn.k_llm_slots = 4; // K=4 > W=2
        ValidationResult res_warn = Validator::validate(wf_k_warn);
        TEST_ASSERT(res_warn.valid, "Validator must accept K > W");
        TEST_ASSERT(!res_warn.warnings.empty(), "Validator must generate a non-binding warning when K > W");

        Workflow wf_k_warn_eq = wf_k0;
        wf_k_warn_eq.k_llm_slots = 2; // K=W=2
        ValidationResult res_warn_eq = Validator::validate(wf_k_warn_eq);
        TEST_ASSERT(res_warn_eq.valid, "Validator must accept K == W");
        TEST_ASSERT(!res_warn_eq.warnings.empty(), "Validator must generate a non-binding warning when K == W");
    }

    // 2. Blocked-LLM-task skip case
    // Worker 1 starts high-priority LLM Task A.
    // Task B is high-priority LLM task, but K=1 slots are occupied.
    // Task C is non-LLM task and MUST be scheduled on idle Worker 2 at t=0 without waiting for Task B.
    {
        Workflow wf_skip;
        wf_skip.workflow_id = "skip_case";
        wf_skip.number_of_workers = 2;
        wf_skip.k_llm_slots = 1;
        wf_skip.tasks = {
            {"TaskA", "LLM Task A", 10.0, {}, 10, "llm", 0, true},
            {"TaskB", "LLM Task B", 5.0,  {}, 8,  "llm", 1, true},
            {"TaskC", "Non-LLM Task C", 3.0, {}, 5, "compute", 2, false}
        };

        DAG dag(wf_skip.tasks);
        ScheduleResult res_skip = GreedyScheduler::schedule(wf_skip, PriorityPolicy::LIST, &dag);

        double start_c = -1.0;
        double start_b = -1.0;
        for (const auto& st : res_skip.tasks) {
            if (st.task_id == "TaskC") start_c = st.start_time;
            if (st.task_id == "TaskB") start_b = st.start_time;
        }

        TEST_ASSERT(std::abs(start_c - 0.0) < 1e-9,
                    "Task C (non-LLM) must start at t=0 on Worker 2 while Task B is blocked by LLM slot limit");
        TEST_ASSERT(start_b >= 10.0 - 1e-9,
                    "Task B (LLM) must wait until Task A completes and releases slot at t=10");
        std::string err;
        TEST_ASSERT(ScheduleChecker::verify(dag, wf_skip.number_of_workers, res_skip, err, wf_skip.k_llm_slots),
                    "ScheduleChecker must verify skip-case schedule without resource violations");
    }

    // 3. Hand-computed expectations on research_pipeline_llm.json for K=1, 2, 4
    //
    // Workflow structure (W=2):
    // wiki1(d=2, non-LLM), wiki2(d=2, non-LLM), arxiv1(d=3, non-LLM), arxiv2(d=3, non-LLM)
    // sum1(d=4, LLM, dep: wiki1), sum2(d=4, LLM, dep: wiki2),
    // sum3(d=5, LLM, dep: arxiv1), sum4(d=5, LLM, dep: arxiv2)
    // merge(d=4, LLM, dep: sum1..4) -> write(d=6, non-LLM) -> review(d=3, LLM)
    //
    // Under CRITICAL_PATH:
    // [0, 3]: arxiv1 and arxiv2 run on W1, W2.
    // [3, 5]: wiki1 and wiki2 run on W1, W2.
    // At t=5, all 4 sum tasks become ready: sum3, sum4 (d=5), sum1, sum2 (d=4).
    //
    // Case K=1:
    // Only 1 LLM task runs at a time:
    //   sum3: [5, 10]
    //   sum4: [10, 15]
    //   sum1: [15, 19]
    //   sum2: [19, 23]
    //   merge: [23, 27]
    //   write: [27, 33]
    //   review: [33, 36]
    // Expected makespan = 36.0.
    //
    // Case K=2:
    // 2 LLM tasks run concurrently:
    //   sum3 on W1 [5, 10], sum4 on W2 [5, 10]
    //   sum1 on W1 [10, 14], sum2 on W2 [10, 14]
    //   merge on W1 [14, 18]
    //   write on W1 [18, 24]
    //   review on W1 [24, 27]
    // Expected makespan = 27.0.
    //
    // Case K=4:
    // Since W=2, at most 2 workers exist. LLM slots >= 2 do not constrain beyond worker capacity.
    // Expected makespan = 27.0.
    {
        Workflow wf_base = WorkflowReader::read_from_file("sample_data/research_pipeline_llm.json");
        DAG dag(wf_base.tasks);
        std::string err;

        // Run K=1 heuristic regression test (W=2)
        // greedy gives 36; a better schedule with 33 exists (to be proven by the exact solver in Task 4)
        Workflow wf_k1 = wf_base;
        wf_k1.k_llm_slots = 1;
        ScheduleResult res_k1 = GreedyScheduler::schedule(wf_k1, PriorityPolicy::CRITICAL_PATH, &dag);
        TEST_ASSERT(std::abs(res_k1.makespan - 36.0) < 1e-9,
                    "research_pipeline_llm with K=1 heuristic regression value must be 36.0");
        TEST_ASSERT(ScheduleChecker::verify(dag, wf_k1.number_of_workers, res_k1, err, wf_k1.k_llm_slots),
                    "ScheduleChecker must pass for K=1");

        // Verify pairwise: with K=1, no two LLM tasks ever overlap
        for (size_t i = 0; i < res_k1.tasks.size(); ++i) {
            for (size_t j = i + 1; j < res_k1.tasks.size(); ++j) {
                if (res_k1.tasks[i].uses_llm && res_k1.tasks[j].uses_llm) {
                    bool overlap = (res_k1.tasks[i].start_time < res_k1.tasks[j].finish_time - 1e-9) &&
                                   (res_k1.tasks[j].start_time < res_k1.tasks[i].finish_time - 1e-9);
                    TEST_ASSERT(!overlap, "With K=1, no two LLM tasks may overlap in time");
                }
            }
        }

        // Run non-binding K=2 test (W=2, K >= W)
        Workflow wf_k2 = wf_base;
        wf_k2.k_llm_slots = 2;
        ScheduleResult res_k2 = GreedyScheduler::schedule(wf_k2, PriorityPolicy::CRITICAL_PATH, &dag);
        TEST_ASSERT(std::abs(res_k2.makespan - 27.0) < 1e-9,
                    "research_pipeline_llm with non-binding K=2 must have makespan exactly 27.0");
        TEST_ASSERT(ScheduleChecker::verify(dag, wf_k2.number_of_workers, res_k2, err, wf_k2.k_llm_slots),
                    "ScheduleChecker must pass for non-binding K=2");

        // Run non-binding K=4 test (W=2, K >= W)
        Workflow wf_k4 = wf_base;
        wf_k4.k_llm_slots = 4;
        ScheduleResult res_k4 = GreedyScheduler::schedule(wf_k4, PriorityPolicy::CRITICAL_PATH, &dag);
        TEST_ASSERT(std::abs(res_k4.makespan - 27.0) < 1e-9,
                    "research_pipeline_llm with non-binding K=4 must match K=2 (makespan 27.0) due to W=2 cap");
        TEST_ASSERT(ScheduleChecker::verify(dag, wf_k4.number_of_workers, res_k4, err, wf_k4.k_llm_slots),
                    "ScheduleChecker must pass for non-binding K=4");

        // Run non-binding K unset test (W=2)
        Workflow wf_unset = wf_base;
        wf_unset.k_llm_slots = std::nullopt;
        ScheduleResult res_unset = GreedyScheduler::schedule(wf_unset, PriorityPolicy::CRITICAL_PATH, &dag);
        TEST_ASSERT(std::abs(res_unset.makespan - 27.0) < 1e-9,
                    "research_pipeline_llm with non-binding unconstrained K must allow up to W workers and produce makespan 27.0");
    }

    // 3b. Tests on sample_data/research_pipeline_llm_w4.json (W=4)
    // Expected greedy makespans under CRITICAL_PATH, parallel scheme:
    // K=1 -> 33
    // K=2 -> 24
    // K=3 -> 24
    // K unset -> 21
    {
        Workflow wf_w4_base = WorkflowReader::read_from_file("sample_data/research_pipeline_llm_w4.json");
        DAG dag_w4(wf_w4_base.tasks);
        std::string err;

        auto assert_llm_concurrency = [](const ScheduleResult& sched, int k_limit, const DAG& dag_ref) {
            std::vector<double> time_points;
            for (const auto& st : sched.tasks) {
                if (dag_ref.get_task(st.task_id).uses_llm) {
                    time_points.push_back(st.start_time);
                    time_points.push_back(st.finish_time);
                }
            }
            for (double t_pt : time_points) {
                double t_eval = t_pt + 1e-6;
                int active = 0;
                for (const auto& st : sched.tasks) {
                    if (dag_ref.get_task(st.task_id).uses_llm) {
                        if (st.start_time <= t_eval && t_eval < st.finish_time) {
                            active++;
                        }
                    }
                }
                TEST_ASSERT(active <= k_limit, "Active LLM tasks at time t must not exceed K limit");
            }
        };

        // K=1 -> 33
        Workflow wf_w4_k1 = wf_w4_base;
        wf_w4_k1.k_llm_slots = 1;
        ScheduleResult res_w4_k1 = GreedyScheduler::schedule(wf_w4_k1, PriorityPolicy::CRITICAL_PATH, &dag_w4);
        TEST_ASSERT(std::abs(res_w4_k1.makespan - 33.0) < 1e-9, "W=4, K=1 makespan must be 33");
        TEST_ASSERT(ScheduleChecker::verify(dag_w4, wf_w4_k1.number_of_workers, res_w4_k1, err, wf_w4_k1.k_llm_slots), "Checker verify W=4, K=1");
        TEST_ASSERT(res_w4_k1.makespan >= res_w4_k1.lower_bound - 1e-9, "W=4, K=1 makespan >= lower bound");
        assert_llm_concurrency(res_w4_k1, 1, dag_w4);

        // K=2 -> 24
        Workflow wf_w4_k2 = wf_w4_base;
        wf_w4_k2.k_llm_slots = 2;
        ScheduleResult res_w4_k2 = GreedyScheduler::schedule(wf_w4_k2, PriorityPolicy::CRITICAL_PATH, &dag_w4);
        TEST_ASSERT(std::abs(res_w4_k2.makespan - 24.0) < 1e-9, "W=4, K=2 makespan must be 24");
        TEST_ASSERT(ScheduleChecker::verify(dag_w4, wf_w4_k2.number_of_workers, res_w4_k2, err, wf_w4_k2.k_llm_slots), "Checker verify W=4, K=2");
        TEST_ASSERT(res_w4_k2.makespan >= res_w4_k2.lower_bound - 1e-9, "W=4, K=2 makespan >= lower bound");
        assert_llm_concurrency(res_w4_k2, 2, dag_w4);

        // K=3 -> 24
        Workflow wf_w4_k3 = wf_w4_base;
        wf_w4_k3.k_llm_slots = 3;
        ScheduleResult res_w4_k3 = GreedyScheduler::schedule(wf_w4_k3, PriorityPolicy::CRITICAL_PATH, &dag_w4);
        TEST_ASSERT(std::abs(res_w4_k3.makespan - 24.0) < 1e-9, "W=4, K=3 makespan must be 24");
        TEST_ASSERT(ScheduleChecker::verify(dag_w4, wf_w4_k3.number_of_workers, res_w4_k3, err, wf_w4_k3.k_llm_slots), "Checker verify W=4, K=3");
        TEST_ASSERT(res_w4_k3.makespan >= res_w4_k3.lower_bound - 1e-9, "W=4, K=3 makespan >= lower bound");
        assert_llm_concurrency(res_w4_k3, 3, dag_w4);

        // K unset -> 21
        Workflow wf_w4_kunset = wf_w4_base;
        wf_w4_kunset.k_llm_slots = std::nullopt;
        ScheduleResult res_w4_kunset = GreedyScheduler::schedule(wf_w4_kunset, PriorityPolicy::CRITICAL_PATH, &dag_w4);
        TEST_ASSERT(std::abs(res_w4_kunset.makespan - 21.0) < 1e-9, "W=4, K unset makespan must be 21");
        TEST_ASSERT(ScheduleChecker::verify(dag_w4, wf_w4_kunset.number_of_workers, res_w4_kunset, err, wf_w4_kunset.k_llm_slots), "Checker verify W=4, K unset");
        TEST_ASSERT(res_w4_kunset.makespan >= res_w4_kunset.lower_bound - 1e-9, "W=4, K unset makespan >= lower bound");
    }

    // 4. Priority Rules: LFT and MINSLK
    {
        Workflow wf = WorkflowReader::read_from_file("sample_data/research_pipeline_llm.json");
        DAG dag(wf.tasks);
        std::string err;

        ScheduleResult res_lft = GreedyScheduler::schedule(wf, PriorityPolicy::LFT, &dag);
        TEST_ASSERT(ScheduleChecker::verify(dag, wf.number_of_workers, res_lft, err, wf.k_llm_slots),
                    "Greedy with LFT must produce a valid schedule");
        TEST_ASSERT(res_lft.makespan >= res_lft.lower_bound - 1e-9,
                    "LFT makespan cannot be less than lower bound");

        ScheduleResult res_minslk = GreedyScheduler::schedule(wf, PriorityPolicy::MINSLK, &dag);
        TEST_ASSERT(ScheduleChecker::verify(dag, wf.number_of_workers, res_minslk, err, wf.k_llm_slots),
                    "Greedy with MINSLK must produce a valid schedule");
        TEST_ASSERT(res_minslk.makespan >= res_minslk.lower_bound - 1e-9,
                    "MINSLK makespan cannot be less than lower bound");
    }

    // 5. Serial Schedule Generation Scheme (Serial SGS)
    {
        Workflow wf = WorkflowReader::read_from_file("sample_data/research_pipeline_llm.json");
        DAG dag(wf.tasks);
        std::string err;

        for (auto pol : {PriorityPolicy::CRITICAL_PATH, PriorityPolicy::LPT, PriorityPolicy::SPT,
                         PriorityPolicy::FIFO, PriorityPolicy::LIST, PriorityPolicy::LFT, PriorityPolicy::MINSLK}) {
            ScheduleResult res_serial = SerialSGS::schedule(wf, pol, &dag);
            TEST_ASSERT(ScheduleChecker::verify(dag, wf.number_of_workers, res_serial, err, wf.k_llm_slots),
                        "Serial SGS must satisfy all worker and LLM slot constraints");
            TEST_ASSERT(res_serial.makespan >= res_serial.lower_bound - 1e-9,
                        "Serial SGS makespan is never below the lower bound");
            TEST_ASSERT(res_serial.tasks.size() == wf.tasks.size(),
                        "Serial SGS must schedule every task");
        }
    }

    std::cout << "  -> Task 3 LLM Slots and Serial SGS Tests PASSED.\n";
}

// ===================================================================
// TASK 4: Exact K Branch and Bound, Backtracking, and Lower Bounds
// ===================================================================

namespace {
    // Helper to recursively enumerate all topological orders for a DAG
    void enumerate_all_topo_orders(
        const DAG& dag,
        std::vector<std::string>& current_order,
        std::unordered_set<std::string>& visited,
        std::vector<std::vector<std::string>>& all_orders
    ) {
        if (current_order.size() == dag.get_nodes().size()) {
            all_orders.push_back(current_order);
            return;
        }
        for (const auto& node : dag.get_nodes()) {
            if (visited.find(node) == visited.end()) {
                bool ready = true;
                for (const auto& p : dag.get_predecessors(node)) {
                    if (visited.find(p) == visited.end()) {
                        ready = false;
                        break;
                    }
                }
                if (ready) {
                    visited.insert(node);
                    current_order.push_back(node);
                    enumerate_all_topo_orders(dag, current_order, visited, all_orders);
                    current_order.pop_back();
                    visited.erase(node);
                }
            }
        }
    }

    // Helper to evaluate makespan of a given task order using Serial SGS
    double evaluate_serial_order(const Workflow& wf, const DAG& dag, const std::vector<std::string>& order) {
        int W = wf.number_of_workers;
        int K = wf.k_llm_slots.value_or(W);
        bool k_set = wf.k_llm_slots.has_value();

        struct PlacedInterval {
            double start = 0.0;
            double finish = 0.0;
            bool uses_llm = false;
        };
        std::vector<PlacedInterval> intervals;
        std::unordered_map<std::string, double> finish_times;

        for (const auto& tid : order) {
            const auto& t = dag.get_task(tid);
            double dur = t.duration;
            bool uses_llm = t.uses_llm;

            double t_min = 0.0;
            for (const auto& p : dag.get_predecessors(tid)) {
                t_min = std::max(t_min, finish_times[p]);
            }

            std::vector<double> cand_times = { t_min };
            for (const auto& iv : intervals) {
                if (iv.finish >= t_min - 1e-9) {
                    cand_times.push_back(iv.finish);
                }
            }
            std::sort(cand_times.begin(), cand_times.end());
            cand_times.erase(std::unique(cand_times.begin(), cand_times.end(),
                [](double a, double b) { return std::abs(a - b) < 1e-9; }), cand_times.end());

            double chosen_start = -1.0;
            for (double t_cand : cand_times) {
                double start_int = t_cand;
                double end_int = t_cand + dur;

                std::vector<double> sample_pts = { start_int };
                for (const auto& iv : intervals) {
                    if (iv.start >= start_int - 1e-9 && iv.start < end_int - 1e-9) sample_pts.push_back(iv.start);
                    if (iv.finish > start_int + 1e-9 && iv.finish < end_int - 1e-9) sample_pts.push_back(iv.finish);
                }
                std::sort(sample_pts.begin(), sample_pts.end());

                bool feasible = true;
                for (double tau : sample_pts) {
                    double t_eval = tau + 1e-6;
                    int running_w = 0;
                    int running_k = 0;
                    for (const auto& iv : intervals) {
                        if (iv.start <= t_eval && t_eval < iv.finish) {
                            running_w++;
                            if (iv.uses_llm) running_k++;
                        }
                    }
                    if (running_w + 1 > W) { feasible = false; break; }
                    if (uses_llm && k_set && running_k + 1 > K) { feasible = false; break; }
                }
                if (feasible) {
                    chosen_start = t_cand;
                    break;
                }
            }

            finish_times[tid] = chosen_start + dur;
            intervals.push_back({ chosen_start, chosen_start + dur, uses_llm });
        }

        double makespan = 0.0;
        for (const auto& pair : finish_times) {
            makespan = std::max(makespan, pair.second);
        }
        return makespan;
    }

    // Brute-force solver: try every precedence-feasible order with Serial SGS and find minimum makespan
    double brute_force_optimal_makespan(const Workflow& wf, const DAG& dag) {
        std::vector<std::vector<std::string>> all_orders;
        std::vector<std::string> current_order;
        std::unordered_set<std::string> visited;
        enumerate_all_topo_orders(dag, current_order, visited, all_orders);

        double min_makespan = 1e18;
        for (const auto& order : all_orders) {
            double cmax = evaluate_serial_order(wf, dag, order);
            if (cmax < min_makespan) {
                min_makespan = cmax;
            }
        }
        return min_makespan;
    }
}

void test_task4_oracle() {
    std::cout << "[TEST] Running Task 4 Oracle Test (40+ Seeded Instances vs Brute-Force)...\n";

    // Use raw std::mt19937 with modulo operator for cross-platform determinism
    std::mt19937 rng(42);
    const int INSTANCE_COUNT = 45;

    int greedy_subopt_count = 0;
    int k_binding_count = 0;
    int weak_start_proven_count = 0;

    for (int i = 0; i < INSTANCE_COUNT; ++i) {
        int n = 5 + static_cast<int>(rng() % 3); // 5 to 7 tasks
        int W = 3 + static_cast<int>(rng() % 2); // W in {3, 4}
        int K = 1 + static_cast<int>(rng() % 2); // K in {1, 2} (guaranteed K < W)

        Workflow wf;
        wf.workflow_id = "oracle_inst_" + std::to_string(i);
        wf.number_of_workers = W;
        wf.k_llm_slots = K;

        for (int t = 0; t < n; ++t) {
            Task task;
            task.task_id = "T" + std::to_string(t + 1);
            task.name = "Task " + std::to_string(t + 1);
            task.duration = 1.0 + static_cast<double>(rng() % 6); // 1 to 6
            task.uses_llm = ((rng() % 10) < 4); // ~40% LLM tasks

            // Add DAG precedence edges from earlier tasks
            for (int prev = 0; prev < t; ++prev) {
                if ((rng() % 10) < 3) { // 30% edge chance
                    task.dependencies.push_back("T" + std::to_string(prev + 1));
                }
            }
            wf.tasks.push_back(task);
        }

        DAG dag(wf.tasks);

        // 1. Compute Brute-Force Optimum
        double bf_opt = brute_force_optimal_makespan(wf, dag);

        // 2. Compute Branch and Bound (default all-greedy warm start)
        ScheduleResult res_bnb = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag);

        // 3. Compute Backtracking
        ScheduleResult res_bt = BacktrackScheduler::schedule(wf, 50000, 5.0, &dag);

        // 4. Compute Greedy
        ScheduleResult res_greedy = GreedyScheduler::schedule(wf, PriorityPolicy::CRITICAL_PATH, &dag);

        // 5. Compute Branch and Bound with Weak Warm Start
        ScheduleResult res_bnb_weak = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag, true, false, true);

        if (res_greedy.makespan > bf_opt + 1e-9) {
            greedy_subopt_count++;
        }

        // Check if K=1 optimum is strictly larger than K unset optimum
        Workflow wf_k1 = wf;
        wf_k1.k_llm_slots = 1;
        double opt_k1 = brute_force_optimal_makespan(wf_k1, dag);

        Workflow wf_unset = wf;
        wf_unset.k_llm_slots = std::nullopt;
        double opt_unset = brute_force_optimal_makespan(wf_unset, dag);

        if (opt_k1 > opt_unset + 1e-9) {
            k_binding_count++;
        }

        // Assertions for every instance:
        // Branch and Bound (when proven optimal) equals brute-force optimum
        if (res_bnb.optimality_proven) {
            TEST_ASSERT(std::abs(res_bnb.makespan - bf_opt) < 1e-9,
                        "BnB makespan (" + std::to_string(res_bnb.makespan) +
                        ") must equal brute force optimum (" + std::to_string(bf_opt) + ") on instance " + std::to_string(i));
        }

        // Backtracking (when proven) equals brute-force optimum
        if (res_bt.optimality_proven) {
            TEST_ASSERT(std::abs(res_bt.makespan - bf_opt) < 1e-9,
                        "Backtracking makespan (" + std::to_string(res_bt.makespan) +
                        ") must equal brute force optimum (" + std::to_string(bf_opt) + ") on instance " + std::to_string(i));
        }

        // Weak warm start Branch and Bound (when proven) equals brute-force optimum
        if (res_bnb_weak.optimality_proven) {
            weak_start_proven_count++;
            TEST_ASSERT(std::abs(res_bnb_weak.makespan - bf_opt) < 1e-9,
                        "BnB (weak start) makespan (" + std::to_string(res_bnb_weak.makespan) +
                        ") must equal brute force optimum (" + std::to_string(bf_opt) + ") on instance " + std::to_string(i));
        } else {
            std::cout << "    [Notice] Instance " << i << " not proven optimal under weak warm start: status="
                      << res_bnb_weak.status << ", states=" << res_bnb_weak.states_explored << "\n";
        }

        // Greedy >= optimum >= combined lower bound
        TEST_ASSERT(res_greedy.makespan >= bf_opt - 1e-9,
                    "Greedy makespan (" + std::to_string(res_greedy.makespan) +
                    ") cannot be strictly less than optimum (" + std::to_string(bf_opt) + ")");
        TEST_ASSERT(bf_opt >= res_bnb.lower_bound - 1e-9,
                    "Optimum (" + std::to_string(bf_opt) +
                    ") cannot be strictly less than combined lower bound (" + std::to_string(res_bnb.lower_bound) + ")");
    }

    std::cout << "  [Oracle Suite Metrics across " << INSTANCE_COUNT << " instances]:\n";
    std::cout << "    Instances where Greedy > Optimum: " << greedy_subopt_count << "\n";
    std::cout << "    Instances where K binds (Opt(K=1) > Opt(K unset)): " << k_binding_count << "\n";
    std::cout << "    Instances proven optimal under Weak Start: " << weak_start_proven_count << " / " << INSTANCE_COUNT << "\n";

    TEST_ASSERT(k_binding_count >= 5,
                "At least 5 instances must have K binding, but got " + std::to_string(k_binding_count));

    std::cout << "  -> Task 4 Oracle Test PASSED (all " << INSTANCE_COUNT << " instances checked against brute force).\n";
}

void test_task4_known_values() {
    std::cout << "[TEST] Running Task 4 Known-Value Tests...\n";

    struct KnownCaseEntry {
        std::string filename;
        std::string label;
        int workers;
        std::optional<int> k;
        double expected_makespan;
        ScheduleResult result;
    };

    // Hand proof for W=2, K=1:
    // "K=1 serializes sum1..sum4 and merge (4+4+5+5+4=22); the first of them cannot start before 2 (shortest fetch); then write (6) and review (3) follow in sequence; so the makespan is at least 2+22+6+3 = 33"

    std::vector<KnownCaseEntry> cases = {
        {"sample_data/research_pipeline_llm.json", "research_pipeline_llm (W=2, K=1)", 2, 1, 33.0, {}},
        {"sample_data/research_pipeline_llm.json", "research_pipeline_llm (W=2, K=2)", 2, 2, 27.0, {}},
        {"sample_data/research_pipeline_llm_w4.json", "research_pipeline_llm_w4 (W=4, K=1)", 4, 1, 33.0, {}},
        {"sample_data/research_pipeline_llm_w4.json", "research_pipeline_llm_w4 (W=4, K=2)", 4, 2, 24.0, {}},
        {"sample_data/research_pipeline_llm_w4.json", "research_pipeline_llm_w4 (W=4, K=3)", 4, 3, 23.0, {}},
        {"sample_data/research_pipeline_llm_w4.json", "research_pipeline_llm_w4 (W=4, K unset)", 4, std::nullopt, 21.0, {}}
    };

    // Run BnB for each case with explicit max_states = 1,000,000 and time_limit_sec = 20.0
    for (auto& c : cases) {
        Workflow wf = WorkflowReader::read_from_file(c.filename);
        wf.number_of_workers = c.workers;
        wf.k_llm_slots = c.k;
        DAG dag(wf.tasks);
        c.result = BranchAndBoundScheduler::schedule(wf, 1000000LL, 20.0, &dag);
    }

    // Print table with all six rows BEFORE any assertion runs
    std::cout << "\n  ====================================================================================================================\n";
    std::cout << "  " << std::left << std::setw(38) << "Case / Workflow"
              << std::setw(6) << "W"
              << std::setw(10) << "K"
              << std::setw(12) << "Makespan"
              << std::setw(14) << "States"
              << std::setw(10) << "Proven"
              << std::setw(24) << "Status"
              << std::setw(12) << "Runtime(us)" << "\n";
    std::cout << "  --------------------------------------------------------------------------------------------------------------------\n";
    for (const auto& c : cases) {
        std::string k_str = c.k.has_value() ? std::to_string(c.k.value()) : "unset";
        std::string prov_str = c.result.optimality_proven ? "true" : "false";
        std::cout << "  " << std::left << std::setw(38) << c.label
                  << std::setw(6) << c.workers
                  << std::setw(10) << k_str
                  << std::setw(12) << std::fixed << std::setprecision(1) << c.result.makespan
                  << std::setw(14) << c.result.states_explored
                  << std::setw(10) << prov_str
                  << std::setw(24) << c.result.status
                  << std::setw(12) << c.result.runtime_us << "\n";
    }
    std::cout << "  ====================================================================================================================\n\n";

    // Run Greedy check on W=2, K=1
    {
        Workflow wf1 = WorkflowReader::read_from_file("sample_data/research_pipeline_llm.json");
        wf1.number_of_workers = 2;
        wf1.k_llm_slots = 1;
        DAG dag1(wf1.tasks);
        ScheduleResult greedy_k1 = GreedyScheduler::schedule(wf1, PriorityPolicy::CRITICAL_PATH, &dag1);
        TEST_ASSERT(std::abs(greedy_k1.makespan - 36.0) < 1e-9, "Greedy CRITICAL_PATH on W=2, K=1 gives 36");
    }

    // Run assertions as now (expected 33, 27, 33, 24, 23, 21 and proven true)
    for (const auto& c : cases) {
        TEST_ASSERT(std::abs(c.result.makespan - c.expected_makespan) < 1e-9,
                    "BnB on " + c.label + " must have makespan " + std::to_string(c.expected_makespan));
        TEST_ASSERT(c.result.optimality_proven,
                    "BnB on " + c.label + " must be proven optimal");
    }

    std::cout << "  -> Task 4 Known-Value Tests PASSED.\n";
}

void test_task4_hand_checkable_bounds() {
    std::cout << "[TEST] Running Task 4 Hand-Checkable Bounds Test...\n";

    Workflow wf = WorkflowReader::read_from_file("sample_data/research_pipeline_llm.json");
    wf.number_of_workers = 2;

    // W=2, K=1: root LLM lower bound is 25 and is largest of the three bounds
    {
        wf.k_llm_slots = 1;
        DAG dag(wf.tasks);
        ScheduleResult res = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag);
        TEST_ASSERT(std::abs(res.llm_lower_bound - 25.0) < 1e-9, "W=2, K=1 root LLM bound must be 25.0");
        TEST_ASSERT(std::abs(res.precedence_lower_bound - 21.0) < 1e-9, "W=2 root CP bound must be 21.0");
        TEST_ASSERT(std::abs(res.workload_lower_bound - 21.0) < 1e-9, "W=2 root workload bound must be 21.0");
        TEST_ASSERT(std::abs(res.lower_bound - 25.0) < 1e-9, "W=2, K=1 combined lower bound must be 25.0");
        TEST_ASSERT(res.llm_lower_bound > res.precedence_lower_bound, "LLM bound must be strictly larger than CP bound");
        TEST_ASSERT(res.llm_lower_bound > res.workload_lower_bound, "LLM bound must be strictly larger than workload bound");
    }

    // W=2, K=2: root LLM bound is 13 (ceil(12.5)), critical path bound 21 is largest
    {
        wf.k_llm_slots = 2;
        DAG dag(wf.tasks);
        ScheduleResult res = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag);
        TEST_ASSERT(std::abs(res.llm_lower_bound - 13.0) < 1e-9, "W=2, K=2 root LLM bound must be 13.0");
        TEST_ASSERT(std::abs(res.precedence_lower_bound - 21.0) < 1e-9, "W=2 root CP bound must be 21.0");
        TEST_ASSERT(std::abs(res.workload_lower_bound - 21.0) < 1e-9, "W=2 root workload bound must be 21.0");
        TEST_ASSERT(std::abs(res.lower_bound - 21.0) < 1e-9, "W=2, K=2 combined lower bound must be 21.0");
        TEST_ASSERT(res.precedence_lower_bound >= res.llm_lower_bound, "Precedence bound >= LLM bound");
        TEST_ASSERT(res.precedence_lower_bound >= res.workload_lower_bound, "Precedence bound >= workload bound");
    }

    std::cout << "  -> Task 4 Hand-Checkable Bounds Test PASSED.\n";
}

void test_task4_regression_node_counts() {
    std::cout << "[TEST] Running Task 4 Exact Node Counts and Makespans Regression Suite (K not set, m=2)...\n";

    // Branch and Bound regression cases:
    struct BnbRegressionEntry {
        std::string filename;
        long long expected_states_old;
        double expected_makespan;
    };
    std::vector<BnbRegressionEntry> bnb_cases = {
        {"sample_data/chain_workflow.json", 1, 27.0},
        {"sample_data/contention_workflow.json", 45, 18.0},
        {"sample_data/diamond_workflow.json", 1, 15.0},
        {"sample_data/graham_anomaly.json", 437, 17.0},
        {"sample_data/greedy_suboptimal.json", 56, 9.0},
        {"sample_data/multiple_critical_paths.json", 1, 19.0},
        {"sample_data/parallel_workflow.json", 1, 17.0},
        {"sample_data/research_workflow.json", 1, 30.0}
    };

    // 1. Run with OLD warm start (only CRITICAL_PATH parallel greedy)
    std::cout << "  --- Part 1: OLD Warm Start (CRITICAL_PATH Parallel) ---\n";
    for (const auto& entry : bnb_cases) {
        Workflow wf = WorkflowReader::read_from_file(entry.filename);
        wf.number_of_workers = 2;
        wf.k_llm_slots = std::nullopt;
        DAG dag(wf.tasks);

        // use_old_warm_start = true
        ScheduleResult res_old = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag, true, true);
        TEST_ASSERT(res_old.states_explored == entry.expected_states_old,
                    "BnB (OLD warm start) states mismatch on " + entry.filename + ": expected " +
                    std::to_string(entry.expected_states_old) + " got " + std::to_string(res_old.states_explored));
        TEST_ASSERT(std::abs(res_old.makespan - entry.expected_makespan) < 1e-9,
                    "BnB (OLD warm start) makespan mismatch on " + entry.filename + ": expected " +
                    std::to_string(entry.expected_makespan) + " got " + std::to_string(res_old.makespan));
    }

    // Backtracking exact node counts and makespans:
    // chain 8 (27), contention 975 (18), diamond 21 (15),
    // greedy_suboptimal 4603 (9), multiple_critical_paths 161 (19), research 35 (30).
    struct BtRegressionEntry {
        std::string filename;
        long long expected_states;
        double expected_makespan;
    };
    std::vector<BtRegressionEntry> bt_cases = {
        {"sample_data/chain_workflow.json", 8, 27.0},
        {"sample_data/contention_workflow.json", 975, 18.0},
        {"sample_data/diamond_workflow.json", 21, 15.0},
        {"sample_data/greedy_suboptimal.json", 4603, 9.0},
        {"sample_data/multiple_critical_paths.json", 161, 19.0},
        {"sample_data/research_workflow.json", 35, 30.0}
    };

    for (const auto& entry : bt_cases) {
        Workflow wf = WorkflowReader::read_from_file(entry.filename);
        wf.number_of_workers = 2;
        wf.k_llm_slots = std::nullopt;
        DAG dag(wf.tasks);

        ScheduleResult res = BacktrackScheduler::schedule(wf, 50000, 5.0, &dag);
        TEST_ASSERT(res.states_explored == entry.expected_states,
                    "Backtracking states mismatch on " + entry.filename + ": expected " +
                    std::to_string(entry.expected_states) + " got " + std::to_string(res.states_explored));
        TEST_ASSERT(std::abs(res.makespan - entry.expected_makespan) < 1e-9,
                    "Backtracking makespan mismatch on " + entry.filename + ": expected " +
                    std::to_string(entry.expected_makespan) + " got " + std::to_string(res.makespan));
    }

    // 2. Run with NEW default warm start (best of all K-respecting greedy schedules)
    std::cout << "  --- Part 2: NEW Default Warm Start (All K-Respecting Greedy) ---\n";
    std::cout << "  " << std::left << std::setw(42) << "File"
              << std::setw(12) << "Old Nodes"
              << std::setw(12) << "New Nodes"
              << std::setw(12) << "Makespan" << "\n";
    std::cout << "  " << std::string(78, '-') << "\n";

    for (const auto& entry : bnb_cases) {
        Workflow wf = WorkflowReader::read_from_file(entry.filename);
        wf.number_of_workers = 2;
        wf.k_llm_slots = std::nullopt;
        DAG dag(wf.tasks);

        // use_old_warm_start = false (default)
        ScheduleResult res_new = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag, true, false);

        std::cout << "  " << std::left << std::setw(42) << entry.filename
                  << std::setw(12) << entry.expected_states_old
                  << std::setw(12) << res_new.states_explored
                  << std::setw(12) << res_new.makespan << "\n";

        TEST_ASSERT(std::abs(res_new.makespan - entry.expected_makespan) < 1e-9,
                    "BnB (NEW warm start) makespan changed on " + entry.filename + ": old " +
                    std::to_string(entry.expected_makespan) + " vs new " + std::to_string(res_new.makespan));
        TEST_ASSERT(res_new.states_explored <= entry.expected_states_old,
                    "BnB (NEW warm start) node count (" + std::to_string(res_new.states_explored) +
                    ") must be <= old node count (" + std::to_string(entry.expected_states_old) + ") on " + entry.filename);
    }

    std::cout << "  -> Task 4 Exact Node Counts Regression Suite PASSED.\n";
}

void test_task4_pruning() {
    std::cout << "[TEST] Running Task 4 Pruning Test (with vs without LB_llm)...\n";

    Workflow wf = WorkflowReader::read_from_file("sample_data/research_pipeline_llm.json");
    wf.number_of_workers = 2;
    wf.k_llm_slots = 1;
    DAG dag(wf.tasks);

    ScheduleResult res_with_llm = BranchAndBoundScheduler::schedule(wf, 300000, 5.0, &dag, true);
    ScheduleResult res_without_llm = BranchAndBoundScheduler::schedule(wf, 300000, 5.0, &dag, false);

    std::cout << "  [research_pipeline_llm W=2, K=1 States Explored]:\n";
    std::cout << "    With LB_llm:    " << res_with_llm.states_explored << "\n";
    std::cout << "    Without LB_llm: " << res_without_llm.states_explored << "\n";

    TEST_ASSERT(res_with_llm.states_explored <= res_without_llm.states_explored,
                "BnB with LB_llm must explore <= states than without LB_llm (with: " +
                std::to_string(res_with_llm.states_explored) + " vs without: " +
                std::to_string(res_without_llm.states_explored) + ")");

    std::cout << "  -> Task 4 Pruning Test PASSED.\n";
}

void test_sliding_window_token_tracker() {
    std::cout << "[TEST] Running Sliding Window Token Tracker Tests...\n";

    // Setup: 60s window, 10,000 max TPM, 3 max RPM
    AgentScheduler::SlidingWindowTokenTracker tracker(64, 60.0, 10000, 3);

    // 1. Transaction at t=0.0: 4,000 tokens, 1 request -> succeeds
    bool a1 = tracker.try_acquire(0.0, 4000, 1);
    TEST_ASSERT(a1, "Transaction 1 (4000 tokens at t=0.0) must succeed");
    TEST_ASSERT(tracker.get_current_tokens(0.0) == 4000, "Tokens at t=0.0 must be 4000");
    TEST_ASSERT(tracker.get_current_requests(0.0) == 1, "Requests at t=0.0 must be 1");

    // 2. Transaction at t=10.0: 5,000 tokens, 1 request -> succeeds
    bool a2 = tracker.try_acquire(10.0, 5000, 1);
    TEST_ASSERT(a2, "Transaction 2 (5000 tokens at t=10.0) must succeed");
    TEST_ASSERT(tracker.get_current_tokens(10.0) == 9000, "Tokens at t=10.0 must be 9000");
    TEST_ASSERT(tracker.get_current_requests(10.0) == 2, "Requests at t=10.0 must be 2");

    // 3. At t=20.0: try 2,000 tokens (1 req) -> fails (9000 + 2000 = 11000 > 10000)
    bool a3 = tracker.try_acquire(20.0, 2000, 1);
    TEST_ASSERT(!a3, "Transaction 3 at t=20.0 must fail quota check");

    // Hand arithmetic for availability delay:
    // First transaction (4000 tokens) was at t=0.0, so it expires at t = 0.0 + 60.0 = 60.0.
    // At t=60.0, tokens in window drop to 5000, allowing 2000 tokens (5000 + 2000 = 7000 <= 10000).
    // From current time t=20.0, wait delay is exactly 60.0 - 20.0 = 40.0 seconds.
    double wait_delay = tracker.compute_time_to_availability(20.0, 2000, 1);
    TEST_ASSERT(std::abs(wait_delay - 40.0) < 1e-6, "Wait delay at t=20.0 must be exactly 40.0s");

    // 4. At t=65.0: t=0.0 transaction has expired (65.0 - 60.0 = 5.0 > 0.0)
    // Only t=10.0 transaction remains (5000 tokens, 1 request)
    TEST_ASSERT(tracker.get_current_tokens(65.0) == 5000, "Tokens at t=65.0 after expiration must be 5000");
    TEST_ASSERT(tracker.get_current_requests(65.0) == 1, "Requests at t=65.0 after expiration must be 1");

    // Acquire 2000 tokens at t=65.0 -> succeeds
    bool a4 = tracker.try_acquire(65.0, 2000, 1);
    TEST_ASSERT(a4, "Transaction 4 at t=65.0 must succeed");
    TEST_ASSERT(tracker.get_current_tokens(65.0) == 7000, "Tokens at t=65.0 must be 7000");
    TEST_ASSERT(tracker.get_current_requests(65.0) == 2, "Requests at t=65.0 must be 2");

    // 5. RPM limit check: max_rpm = 3. Current is 2.
    // Try 2 requests -> fails (2 + 2 = 4 > 3)
    bool a5 = tracker.try_acquire(66.0, 500, 2);
    TEST_ASSERT(!a5, "Acquiring 2 requests when 2 are active must fail max_rpm=3");

    // Acquire 1 request -> succeeds (total 3)
    bool a6 = tracker.try_acquire(66.0, 500, 1);
    TEST_ASSERT(a6, "Acquiring 1 request must succeed (total 3)");
    TEST_ASSERT(tracker.get_current_requests(66.0) == 3, "Requests at t=66.0 must be 3");

    std::cout << "  -> Sliding Window Token Tracker Tests PASSED.\n";
}

void test_sliding_window_token_lower_bound() {
    std::cout << "[TEST] Running Sliding Window Token Lower Bound (LB_token) Tests...\n";

    // Hand arithmetic:
    // 4 tasks:
    // T1: duration 5.0, tokens 3000
    // T2: duration 6.0, tokens 4000
    // T3: duration 4.0, tokens 4000
    // T4: duration 5.0, tokens 5000
    // Total tokens = 3000 + 4000 + 4000 + 5000 = 16000
    // M_TPM = 10000, Window W = 60.0s
    // ceil(16000 / 10000) = ceil(1.6) = 2 windows
    // Window span bound = (2 - 1) * 60.0 = 60.0s
    // Min duration = min(5.0, 6.0, 4.0, 5.0) = 4.0s
    // Expected LB_token = 60.0 + 4.0 = 64.0s
    Workflow wf;
    wf.workflow_id = "token_bound_test";
    wf.number_of_workers = 4;
    wf.m_tpm = 10000;
    wf.window_duration_sec = 60.0;

    Task t1; t1.task_id = "T1"; t1.duration = 5.0; t1.estimated_tokens = 3000;
    Task t2; t2.task_id = "T2"; t2.duration = 6.0; t2.estimated_tokens = 4000;
    Task t3; t3.task_id = "T3"; t3.duration = 4.0; t3.estimated_tokens = 4000;
    Task t4; t4.task_id = "T4"; t4.duration = 5.0; t4.estimated_tokens = 5000;

    wf.tasks = {t1, t2, t3, t4};

    ScheduleResult res = BranchAndBoundScheduler::schedule(wf, 10000, 5.0);
    TEST_ASSERT(std::abs(res.token_lower_bound - 64.0) < 1e-6,
                "Root token_lower_bound must be exactly 64.0s (ceil(16000/10000)-1)*60 + 4 = 64.0");
    TEST_ASSERT(res.lower_bound >= 64.0 - 1e-6,
                "Overall lower bound must incorporate token_lower_bound (>= 64.0)");

    std::cout << "  -> Sliding Window Token Lower Bound Tests PASSED.\n";
}

void test_critical_path_slack_crashing_pareto() {
    std::cout << "[TEST] Running Critical-Path Slack Crashing (Cost vs Makespan) Tests...\n";

    // Hand arithmetic for 3-task chain T1 -> T2 -> T3:
    // T1:
    //   Mode 0 (cheap): duration 10.0s, cost $1.00
    //   Mode 1 (fast):  duration 4.0s,  cost $4.00
    //   dt = 6.0, dc = $3.00, efficiency = 6.0 / 3.0 = 2.0 s/$
    // T2:
    //   Mode 0 (cheap): duration 10.0s, cost $1.00
    //   Mode 1 (fast):  duration 6.0s,  cost $5.00
    //   dt = 4.0, dc = $4.00, efficiency = 4.0 / 4.0 = 1.0 s/$
    // T3:
    //   Mode 0 (cheap): duration 10.0s, cost $1.00 (single mode)
    //
    // At alpha = 0.0 (min cost):
    //   Makespan = 10 + 10 + 10 = 30.0s
    //   Total Cost = 1 + 1 + 1 = $3.00
    //
    // At alpha = 1.0 (max crashing / min makespan):
    //   Both T1 and T2 upgrade to Mode 1
    //   Makespan = 4 + 6 + 10 = 20.0s
    //   Total Cost = 4 + 5 + 1 = $10.00

    using namespace AgentScheduler;

    MultiModeTask m1;
    m1.task_id = "T1";
    m1.modes = { {"cheap", 10.0, 1.00}, {"fast", 4.0, 4.00} };

    MultiModeTask m2;
    m2.task_id = "T2";
    m2.dependencies = {"T1"};
    m2.modes = { {"cheap", 10.0, 1.00}, {"fast", 6.0, 5.00} };

    MultiModeTask m3;
    m3.task_id = "T3";
    m3.dependencies = {"T2"};
    m3.modes = { {"cheap", 10.0, 1.00} };

    std::vector<MultiModeTask> tasks = {m1, m2, m3};

    // 1. Min cost optimization (alpha = 0.0)
    ParetoPoint p_min_cost = CostOptimizer::optimize(tasks, 0.0);
    TEST_ASSERT(std::abs(p_min_cost.makespan - 30.0) < 1e-6,
                "At alpha=0.0, makespan must be 30.0s (10+10+10)");
    TEST_ASSERT(std::abs(p_min_cost.total_cost - 3.00) < 1e-6,
                "At alpha=0.0, total cost must be $3.00 (1+1+1)");

    // 2. Max speed optimization (alpha = 1.0)
    ParetoPoint p_max_speed = CostOptimizer::optimize(tasks, 1.0);
    TEST_ASSERT(std::abs(p_max_speed.makespan - 20.0) < 1e-6,
                "At alpha=1.0, makespan must be 20.0s (4+6+10)");
    TEST_ASSERT(std::abs(p_max_speed.total_cost - 10.00) < 1e-6,
                "At alpha=1.0, total cost must be $10.00 (4+5+1)");

    // 3. Pareto frontier generation
    auto frontier = CostOptimizer::compute_pareto_frontier(tasks, 5);
    TEST_ASSERT(frontier.size() == 5, "Pareto frontier must contain 5 points");
    // Frontier must be monotonic: makespan never increases as cost increases
    for (size_t i = 1; i < frontier.size(); ++i) {
        TEST_ASSERT(frontier[i].makespan <= frontier[i - 1].makespan + 1e-6,
                    "Higher alpha must not increase makespan");
        TEST_ASSERT(frontier[i].total_cost >= frontier[i - 1].total_cost - 1e-6,
                    "Higher alpha must not decrease total cost");
    }

    std::cout << "  -> Critical-Path Slack Crashing Tests PASSED.\n";
}

void test_task4c_weak_start_known_values() {
    std::cout << "[TEST] Running Task 4c Weak-Start Search on Known-Value Files...\n";

    struct WeakStartKnownCase {
        std::string filename;
        int workers;
        std::optional<int> k;
        double expected_optimum;
        std::string label;
    };

    std::vector<WeakStartKnownCase> cases = {
        {"sample_data/research_pipeline_llm.json", 2, 1, 33.0, "research_pipeline_llm W=2 K=1"},
        {"sample_data/research_pipeline_llm.json", 2, 2, 27.0, "research_pipeline_llm W=2 K=2"},
        {"sample_data/research_pipeline_llm_w4.json", 4, 1, 33.0, "research_pipeline_llm_w4 W=4 K=1"},
        {"sample_data/research_pipeline_llm_w4.json", 4, 2, 24.0, "research_pipeline_llm_w4 W=4 K=2"},
        {"sample_data/research_pipeline_llm_w4.json", 4, 3, 23.0, "research_pipeline_llm_w4 W=4 K=3"},
        {"sample_data/research_pipeline_llm_w4.json", 4, std::nullopt, 21.0, "research_pipeline_llm_w4 W=4 K unset"}
    };

    for (const auto& c : cases) {
        Workflow wf = WorkflowReader::read_from_file(c.filename);
        wf.number_of_workers = c.workers;
        wf.k_llm_slots = c.k;
        DAG dag(wf.tasks);

        // Run with weak warm start (use_weak_warm_start = true)
        ScheduleResult res = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag, true, false, true);

        if (!res.optimality_proven) {
            std::cout << "  [Limit Hit] " << c.label << " hit limit under weak start: states="
                      << res.states_explored << ", runtime=" << res.runtime_us << " us, status=" << res.status << "\n";
        } else {
            std::cout << "  [Proven Optimal] " << c.label << ": makespan=" << res.makespan
                      << ", states=" << res.states_explored << ", runtime=" << res.runtime_us << " us\n";
        }

        TEST_ASSERT(std::abs(res.makespan - c.expected_optimum) < 1e-9,
                    c.label + " makespan (" + std::to_string(res.makespan) +
                    ") must equal expected optimum (" + std::to_string(c.expected_optimum) + ")");
    }

    std::cout << "  -> Task 4c Weak-Start Known-Value Tests PASSED.\n";
}

void test_task4c_weak_start_pruning_equivalence() {
    std::cout << "[TEST] Running Task 4c Weak-Start Pruning Equivalence Test (with vs without LB_llm)...\n";

    Workflow wf = WorkflowReader::read_from_file("sample_data/research_pipeline_llm.json");
    wf.number_of_workers = 2;
    wf.k_llm_slots = 1;
    DAG dag(wf.tasks);

    // With LB_llm on and weak start
    ScheduleResult res_with = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag, true, false, true);
    // With LB_llm off and weak start
    ScheduleResult res_without = BranchAndBoundScheduler::schedule(wf, 50000, 5.0, &dag, false, false, true);

    std::cout << "  [research_pipeline_llm W=2, K=1 Weak-Start States Explored]:\n";
    std::cout << "    With LB_llm:    " << res_with.states_explored << " states, makespan=" << res_with.makespan << "\n";
    std::cout << "    Without LB_llm: " << res_without.states_explored << " states, makespan=" << res_without.makespan << "\n";

    TEST_ASSERT(std::abs(res_with.makespan - res_without.makespan) < 1e-9,
                "Weak start makespan with LB_llm (" + std::to_string(res_with.makespan) +
                ") must equal makespan without LB_llm (" + std::to_string(res_without.makespan) + ")");
    TEST_ASSERT(std::abs(res_with.makespan - 33.0) < 1e-9, "Weak start makespan must equal 33.0");

    std::cout << "  -> Task 4c Weak-Start Pruning Equivalence Test PASSED.\n";
}

int main() {
    std::cout << "===================================================================\n";
    std::cout << "          COMPREHENSIVE UNIT & INTEGRATION TEST SUITE\n";
    std::cout << "===================================================================\n";

    std::vector<TestFailureRecord> failures;
    auto run_test = [&](const std::string& name, auto func) {
        try {
            func();
        } catch (const std::exception& e) {
            failures.push_back({name, e.what()});
        } catch (...) {
            failures.push_back({name, "Unknown non-standard exception"});
        }
    };

    run_test("test_kahn_topological_sort", test_kahn_topological_sort);
    run_test("test_validator", test_validator);
    run_test("test_critical_path_research_workflow", test_critical_path_research_workflow);
    run_test("test_schedule_checker", test_schedule_checker);
    run_test("test_search_limits", test_search_limits);
    run_test("test_randomized_cross_check_and_bnb_pruning", test_randomized_cross_check_and_bnb_pruning);
    run_test("test_greedy_suboptimal_instance", test_greedy_suboptimal_instance);
    run_test("test_graham_anomaly", test_graham_anomaly);
    run_test("test_regression_known_makespans", test_regression_known_makespans);
    run_test("test_json_null_handling", test_json_null_handling);
    run_test("test_task3_llm_slots_and_serial_sgs", test_task3_llm_slots_and_serial_sgs);

    // Task 4 test suites
    run_test("test_task4_oracle", test_task4_oracle);
    run_test("test_task4_known_values", test_task4_known_values);
    run_test("test_task4_hand_checkable_bounds", test_task4_hand_checkable_bounds);
    run_test("test_task4_regression_node_counts", test_task4_regression_node_counts);
    run_test("test_task4_pruning", test_task4_pruning);

    // Production Features: Sliding Window Token Tracker, LB_token, and Cost Optimizer
    run_test("test_sliding_window_token_tracker", test_sliding_window_token_tracker);
    run_test("test_sliding_window_token_lower_bound", test_sliding_window_token_lower_bound);
    run_test("test_critical_path_slack_crashing_pareto", test_critical_path_slack_crashing_pareto);

    // Task 4c test suites
    run_test("test_task4c_weak_start_known_values", test_task4c_weak_start_known_values);
    run_test("test_task4c_weak_start_pruning_equivalence", test_task4c_weak_start_pruning_equivalence);

    if (failures.empty()) {
        std::cout << "\n===================================================================\n";
        std::cout << "                ALL TESTS PASSED CLEANLY (100%)\n";
        std::cout << "===================================================================\n";
        return 0;
    } else {
        std::cout << "\n===================================================================\n";
        std::cout << "FAILED TESTS:\n";
        for (const auto& f : failures) {
            std::cout << "  - " << f.test_name << ": " << f.message << "\n";
        }
        std::cout << "===================================================================\n";
        return 1;
    }
}
