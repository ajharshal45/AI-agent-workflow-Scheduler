# Theory & Viva Cheat Sheet: AI Agent Workflow Scheduler

This document provides complete theoretical foundations, mathematical proofs, complexity analyses, and high-yield Viva Voce questions for academic evaluation.

---

## 1. Formal DAA Problem Formulation

The problem is formally categorized under Graham's $\alpha \mid \beta \mid \gamma$ scheduling notation as:
$$P \mid prec, \text{res} \mid C_{\max}$$
- **$P$**: $W$ identical parallel processing workers (agents/threads).
- **$prec$**: Precedence constraints defined by a Directed Acyclic Graph (DAG) $G = (V, E)$, where directed edge $(u, v) \in E$ dictates that task $v$ cannot begin execution until task $u$ completes.
- **$\text{res}$**: Renewable resource constraint representing LLM API rate limits. At most $K$ concurrent tasks possessing the flag `requires_llm = true` may execute simultaneously across all workers.
- **$C_{\max}$**: Makespan objective: $\min \max_{i \in V} (S_i + p_i)$, where $S_i \ge 0$ is the start time and $p_i > 0$ is the execution duration of task $i$.

### Computational Complexity
- Scheduling $P \mid prec \mid C_{\max}$ with $W \ge 2$ identical processors is **NP-hard** in the strong sense (Ullman, 1975).
- With an additional renewable resource constraint ($K$-slot LLM limit), the problem generalizes the Resource-Constrained Project Scheduling Problem (**RCPSP**), which is also strongly NP-hard.

---

## 2. Dynamic Lower Bounds ($LB$) and Mathematical Proofs

In our Branch and Bound ($B\&B$) optimizer, every search state computes an admissible lower bound $LB$ on the completion time of the remaining uncompleted tasks:

$$LB = \max(LB_{\text{prec}}, LB_{\text{work}}, LB_{\text{LLM}})$$

### Bound 1: Precedence / Critical Path Bound ($LB_{\text{prec}}$)
**Theorem**: The makespan can never be shorter than the longest weighted path from any ready task to an exit node in the DAG.
$$\text{PathLength}(u) = p_u + \max_{v \in \text{succ}(u)} \text{PathLength}(v)$$
$$LB_{\text{prec}} = \max_{i \in V_{\text{remaining}}} (S_{\text{earliest}}(i) + \text{RemainingPathLength}(i))$$
*Proof*: Even with infinite workers ($W = \infty$) and infinite LLM slots ($K = \infty$), precedence constraints force tasks along any directed chain to execute sequentially. Hence, the critical path length establishes an inviolable lower bound on total time.

### Bound 2: Total Work / Worker Capacity Bound ($LB_{\text{work}}$)
**Theorem**: For $W$ workers, if remaining tasks require total processing volume $\sum_{i \in V_{\text{rem}}} p_i$, they cannot finish earlier than:
$$LB_{\text{work}} = \text{currentTime} + \left\lceil \frac{\sum_{i \in V_{\text{rem}}} p_i}{W} \right\rceil$$
*Proof*: At any time $t$, at most $W$ units of work can be processed per unit time. The maximum cumulative processing capacity over an interval of length $\Delta t$ is $W \cdot \Delta t$. Therefore, $W \cdot \Delta t \ge \sum p_i \implies \Delta t \ge \frac{\sum p_i}{W}$.
Because all task durations $p_i$ and worker assignments are integral, the schedule length must be at least $\lceil \sum p_i / W \rceil$.

### Bound 3: LLM Rate-Limit Slot Bound ($LB_{\text{LLM}}$)
**Theorem**: For $K$ concurrent LLM slots, if remaining LLM-tagged tasks require total duration $\sum_{i \in V_{\text{rem}}^{\text{LLM}}} p_i$, they cannot finish earlier than:
$$LB_{\text{LLM}} = \text{currentTime} + \left\lceil \frac{\sum_{i \in V_{\text{rem}}^{\text{LLM}}} p_i}{K} \right\rceil$$
*Proof*: LLM calls are bounded by at most $K$ concurrent tasks at any point in time. By the same work-conservation argument, the LLM subsystem can process at most $K$ seconds of LLM execution per real second. Thus, $\Delta t \ge \lceil \sum p_i / K \rceil$.

### Combined Admissibility
Because all three bounds are necessary conditions for feasibility, the maximum $\max(LB_{\text{prec}}, LB_{\text{work}}, LB_{\text{LLM}})$ is an admissible (never overestimates) and monotonic heuristic for branch-and-bound pruning.

> **Condition for Integer Ceiling ($\lceil \cdot \rceil$)**: The ceiling operator $\lceil \cdot \rceil$ is mathematically valid **only when all task processing times $p_i$ are integers**. If fractional durations exist (e.g., $1.5\text{s}$), the ceiling can overestimate the true makespan, destroying admissibility. Our validator enforces non-negative durations, and integer ceilings apply when integer inputs are supplied.

---

## 3. Algorithmic Comparison

| Algorithm | Paradigm | Time Complexity | Optimality Guarantee | Memory |
| :--- | :--- | :--- | :--- | :--- |
| **Kahn's Algorithm** | Graph Theory | $O(V + E)$ | Exact Topological Sort | $O(V)$ |
| **DFS 3-Coloring** | Graph Theory | $O(V + E)$ | Exact Cycle Detection | $O(V)$ |
| **Critical Path (CPM)** | Dynamic Programming | $O(V + E)$ | Exact Earliest/Latest Times | $O(V)$ |
| **Parallel SGS** | Event-Driven Greedy | $O(V \cdot (\log V + W))$ | Heuristic (Active Schedules) | $O(V)$ |
| **Serial SGS** | Priority List Scheduling | $O(V^2)$ | Heuristic | $O(V)$ |
| **Branch and Bound** | State Space Search | $O(W^V)$ worst-case | **100% Proven Optimal** | $O(V \cdot D)$ |

---

## 4. Key DAA Concepts Demonstrated

### A. Greedy Sub-optimality
- **Why Greedy Fails**: Greedy list schedulers are *myopic*—they assign the highest-priority ready task to the first available worker immediately (non-delay schedule).
- **Example in Project**: In `sample_data/greedy_suboptimal.json` (and `research_pipeline_llm.json` under $W=2, K=1$):
  - Greedy takes a long task on Worker 1, preventing high-dependency critical tasks from starting on time.
  - Greedy produces makespan **36s**.
  - Branch and Bound intentionally leaves a worker idle for a fraction of time to wait for a critical prerequisite, producing the proven optimal makespan of **33s**.

### B. Graham's Scheduling Anomaly (1966)
- **Concept**: In greedy list scheduling on parallel machines, performing an apparently "favorable" change can paradoxically **increase** the total makespan!
- **Graham's 4 Anomalies**:
  1. Increasing the number of workers $W$.
  2. Decreasing individual task execution times $p_i$.
  3. Relaxing/removing precedence constraints $(u, v) \in E$.
  4. Changing priority ordering.
- **Proof in Project**: Run `./scheduler anomaly sample_data/graham_anomaly.json`.
  - With $W = 2$, Greedy makespan is **12s**.
  - With $W = 3$ (adding a worker!), tasks shift in the priority queue, causing Worker 1 and Worker 2 to grab conflicting non-critical tasks, blowing up the makespan to **15s**!

---

## 5. Top 15 Viva Questions & Bulletproof Answers

#### Q1: What is the formal DAA problem you are solving?
> **Answer**: We are solving the NP-hard $P \mid prec, \text{res} \mid C_{\max}$ problem: scheduling a Directed Acyclic Graph (DAG) of interdependent tasks onto $W$ identical parallel workers subject to a renewable resource constraint ($K$ maximum concurrent LLM API calls) to minimize makespan ($C_{\max}$).

#### Q2: Why is Kahn's algorithm preferred over DFS for topological sort in scheduling?
> **Answer**: Kahn's algorithm works by tracking in-degrees using a queue of zero-indegree nodes. This directly mirrors the scheduling process: tasks with in-degree 0 are ready to execute immediately. It runs in $O(V + E)$ time and readily detects cycles if the number of sorted nodes $< |V|$.

#### Q3: How do you detect cycles, and why are cycles forbidden?
> **Answer**: We use a 3-color DFS traversal (WHITE = unvisited, GRAY = active recursion stack, BLACK = fully processed). Encountering a GRAY node indicates a back-edge, proving a circular dependency. Cycles are forbidden because mutually dependent tasks would deadlock and could never be scheduled.

#### Q4: How is the Critical Path computed?
> **Answer**: Using Dynamic Programming over the topological order:
> 1. Forward Pass computes Earliest Start ($ES$) and Earliest Finish ($EF$): $ES_v = \max_{(u, v) \in E} EF_u$, $EF_v = ES_v + p_v$.
> 2. Backward Pass computes Latest Finish ($LF$) and Latest Start ($LS$): $LF_u = \min_{(u, v) \in E} LS_v$, $LS_u = LF_u - p_u$.
> 3. Slack is $LF_v - EF_v$. Tasks with $\text{Slack} = 0$ constitute the Critical Path. Time complexity is $O(V + E)$.

#### Q5: What is the difference between Parallel SGS and Serial SGS?
> **Answer**:
> - **Parallel SGS** is time-oriented (event-driven): it advances time to the earliest worker completion event and schedules ready tasks across free workers.
> - **Serial SGS** is task-oriented: it performs $V$ steps, selecting the next task by priority and scheduling it at its earliest precedence- and resource-feasible start time.

#### Q6: What are the 7 Priority Dispatch Rules implemented?
> **Answer**:
> 1. `CRITICAL_PATH` (Longest remaining path to DAG sink)
> 2. `EST` (Earliest Start Time)
> 3. `MIN_SLACK` (Minimum float time, prioritizing bottleneck tasks)
> 4. `LFT` (Latest Finish Time from DP)
> 5. `SPT` (Shortest Processing Time)
> 6. `LPT` (Longest Processing Time)
> 7. `FIFO` (Topological order)

#### Q7: Why does Greedy scheduling not guarantee the optimal makespan?
> **Answer**: Greedy list scheduling only constructs *non-delay schedules*—schedules where no worker is kept deliberately idle if an eligible task is ready. The optimal schedule is frequently an *active schedule* that introduces deliberate idle time to wait for a high-priority critical task to become ready.

#### Q8: What is Graham's Anomaly, and how does your project demonstrate it?
> **Answer**: Discovered by Ronald Graham in 1966, it proves that adding processors to a greedy list schedule can worsen total completion time. In our `graham_anomaly.json` benchmark, $W=2$ produces a makespan of 12s, but increasing workers to $W=3$ produces a makespan of 15s.

#### Q9: How does your Branch and Bound algorithm work?
> **Answer**: It explores an exact search tree of task assignments. To prune branches without losing optimality:
> 1. It initializes the upper bound with a Greedy warm start ($UB$).
> 2. At each node, it computes $LB = \max(LB_{\text{prec}}, LB_{\text{work}}, LB_{\text{LLM}})$.
> 3. If $LB \ge UB$, the entire subtree is pruned.
> 4. It tracks worker states and concurrent $K$-LLM slot occupancy.

#### Q10: Prove why $LB = \max(LB_{\text{prec}}, LB_{\text{work}}, LB_{\text{LLM}})$ is admissible.
> **Answer**: A lower bound is admissible if it never exceeds the true optimal makespan.
> - $LB_{\text{prec}}$ is the unconstrained critical path (infinite workers/slots). The true makespan cannot be shorter.
> - $LB_{\text{work}}$ represents 100% worker utilization with zero idle time. The true makespan cannot be shorter.
> - $LB_{\text{LLM}}$ represents 100% LLM slot utilization with zero idle time. The true makespan cannot be shorter.
> Since all three physical limits must be satisfied simultaneously, the maximum is guaranteed to be $\le$ the optimal makespan.

#### Q11: When is the ceiling $\lceil \sum p_i / W \rceil$ valid?
> **Answer**: Only when all task durations $p_i$ are integers and worker assignments are discrete. If task durations are continuous or fractional (e.g., $1.5\text{s}$), the ceiling could round up past the true fractional optimal makespan, violating admissibility.

#### Q12: How does the $K$-LLM slot constraint differ from standard worker constraints $W$?
> **Answer**: Workers $W$ are dedicated execution units (a worker cannot run two tasks at once). The LLM slots $K$ represent a shared renewable external resource: non-LLM tasks do not consume LLM slots, while LLM tasks consume both 1 worker and 1 LLM slot concurrently.

#### Q13: What happens when $K \ge W$?
> **Answer**: If $K \ge W$, the LLM slot constraint is redundant because at most $W$ tasks can ever execute concurrently across $W$ workers. The solver issues a diagnostic warning and simplifies pruning.

#### Q14: How does your implementation prevent exponential state explosion in Branch & Bound?
> **Answer**:
> 1. Admissible Lower Bounds ($LB_{\text{prec}}, LB_{\text{work}}, LB_{\text{LLM}}$) prune sub-optimal branches early.
> 2. Incumbent upper-bound seeding via Greedy warm start.
> 3. Symmetry breaking (identical workers are interchangeable, eliminating redundant permutations).
> 4. Explicit safety limits (`max_states = 300,000`, `time_limit_sec = 5.0`).

#### Q15: Why did you implement this in pure C++17 rather than Python?
> **Answer**: Branch & Bound requires traversing hundreds of thousands of search states per second. C++17 compiles to native machine code with zero runtime overhead, deterministic memory allocation, and cache-friendly vector structures. This enables exploring 300,000 states in seconds where an interpreted Python implementation would suffer orders-of-magnitude slowdowns or recursion limits.
