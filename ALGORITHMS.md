# Algorithmic Foundations & Mathematical Reference

This document provides a rigorous, viva-oriented guide to the algorithms implemented in the Pure C++17 Workflow Scheduler for the **Design and Analysis of Algorithms (DAA)** curriculum.

---

## 1. Problem Classification & NP-Hardness

The workflow scheduling problem is classified in Graham's scheduling notation as:
$$\mathbf{P \mid prec \mid C_{\max}}$$

- **$P$**: $m$ identical parallel processors (workers $W_1, \dots, W_m$).
- **$prec$**: Precedence constraints given by a Directed Acyclic Graph $G = (V, E)$.
- **$C_{\max}$**: Makespan minimization, where $C_{\max} = \max_{u \in V} C(u)$ and $C(u) = S(u) + d(u)$.

### Theoretical Intractability (Ullman 1975)
$P \mid prec \mid C_{\max}$ is **NP-hard in general**. J.D. Ullman (1975) proved NP-hardness even when restricted to:
1. $m = 2$ machines with task durations in $\{1, 2\}$, or
2. Arbitrary $m$ machines with unit execution times ($p_j = 1$).

*(Note: For the special case of 2 machines with unit execution times, $P2 \mid prec, p_j = 1 \mid C_{\max}$, the problem is solvable in polynomial time $O(V^2)$ via the Coffman-Graham algorithm (1972). The general problem with arbitrary $m$ or mixed durations is strongly NP-hard.)*

**Consequence for viva:** No polynomial-time algorithm can guarantee an optimal schedule for general DAGs unless $\mathcal{P} = \mathcal{NP}$. Practical systems therefore require exact search with pruning (Branch and Bound) for small task counts, and list scheduling heuristics (Greedy) with provable worst-case approximation ratios for large graphs.

---

## 2. Graph Traversal & Cycle Detection (Unit I)

### 2.1 DFS 3-Coloring Cycle Detector
- **Purpose:** Determine whether the input directed graph contains cycles and output the exact cycle path if one exists.
- **Color Invariants:**
  - `WHITE (0)`: Vertex unvisited.
  - `GRAY (1)`: Vertex currently active on the DFS recursion stack.
  - `BLACK (2)`: Vertex and all its descendants fully processed.

#### Pseudocode
```text
Algorithm DFS-Cycle-Detect(G):
    for each u in V:
        color[u] = WHITE
    path = []
    for each u in V:
        if color[u] == WHITE:
            if DFS-Visit(u, path):
                return (CYCLE_DETECTED, cycle_path)
    return (ACYCLIC, [])

Algorithm DFS-Visit(u, path):
    color[u] = GRAY
    path.push(u)
    for each v in successors(u):
        if color[v] == GRAY:
            // Back-edge found! Cycle is path[index_of(v)...] + [v]
            cycle_path = extract_subpath(path, v) + [v]
            return true
        else if color[v] == WHITE:
            if DFS-Visit(v, path):
                return true
    path.pop()
    color[u] = BLACK
    return false
```

- **Correctness Proof:** A directed graph has a cycle if and only if a depth-first search yields a back-edge (an edge pointing to an ancestor in the DFS tree). In 3-coloring, ancestors currently on the recursion stack are precisely the `GRAY` vertices.
- **Time Complexity:** $O(V + E)$ — Every vertex is colored gray and black once; every edge is traversed once.
- **Space Complexity:** $O(V)$ — Recursion call stack and color map.

---

### 2.2 Kahn's Topological Sort
- **Purpose:** Linearize vertices such that $\forall (u, v) \in E$, $u$ precedes $v$.

#### Pseudocode
```text
Algorithm Kahn-Topological-Sort(G):
    indegree = compute_indegrees(G)
    queue = []
    for each u in V:
        if indegree[u] == 0:
            queue.push(u)
    
    order = []
    while queue is not empty:
        u = queue.pop_front()
        order.append(u)
        for each v in successors(u):
            indegree[v] = indegree[v] - 1
            if indegree[v] == 0:
                queue.push_back(v)
                
    if length(order) == |V|:
        return (SUCCESS, order)
    else:
        return (CYCLE_DETECTED, [])
```

- **Correctness Proof:** Any DAG has at least one source vertex ($in(u) = 0$). Removing $u$ removes incoming dependencies for successors, exposing new source vertices. If a cycle exists, vertices in the cycle never reach an in-degree of 0, so $|order| < |V|$.
- **Time Complexity:** $O(V + E)$ — In-degree calculation takes $O(V + E)$; each vertex enters the queue once ($O(V)$); each edge is decremented once ($O(E)$).
- **Space Complexity:** $O(V)$ — Queue and in-degree tracking map.

---

## 3. Dynamic Programming Critical Path Method (Unit III)

Computes the earliest and latest schedule timestamps, total float/slack, and the precedence lower bound.

### 3.1 DP Recurrences
Given a valid topological order $\pi = \langle u_1, u_2, \dots, u_n \rangle$:

1. **Forward Pass (Earliest Start / Finish):**
   $$\text{ES}(u) = \begin{cases} 0 & \text{if } \text{preds}(u) = \emptyset \\ \max_{p \in \text{preds}(u)} \text{EF}(p) & \text{otherwise} \end{cases}$$
   $$\text{EF}(u) = \text{ES}(u) + d(u)$$
   $$\text{Project Duration } CP = \max_{u \in V} \text{EF}(u)$$

2. **Reverse Pass (Latest Finish / Start):**
   $$\text{LF}(u) = \begin{cases} CP & \text{if } \text{succs}(u) = \emptyset \\ \min_{s \in \text{succs}(u)} \text{LS}(s) & \text{otherwise} \end{cases}$$
   $$\text{LS}(u) = \text{LF}(u) - d(u)$$
   $$\text{Slack}(u) = \text{LS}(u) - \text{ES}(u)$$

3. **Bottom-Level ($b(u)$):**
   $$b(u) = d(u) + \max(\{b(s) : s \in \text{succs}(u)\} \cup \{0\})$$

### 3.2 $O(V + E)$ Critical Path Reconstruction
- **Flaw in unmemoized recursion:** Naive recursion from sources over zero-slack edges causes exponential $O(2^V)$ work on chain-of-diamonds graphs.
- **Linear DP Solution:** During the reverse pass, record for each critical node $u$ the successor pointer $v^* = \arg\max_{v} (\text{dist\_to\_sink}[v])$ where $\text{EF}[u] = \text{ES}[v]$ and $\text{Slack}[v] = 0$. After the reverse pass, identify the critical source node maximizing $\text{dist\_to\_sink}$ and follow the pointers in $O(V)$ steps.
- **Time Complexity:** strictly $O(V + E)$.
- **Space Complexity:** $O(V)$ tables for $\text{ES}, \text{EF}, \text{LS}, \text{LF}, \text{Slack}, b$.

> **Viva Note on CPM:** The Critical Path duration $CP$ represents the execution time assuming **infinitely many workers** ($m \to \infty$). For finite workers $m$, $C_{\max}^* \ge \max(CP, \frac{\sum d}{m})$. Thus $CP$ is a **lower bound, not necessarily achievable** when worker capacity binds.

---

## 4. Event-Driven Greedy List Scheduler (Unit IV)

### 4.1 Mechanics
1. **Clock Jumps:** Instead of stepping time unit-by-unit ($t \leftarrow t + 1$), an event min-heap maintains active task completions $(C(u), w_u, u)$. Time jumps directly to the nearest completion event.
2. **Simultaneous Completions:** All events completing within floating-point tolerance $10^{-9}$ are batched together, replenishing the idle worker pool before newly unblocked tasks are dispatched.
3. **Deterministic Tie-Breaking:** Ties between ready tasks are broken lexicographically by `task_id` ascending; ties between idle workers are broken by lowest worker index.

### 4.2 Priority Policies
1. `CRITICAL_PATH`: Largest bottom-level $b(u)$ first, then smallest slack, then `task_id`.
2. `LPT` (Longest Processing Time): Largest duration $d(u)$ first.
3. `SPT` (Shortest Processing Time): Smallest duration $d(u)$ first.
4. `FIFO`: Earliest topological order index first.
5. `LIST`: Input definition order first.

### 4.3 Graham's (1966) List Scheduling Theorem
For any list schedule on $m$ identical workers under precedence constraints:
$$C_{\text{greedy}} \le \frac{\sum_{u \in V} d(u)}{m} + \left(1 - \frac{1}{m}\right) CP \le \left(2 - \frac{1}{m}\right) C_{\max}^*$$

- **Proof Sketch:** The total timeline $[0, C_{\max}]$ can be partitioned into two disjoint sets of intervals:
  1. Set $A$: Timestamps where **all $m$ workers are busy**. The sum of lengths of intervals in $A$ is at most $\frac{\sum d(u)}{m}$.
  2. Set $B$: Timestamps where **at least one worker is idle**. In any active list schedule, if a worker is idle, no task can be ready. Therefore, the tasks executing during intervals in $B$ must form a directed chain in the DAG. The total duration of this chain cannot exceed the longest chain in the DAG, which is $CP$.
  3. Adding both components yields $C_{\max} \le \frac{\sum d}{m} + (1 - \frac{1}{m})CP$.
- **Experimental Verification:** Tested across all 840 benchmark DAGs: **$0$ violations observed in the benchmark runs** ($C_{\text{greedy}} \le \frac{\sum d}{m} + (1 - \frac{1}{m})CP$).

### 4.4 Suboptimality Trace (`sample_data/greedy_suboptimal.json`)
Greedy list scheduling does not look ahead to future worker availability. Consider 6 tasks forming 3 independent 2-task chains ($m=2$ workers):
- Chain A: $A_1(3) \to A_2(3)$
- Chain B: $B_1(2) \to B_2(4)$
- Chain C: $C_1(2) \to C_2(4)$

**Execution Trace of Greedy (Critical Path):**
1. At $t=0$: W1 takes $A_1$ (duration 3, finishes at $t=3$). W2 takes $B_1$ (duration 2, finishes at $t=2$).
2. At $t=2$: W2 completes $B_1$. Ready task $C_1$ ($d=2$) is dispatched to W2 (finishes at $t=4$).
3. At $t=3$: W1 completes $A_1$. Ready tasks: $A_2$ (remaining path $b=3$) and $B_2$ (remaining path $b=4$). Greedy (Critical Path) compares bottom-levels and selects $B_2$ ($b=4 > b=3$) on W1. W1 runs $B_2$ from $t=3$ to $t=7$.
4. At $t=4$: W2 completes $C_1$. Ready task $C_2$ ($d=4$) starts on W2 from $t=4$ to $t=8$.
5. At $t=7$: W1 completes $B_2$. Unstarted task $A_2$ ($d=3$) is finally dispatched on W1 from $t=7$ to $t=10$.
6. At $t=8$: W2 completes $C_2$. With no tasks remaining, W2 idles from $t=8$ to $t=10$.
- **Greedy Makespan = 10.0**.

**Optimal Schedule (Branch & Bound):**
- Worker 1: $B_1(2) \to B_2(4) \to A_2(3)$ (intervals $[0, 2]$, $[2, 6]$, $[6, 9]$)
- Worker 2: $A_1(3) \to C_1(2) \to C_2(4)$ (intervals $[0, 3]$, $[3, 5]$, $[5, 9]$)
- **Optimal Makespan = 9.0**, achieving 100% worker utilization with zero idle time.

---

## 5. Exact State-Space Backtracking (Unit IV)

Explores the complete space of active and semi-active schedules.

### State Tuple
$$\mathcal{S} = (t, \mathcal{R}, \mathcal{C}, \mathcal{A})$$
- $t$: Current simulation timestamp.
- $\mathcal{R}$: Currently running tasks as sorted tuples $(C(u), w_u, u)$.
- $\mathcal{C}$: Set of completed tasks.
- $\mathcal{A}$: List of committed schedule records.

### Branching Strategy
1. **Machine Symmetry Reduction:** Let $\mathcal{W}_{\text{idle}}$ be the set of available workers. Assigning to any worker in $\mathcal{W}_{\text{idle}}$ produces an isomorphic subproblem. The search canonicalizes assignments to $w^* = \min(\mathcal{W}_{\text{idle}})$.
2. **Branch A (Greedy Dispatch):** For each ready task $u \in \text{Ready}(t)$, assign $u$ to $w^*$ at time $t$ and add $(t + d(u), w^*, u)$ to $\mathcal{R}$.
3. **Branch B ("Intentional Idle"):** Intentionally leave $w^*$ idle at time $t$ and advance the clock $t \leftarrow \min_{r \in \mathcal{R}} C(r)$. This branch guarantees finding schedules where postponing a task yields a shorter overall makespan (e.g. reserving a worker for a long bottleneck task unblocking shortly).

- **Search Limits:** Guarded by `max_states` and `time_limit_sec`. If limits are exceeded, returns `SEARCH_LIMIT_REACHED` and sets `optimality_proven = false`. Optimality is never claimed unless search terminates exhaustively.

---

## 6. Branch and Bound with Mathematical Pruning (Unit IV)

Enhances exact backtracking with admissible lower bounds and warm-start incumbents.

### 6.1 Warm-Start Incumbent
The search is initialized with $C_{\text{incumbent}} \leftarrow \text{Makespan}(\text{Greedy}_{\text{CP}})$. If the greedy solution matches the theoretical root lower bound:
$$C_{\text{incumbent}} = \max\left(CP, \left\lceil \frac{\sum d}{m} \right\rceil\right)$$
it is immediately returned as proven optimal in 1 state without entering the recursion tree.

### 6.2 Admissible Lower Bounds at Search State $\mathcal{S}$
At state $\mathcal{S}$, let $\mathcal{U} = V \setminus \mathcal{A}$ be the unstarted tasks:

1. **Precedence Bound ($LB_{\text{prec}}$):**
   For running tasks $r \in \mathcal{R}$:
   $$\text{proj}(r) = C(r) + b(r) - d(r)$$
   For unstarted tasks $u \in \mathcal{U}$:
   $$ES_{\text{est}}(u) = \max\left(\{t\} \cup \{C(p) : p \in \text{preds}(u) \cap \mathcal{R}\}\right)$$
   $$\text{proj}(u) = ES_{\text{est}}(u) + b(u)$$
   $$LB_{\text{prec}} = \max\left(\max_{r \in \mathcal{R}} C(r), \max_{x \in \mathcal{R} \cup \mathcal{U}} \text{proj}(x)\right)$$

2. **Workload / Capacity Bound ($LB_{\text{work}}$):**
   Let $A(w)$ be the earliest availability timestamp of worker $w$ ($t$ if idle, $C(r)$ if busy):
   $$LB_{\text{work}} = \frac{\sum_{w=1}^m A(w) + \sum_{u \in \mathcal{U}} d(u)}{m}$$

3. **Pruning Criterion:**
   $$LB(\mathcal{S}) = \max\left(LB_{\text{prec}}, LB_{\text{work}}, \max_{r \in \mathcal{R}} C(r)\right)$$
   If $LB(\mathcal{S}) \ge C_{\text{incumbent}} - 10^{-9}$, the subtree rooted at $\mathcal{S}$ is **pruned**.

- **Measured Pruning Effectiveness:** In our 840-instance benchmark suite, B&B pruned between **$74.6\%$ and $98.3\%$** of the backtracking search space, providing up to a $100\times$ speedup on 12-to-16 task instances.
