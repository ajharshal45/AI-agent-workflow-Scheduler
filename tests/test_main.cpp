#include <iostream>
#include <cassert>
#include <cmath>
#include <vector>
#include <string>
#include <iomanip>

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

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "FAILED ASSERTION: " << msg << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
            std::exit(1); \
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

int main() {
    std::cout << "===================================================================\n";
    std::cout << "          COMPREHENSIVE UNIT & INTEGRATION TEST SUITE\n";
    std::cout << "===================================================================\n";

    test_kahn_topological_sort();
    test_validator();
    test_critical_path_research_workflow();
    test_schedule_checker();
    test_search_limits();
    test_randomized_cross_check_and_bnb_pruning();
    test_greedy_suboptimal_instance();
    test_graham_anomaly();
    test_regression_known_makespans();
    test_json_null_handling();
    test_task3_llm_slots_and_serial_sgs();

    std::cout << "\n===================================================================\n";
    std::cout << "                ALL TESTS PASSED CLEANLY (100%)\n";
    std::cout << "===================================================================\n";
    return 0;
}
