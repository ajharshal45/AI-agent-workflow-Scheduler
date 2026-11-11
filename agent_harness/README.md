# Autonomous Multi-Agent Live Execution Harness (C++17)

## Overview
The `agent_harness/` module is an **isolated, standalone execution engine** built strictly in native **C++17** (zero Python, zero external solver dependencies).

While the main C++ scheduler serves as the **mathematical brain** (computing minimum makespan, Critical Path, and Branch & Bound lower bounds under $P \mid prec, K \mid C_{\max}$), this harness acts as the **execution dispatcher**:
1. Computes the optimal schedule using the native C++ scheduler.
2. Spawns $W$ concurrent OS threads (`std::thread`) matching the planned worker slots.
3. Enforces task dependency barriers ($\forall u \in \text{Pred}(v), S_v \ge C_u$).
4. Feeds outputs from completed predecessor agents into successor agent prompts.
5. Dispatches prompts to live LLMs or deterministic mock agents.
6. Compares **Planned (C++ Optimal) vs Actual (Live Execution)** start/finish times and token counts.
7. Exports an execution trace JSON (`execution_trace.json`).

---

## Modularity Note
> [!NOTE]
> This folder is **completely decoupled** from the core project.
> If you or your teammates ever wish to remove this harness, simply delete the `agent_harness/` directory and `agent_harness_runner.exe`. The core C++ scheduler, unit test suites, server, and React frontend will continue to function without any modifications.

---

## Supported LLM Providers

| Provider Flag | Mode | Network | Description |
| :--- | :--- | :--- | :--- |
| `--provider mock` | **Deterministic Simulator** (Default) | 100% Offline | Zero API keys, zero network lag. Streams realistic technical artifacts and timed worker delays. Ideal for viva/college demos. |
| `--provider gemini` | **Google Gemini API** | Internet | Calls Google's Gemini models (e.g. `gemini-1.5-flash` or `gemini-1.5-pro`) using native system curl. |
| `--provider openai` | **OpenAI API** | Internet | Calls OpenAI models (e.g. `gpt-4o-mini` or `gpt-4o`) via system curl. |
| `--provider ollama` | **Local Ollama** | Localhost | Connects to local Ollama daemon (`http://127.0.0.1:11434`) running models like `llama3`, `mistral`, or `phi3`. |

---

## How to Build & Run

### 1. Build the Binary
From the project root:
```powershell
powershell -ExecutionPolicy Bypass -File agent_harness/build_harness.ps1
```

### 2. Run Deterministic Mock Live Run (Recommended for Demo)
```powershell
.\agent_harness_runner.exe --workflow agent_harness/sample_workflows/fullstack_ai_team.json --workers 2 --provider mock
```

### 3. Run with Real Google Gemini API Key
```powershell
.\agent_harness_runner.exe --workflow agent_harness/sample_workflows/fullstack_ai_team.json --workers 2 --provider gemini --api-key YOUR_GEMINI_KEY --model gemini-1.5-flash
```

### 4. Run with Local Ollama (Free & Local)
```powershell
.\agent_harness_runner.exe --workflow agent_harness/sample_workflows/fullstack_ai_team.json --workers 2 --provider ollama --model llama3
```

---

## Output Files
- `agent_harness/execution_trace.json`: Machine-readable execution trace recording planned vs actual timestamps, worker IDs, generated outputs, and token counts.
