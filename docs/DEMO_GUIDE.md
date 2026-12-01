# 5-Minute Professor Demonstration Guide & Demo Script

This guide provides an exact, step-by-step walkthrough for presenting the **AI Agent Workflow Scheduler** in an academic evaluation or viva presentation.

---

## Quick Reference: 5-Minute Presentation Outline

| Time | Action | What to Say / Show | Key DAA Takeaway |
| :--- | :--- | :--- | :--- |
| **0:00 - 1:00** | Problem Statement & Architecture | Show DAG formulation ($P \mid prec, \text{res} \mid C_{\max}$) & pure C++17 engine. | Strongly NP-hard RCPSP problem. |
| **1:00 - 2:00** | Dynamic Programming Critical Path | Run `./scheduler cpm sample_data/research_workflow.json` | Forward/Backward DP pass in $O(V+E)$. |
| **2:00 - 3:00** | Greedy Sub-optimality | Run `./scheduler compare sample_data/research_pipeline_llm.json 2 --k 1` | Greedy gives 36s; BnB achieves optimal 33s. |
| **3:00 - 4:00** | Graham's Scheduling Anomaly | Run `./scheduler anomaly sample_data/graham_anomaly.json` | Adding workers paradoxically increases makespan (12s $\to$ 15s). |
| **4:00 - 5:00** | Interactive GUI or Benchmark Table | Show React timeline or CI verification artifact. | Clean validation & verifiable proof. |

---

## 1. Live Terminal CLI Script (Option A - Preferred)

Open PowerShell or Bash in the project root:

### Step 1: Validate DAG & Compute Critical Path
```powershell
./scheduler cpm sample_data/research_workflow.json
```
- **What to say**:
  > *"First, our C++17 engine verifies DAG acyclicity using a 3-color DFS traversal ($O(V+E)$). Then it performs Kahn's topological sort and a Dynamic Programming forward and backward pass to compute Earliest Start ($ES$), Latest Finish ($LF$), and Slack for every task. The Critical Path consists of tasks with zero slack."*

### Step 2: Demonstrate Greedy Sub-optimality vs. Branch & Bound
```powershell
./scheduler compare sample_data/research_pipeline_llm.json 2 --k 1
```
- **What to say**:
  > *"Here we have 2 workers and an LLM rate-limit of $K=1$ slot. Greedy dispatch rules (like Critical Path priority) make a myopic choice and yield a makespan of 36.0 seconds. Our Branch and Bound optimizer uses admissible dynamic lower bounds ($LB_{\text{prec}}$, $LB_{\text{work}}$, and $LB_{\text{LLM}}$) with integer ceiling bounds. It prunes the search space and discovers the proven optimal makespan of 33.0 seconds—an 8.3% improvement."*

### Step 3: Demonstrate Graham's Timing Anomaly (1966)
```powershell
./scheduler anomaly sample_data/graham_anomaly.json
```
- **What to say**:
  > *"Ronald Graham proved in 1966 that greedy list schedulers on parallel machines can exhibit anomalies where adding resources worsens performance. Notice here: with 2 workers, the makespan is 12 seconds. When we add a 3rd worker, the makespan actually increases to 15 seconds! This occurs because the extra worker greedily consumes non-critical tasks out of topological sync, delaying the critical chain."*

### Step 4: Demonstrate $K$-Slot LLM Contention Scaling
```powershell
./scheduler compare sample_data/research_pipeline_llm_w4.json 4 --k 1
./scheduler compare sample_data/research_pipeline_llm_w4.json 4 --k 2
./scheduler compare sample_data/research_pipeline_llm_w4.json 4 --k unset
```
- **What to say**:
  > *"Here we scale workers to $W=4$ and observe the effect of LLM rate-limiting:
  > - With $K=1$ slot: Bottlenecked by LLM serialization $\to$ Makespan = 33s.
  > - With $K=2$ slots: Double the LLM throughput $\to$ Makespan drops to 24s.
  > - With $K$ unconstrained: Limited only by workers $\to$ Makespan drops to 21s."*

---

## 2. Interactive Web GUI Demonstration (Option B)

If you wish to demonstrate the visual frontend:

### Start the C++17 Backend Server:
```powershell
./scheduler_server.exe 127.0.0.1 8000
```

### Start the React Frontend:
```powershell
cd frontend
npm run dev
```
Open **`http://localhost:5173/`** in your browser:
1. **DAG Explorer**: Show the interactive topological graph and glowing critical path.
2. **Gantt / Schedule View**: Show the worker swimlanes ($W_1, W_2$) and highlighted LLM tasks.
3. **Comparison Tab**: Side-by-side visual bar charts showing Greedy vs. Branch & Bound makespan.
4. **$K$-Slot Slider**: Adjust $K$ from 1 to 3 and watch tasks shift dynamically on the timeline!

---

## 3. Fallback Plan (If College PC Blocks `.exe` Running)

College lab machines often block running newly compiled `.exe` files via Windows AppLocker or group policies. If that happens:

1. **Open GitHub Actions in your browser**:
   - Go to your repository: `https://github.com/aiharshal45/AI-agent-workflow-Scheduler/actions`
   - Click on the latest green run of **CI**.
   - Show the evaluator the clean green checks for:
     - `Build & Test (Ubuntu)`
     - `Build Server & Smoke Test (Windows MSYS2/MinGW)`
2. **Show the CI Output Artifact (`cli-results.txt`)**:
   - Under the CI run artifacts, open `cli-results.txt`.
   - It contains the exact automated run outputs of all 6 benchmark cases executed cleanly in the cloud runner!
3. **Show `docs/BENCHMARKS.md` and `docs/VIVA_PREP.md`**:
   - Walk the evaluator through the mathematical proofs and the verified benchmark tables.
