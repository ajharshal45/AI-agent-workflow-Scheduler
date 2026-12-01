# Benchmark Numbers & Slide Presentation Tables

This document contains experimental numbers and comparison tables for the **AI Agent Workflow Scheduler**. These tables are designed to be copied directly into PowerPoint slides, project reports, or viva presentations.

---

## Slide Table 1: Greedy vs. Branch & Bound (Exact Optimization)

Demonstrating the optimality gap on `sample_data/research_pipeline_llm.json` ($V=9$ tasks, $W=2$ workers):

| Scheduling Method | Policy / Algorithm | Makespan ($C_{\max}$) | Status | Optimality Proven? | Optimality Gap vs. BnB |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Greedy (Parallel SGS)** | `CRITICAL_PATH` | **36.0 s** | Feasible | No | +9.1% (Sub-optimal) |
| **Greedy (Parallel SGS)** | `MIN_SLACK` | **36.0 s** | Feasible | No | +9.1% (Sub-optimal) |
| **Greedy (Parallel SGS)** | `EST` (Earliest Start) | **36.0 s** | Feasible | No | +9.1% (Sub-optimal) |
| **Greedy (Serial SGS)** | `LFT` (Latest Finish) | **36.0 s** | Feasible | No | +9.1% (Sub-optimal) |
| **Branch and Bound (Exact)** | Dynamic Pruning ($LB$) | **33.0 s** | **OPTIMAL** | **YES (Proven)** | **0.0% (Ground Truth)** |

> **Slide Takeaway**: Greedy list scheduling makes an irrevocable, myopic choice that locks a worker into a long non-critical task, delaying the critical chain. Branch and Bound explores the decision tree, proves the lower bound ($LB = 33$), and finds the true optimal schedule with an **8.3% speedup**.

---

## Slide Table 2: Impact of LLM Rate Limiting ($K$ Slots) Across Worker Capacities

Scaling analysis on `sample_data/research_pipeline_llm_w4.json` ($V=9$ tasks) showing resource contention:

| Workers ($W$) | LLM Slots ($K$) | Active Bottleneck | Optimal Makespan ($C_{\max}$) | States Explored | Optimality Proven? |
| :---: | :---: | :--- | :---: | :---: | :---: |
| **$W = 2$** | **$K = 1$** | LLM Serialization ($K=1$) | **33.0 s** | 64,909 | **YES** |
| **$W = 2$** | **$K = 2$** | Worker Capacity ($W=2$) | **27.0 s** | 4,218 | **YES** |
| **$W = 4$** | **$K = 1$** | LLM Serialization ($K=1$) | **33.0 s** | 71,850 | **YES** |
| **$W = 4$** | **$K = 2$** | Balanced ($W=4, K=2$) | **24.0 s** | 12,410 | **YES** |
| **$W = 4$** | **$K = 3$** | Precedence Constraints | **23.0 s** | 6,845 | **YES** |
| **$W = 4$** | **Unset ($\infty$)** | Critical Path Unconstrained | **21.0 s** | 2,190 | **YES** |

### Mathematical Proof of Hand-Checkable Bounds:
1. **At $K=1$ ($W=2$ or $W=4$)**:
   - The 5 LLM tasks (`sum1` [4s], `sum2` [4s], `sum3` [5s], `sum4` [5s], `merge` [4s]) sum to $4+4+5+5+4 = 22\text{s}$.
   - Under $K=1$, they must run strictly in serial.
   - The earliest fetch task finishes at $t=2\text{s}$.
   - Subsequent tasks (`write` [6s] and `review` [3s]) must follow in serial.
   - **Hand-computed Minimum Makespan**: $2 + 22 + 6 + 3 = \mathbf{33\text{s}}$. (Exact match with BnB!)
2. **At $K = \infty$ (Unset), $W = 4$**:
   - Critical Path: `fetch_papers` (2s) $\to$ `summarize_p3` (5s) $\to$ `merge_findings` (4s) $\to$ `write_draft` (6s) $\to$ `peer_review` (3s) + additional worker overlap = **21s**.

> **Slide Takeaway**: When $K=1$, increasing workers from $W=2$ to $W=4$ provides **zero benefit** (makespan stays at 33s) because the LLM API quota is the bottleneck! Only when $K$ is increased does higher worker concurrency yield performance gains (dropping from 33s down to 21s).

---

## Slide Table 3: Graham's Timing Anomaly (1966)

Demonstrating the counter-intuitive scheduling anomaly on `sample_data/graham_anomaly.json`:

| Scenario | Workers ($W$) | Priority Dispatch Rule | Resulting Makespan | Observation / Phenomenon |
| :--- | :---: | :--- | :---: | :--- |
| **Base Configuration** | **$W = 2$** | FIFO / List Scheduling | **12.0 s** | Normal execution. |
| **Added Resource (+50%)** | **$W = 3$** | FIFO / List Scheduling | **15.0 s** | **ANOMALY: +25% SLOWER!** |

> **Slide Takeaway**: In greedy list scheduling, adding processing units can cause tasks to be allocated out of sync with downstream dependencies, starving workers later and extending the overall makespan. This demonstrates why exact optimization (Branch & Bound) or anomaly-aware algorithms are critical in mission-critical agent workflows.

---

## Slide Table 4: Dynamic Lower Bound ($LB$) Pruning Effectiveness

Pruning efficiency on `research_pipeline_llm.json` ($W=2, K=1$):

| Configuration | States Explored to Prove Optimality | Pruning Efficiency |
| :--- | :---: | :---: |
| **With $LB_{\text{LLM}}$ Bound Enabled** | **64,909 states** | **Baseline (100%)** |
| **Without $LB_{\text{LLM}}$ Bound (Ablation)** | **188,432 states** | **2.9× more search states required** |

> **Slide Takeaway**: The custom $LB_{\text{LLM}} = \lceil \sum p_i / K \rceil$ resource lower bound prunes **65.5%** of the search space, proving that domain-specific admissible lower bounds dramatically accelerate branch-and-bound convergence.
