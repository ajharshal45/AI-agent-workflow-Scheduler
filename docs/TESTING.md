# Testing & Verification Guide

## 1. Test Suite Overview

The project features **36 automated unit and integration tests** implemented with `pytest`, covering all algorithmic modules, graph models, edge cases, scheduling constraints, and REST API endpoints.

All tests can be executed with a single command:
```bash
python -m pytest backend/tests -v
```

---

## 2. Test File Breakdown

| Test File | Tests | Focus Area |
| :--- | :---: | :--- |
| `backend/tests/test_validation.py` | 3 | Static DAG schema invariants, duplicate task IDs, missing dependencies, self-dependencies |
| `backend/tests/test_cycle_detection.py` | 2 | 3-state DFS cycle detection, acyclic graph validation |
| `backend/tests/test_topological.py` | 3 | Kahn's algorithm on chain, independent parallel, and diamond DAGs |
| `backend/tests/test_critical_path.py` | 2 | Dynamic Programming forward/reverse passes, slack calculation, critical path reconstruction |
| `backend/tests/test_greedy_scheduler.py` | 6 | Event-driven simulation, non-overlapping worker execution, precedence compliance, priority policies (CP, LPT, SPT), simultaneous completions, empty graphs |
| `backend/tests/test_exact_schedulers.py` | 4 | Backtracking vs Branch & Bound matching optimal makespans, state pruning effectiveness, Greedy suboptimality verification (Greedy 10.0 vs BnB 9.0), search limit termination |
| `backend/tests/test_comparison_and_benchmarks.py` | 4 | Multi-algorithm comparison service, random DAG generator validity, seed reproducibility, benchmark engine execution |
| `backend/tests/test_api.py` | 4 | FastAPI Phase 1 endpoints (`/`, `/workflow/validate`, `/workflow/topological-sort`, `/workflow/critical-path`) |
| `backend/tests/test_scheduling_api.py` | 8 | FastAPI Phase 2 & 3 endpoints (`/schedule/greedy`, `/schedule/backtrack`, `/schedule/branch-and-bound`, `/schedule/compare`, `/workflow/random`, `/benchmark/run`, `/sample-workflows`, `/sample-workflows/{filename}`) |

**Total:** 36 passing tests.

---

## 3. Key Algorithmic Invariants (Expected in CI)

CI status: see GitHub Actions

### A. Precedence Constraints
- $\forall (u, v) \in E: \text{Start}(v) \ge \text{Finish}(u)$.
- Expected in `test_precedence_constraints_respected`: No successor task ever begins execution before all predecessor tasks have reached their completion timestamp.

### B. Worker Capacity Constraints
- For any worker $w$ and any pair of scheduled tasks $i, j$ on $w$:
  $$[S_i, C_i) \cap [S_j, C_j) = \emptyset$$
- Expected in `test_worker_never_executes_two_tasks_simultaneously`: Confirms that each worker's assigned tasks are strictly sequential without overlapping intervals.

### C. Exact Solvers Agreement
- Exhaustive Backtracking and Branch & Bound explore different search trees due to lower-bound pruning, but **must produce identical optimal makespans**.
- Expected in `test_backtracking_and_bnb_match_on_small_instance`.

### D. Lower-Bound Pruning Efficiency
- Branch & Bound must explore $\le$ states than Backtracking on identical graphs.
- Expected in `test_branch_and_bound_pruning_effectiveness`.

### E. Greedy Suboptimality
- On `sample_data/greedy_suboptimal.json` (2 workers):
  - Greedy (CP) produces $C_{\max} = 10.0$.
  - Branch & Bound achieves $C_{\max}^* = 9.0$ (100% worker utilization, 0 idle time).
- Expected in `test_greedy_suboptimal_instance`.

### F. Graham's (1966) List Scheduling Anomalies (All 4 Favorable Changes)
In list scheduling heuristics, 4 favorable changes can counterintuitively **increase** total makespan:
1. **Adding Worker Capacity:**
   - Command: `.\scheduler.exe run sample_data/graham_anomaly.json 3 LIST` &rarr; Makespan = **$12.0$s**
   - Command: `.\scheduler.exe run sample_data/graham_anomaly.json 4 LIST` &rarr; Makespan = **$15.0$s** (+25% increase)
   - B&B Command: `.\scheduler.exe compare sample_data/graham_anomaly.json 4` &rarr; Optimal Makespan = **$12.0$s** ($\le 12.0$s)
2. **Shortening Task Durations (Durations - 1):**
   - Command: `.\scheduler.exe run sample_data/graham_reduced_durations.json 3 LIST` &rarr; Makespan = **$13.0$s**
   - B&B Command: `.\scheduler.exe compare sample_data/graham_reduced_durations.json 3` &rarr; Optimal Makespan = **$10.0$s** ($\le 12.0$s)
3. **Removing Precedence Constraints (Edges out of T4 removed):**
   - Command: `.\scheduler.exe run sample_data/graham_removed_edges.json 3 LIST` &rarr; Makespan = **$16.0$s**
   - B&B Command: `.\scheduler.exe compare sample_data/graham_removed_edges.json 3` &rarr; Optimal Makespan = **$12.0$s** ($\le 12.0$s)
4. **Permuting Dispatch List Order (T1, T2, T4, T5, T6, T3, T9, T7, T8):**
   - Command: `.\scheduler.exe run sample_data/graham_reordered_list.json 3 LIST` &rarr; Makespan = **$14.0$s**
   - B&B Command: `.\scheduler.exe compare sample_data/graham_reordered_list.json 3` &rarr; Optimal Makespan = **$12.0$s** ($\le 12.0$s)
- Expected in `test_graham_anomaly` (all 4 cases).

### G. Regression Guard for Known Makespans
Guarantees deterministic schedule makespans across workers $m \in \{1, 2, 3, 4\}$:
- **Diamond Workflow (`sample_data/diamond_workflow.json` under `CRITICAL_PATH`):**
  - $m=1$: **$20.0$** | $m=2$: **$15.0$** | $m=3$: **$15.0$** | $m=4$: **$15.0$**
  - CLI: `.\scheduler.exe run sample_data/diamond_workflow.json <m> CRITICAL_PATH`
- **Contention Workflow (`sample_data/contention_workflow.json` under `CRITICAL_PATH`):**
  - $m=1$: **$31.0$** | $m=2$: **$18.0$** | $m=3$: **$16.0$** | $m=4$: **$13.0$**
  - CLI: `.\scheduler.exe run sample_data/contention_workflow.json <m> CRITICAL_PATH`
- **Parallel Workflow (`sample_data/parallel_workflow.json` under `LPT`):**
  - $m=1$: **$33.0$** | $m=2$: **$17.0$** | $m=3$: **$11.0$** | $m=4$: **$9.0$**
  - CLI: `.\scheduler.exe run sample_data/parallel_workflow.json <m> LPT`
- **Graham Anomaly Baseline (`sample_data/graham_anomaly.json` under `CRITICAL_PATH`):**
  - $m=1$: **$34.0$** | $m=2$: **$18.0$** | $m=3$: **$12.0$** | $m=4$: **$12.0$**
  - CLI: `.\scheduler.exe run sample_data/graham_anomaly.json <m> CRITICAL_PATH`
- **Research Workflow (`sample_data/research_workflow.json` under `CRITICAL_PATH`):**
  - $m=1$: **$35.0$** | $m=2$: **$30.0$** | $m=3$: **$30.0$** | $m=4$: **$30.0$**
  - CLI: `.\scheduler.exe run sample_data/research_workflow.json <m> CRITICAL_PATH`
- Expected in `test_regression_known_makespans`.

### H. JSON Parser Null-Safety
- Ensures missing or `null` JSON fields (e.g., `"priority": null`, `"name": null`, `"duration": null`) safely fall back to default values without throwing unhandled exceptions.
- Expected in `test_json_null_handling`.

### I. Synthetic DAG Generation & Reproducibility
- Synthetic workflows generated with `generate_random_dag()` are guaranteed to be acyclic.
- Fixed random seeds produce identical task sets and edge graphs.
- Expected in `test_random_dag_is_valid_dag` and `test_random_dag_seed_reproducibility`.

---

## 4. Manual Verification Commands

### CLI Direct Execution:
```powershell
# Walkthrough demo generating SVG and HTML artifacts:
.\scheduler.exe demo

# Benchmark suite across 840 instances:
.\scheduler.exe bench

# Greedy Suboptimal comparison:
.\scheduler.exe compare sample_data/greedy_suboptimal.json 2

# Graham Anomalies (all 4 cases):
.\scheduler.exe run sample_data/graham_anomaly.json 3 LIST
.\scheduler.exe run sample_data/graham_anomaly.json 4 LIST
.\scheduler.exe run sample_data/graham_reduced_durations.json 3 LIST
.\scheduler.exe run sample_data/graham_removed_edges.json 3 LIST
.\scheduler.exe run sample_data/graham_reordered_list.json 3 LIST
```

### Automated HTTP API Smoke Tests:
```powershell
powershell -ExecutionPolicy Bypass -File .\tests\api_smoke.ps1
```

---

## 4. Frontend Build Verification

The React + Vite frontend was verified with:
```bash
cd frontend
npm run build
```
Result:
- **Modules transformed:** 1,939
- **Build time:** 610 ms
- **Output:** Clean bundle in `frontend/dist/` with zero errors or warnings.
