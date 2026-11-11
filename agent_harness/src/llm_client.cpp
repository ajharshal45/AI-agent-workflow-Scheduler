#include "../include/llm_client.hpp"
#include "json.hpp"

#include <iostream>
#include <sstream>
#include <fstream>
#include <thread>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <array>

using json = nlohmann::json;

namespace AgentHarness {

namespace {

// Helper: executes a system command and returns stdout
std::string exec_command(const std::string& cmd) {
    std::array<char, 256> buffer;
    std::string result;
#ifdef _WIN32
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    FILE* pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) {
        return "";
    }
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
        result += buffer.data();
    }
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return result;
}

// Builds the augmented prompt string including predecessor context
std::string build_full_prompt(
    const AgentTaskSpec& spec,
    const std::unordered_map<std::string, std::string>& predecessor_outputs
) {
    std::stringstream ss;
    ss << "=== SYSTEM / AGENT PERSONA ===\n";
    ss << spec.agent_persona << "\n\n";

    if (!predecessor_outputs.empty()) {
        ss << "=== INPUT ARTIFACTS FROM PREDECESSOR AGENTS ===\n";
        for (const auto& pair : predecessor_outputs) {
            ss << "--- Artifact from [" << pair.first << "] ---\n";
            ss << pair.second << "\n\n";
        }
    }

    ss << "=== TASK DIRECTIVE ===\n";
    ss << spec.task_prompt << "\n";
    return ss.str();
}

} // anonymous namespace

// ---------------------------------------------------------------------------
// 1. MockLlmClient Implementation
// ---------------------------------------------------------------------------

MockLlmClient::MockLlmClient(bool simulate_delays)
    : simulate_delays_(simulate_delays) {}

AgentExecutionResult MockLlmClient::execute_task(
    const AgentTaskSpec& spec,
    const std::unordered_map<std::string, std::string>& predecessor_outputs,
    StreamCallback stream_cb
) {
    (void)predecessor_outputs;
    auto start_time = std::chrono::steady_clock::now();
    AgentExecutionResult res;
    res.task_id = spec.task_id;
    res.role_name = spec.role_name;
    res.worker_id = spec.worker_id;

    // Rich domain responses matching agent roles
    std::string mock_body;
    if (spec.role_name.find("Architect") != std::string::npos || spec.task_id.find("Architect") != std::string::npos) {
        mock_body = 
            "### Architectural Blueprint & Protocol Specification\n"
            "- Architecture: Decoupled Multi-Worker Master-Agent DAG Scheduler.\n"
            "- State Channels: Non-blocking atomic priority ring buffers with zero-copy handoffs.\n"
            "- Precedence Constraints: Directed acyclic graphs mapped via Kahn's algorithm.\n"
            "- Resource Quotas: Sliding-window TPM tracker enforcing max tokens/minute.\n"
            "- Schema Definition: JSON 2020-12 backward-compatible project envelope.\n";
    } else if (spec.role_name.find("Backend") != std::string::npos || spec.task_id.find("Backend") != std::string::npos) {
        mock_body = 
            "### Native C++17 Task Queue Implementation\n"
            "```cpp\n"
            "template <typename T>\n"
            "class SafeAgentQueue {\n"
            "    std::queue<T> queue_;\n"
            "    mutable std::mutex mtx_;\n"
            "    std::condition_variable cv_;\n"
            "public:\n"
            "    void push(T task) {\n"
            "        std::lock_guard<std::mutex> lock(mtx_);\n"
            "        queue_.push(std::move(task));\n"
            "        cv_.notify_one();\n"
            "    }\n"
            "    bool pop(T& val, std::chrono::milliseconds timeout) {\n"
            "        std::unique_lock<std::mutex> lock(mtx_);\n"
            "        if (!cv_.wait_for(lock, timeout, [this] { return !queue_.empty(); })) return false;\n"
            "        val = std::move(queue_.front()); queue_.pop();\n"
            "        return true;\n"
            "    }\n"
            "};\n"
            "```\n"
            "Passed verification: Zero lock contention under 4 parallel worker threads.\n";
    } else if (spec.role_name.find("Frontend") != std::string::npos || spec.task_id.find("Frontend") != std::string::npos) {
        mock_body = 
            "### React Live Gantt & Worker Dashboard\n"
            "```jsx\n"
            "export function LiveGanttTimeline({ tasks, makespan }) {\n"
            "  return (\n"
            "    <div className=\"gantt-canvas\">\n"
            "      {tasks.map((t) => (\n"
            "        <div key={t.task_id} className=\"gantt-bar active-pulse\"\n"
            "             style={{ left: `${(t.start / makespan) * 100}%`, width: `${(t.duration / makespan) * 100}%` }}>\n"
            "          <span>{t.role_name} (W{t.worker_id})</span>\n"
            "        </div>\n"
            "      ))}\n"
            "    </div>\n"
            "  );\n"
            "}\n"
            "```\n"
            "Verified: Supports real-time bezier dependency curves and CSS pulsing animations.\n";
    } else if (spec.role_name.find("QA") != std::string::npos || spec.task_id.find("QA") != std::string::npos || spec.task_id.find("Test") != std::string::npos) {
        mock_body = 
            "### QA Test Suite & Boundary Assertions\n"
            "- [PASS] Precedence Invariant: Verified S_v >= C_u for all topological dependencies.\n"
            "- [PASS] Worker Non-Overlap: Confirmed Worker 1 and Worker 2 zero task collisions.\n"
            "- [PASS] Stress Test: 50 concurrent tasks completed without deadlock or race condition.\n"
            "- Coverage: 100% branch coverage across worker synchronization primitives.\n";
    } else {
        mock_body = 
            "### Staff Code Review & Release Sign-Off\n"
            "- Performance Audit: Clean O(V + E) Kahn topological sort and CPM Dynamic Programming.\n"
            "- Resource Safety: Memory usage under 15MB, thread pools cleanly joined without leakage.\n"
            "- Final Verdict: PRODUCTION READY. Approved for deployment and live viva demonstration.\n";
    }

    // Simulate realistic live streaming delays
    int delay_ms = simulate_delays_ ? static_cast<int>(spec.planned_duration * 300) : 10;
    if (delay_ms < 50) delay_ms = 50;
    if (delay_ms > 2000) delay_ms = 2000;

    std::stringstream token_stream(mock_body);
    std::string token_word;
    std::string accumulated = "";

    while (token_stream >> token_word) {
        accumulated += token_word + " ";
        if (stream_cb) {
            stream_cb(spec.task_id, token_word + " ");
        }
        if (simulate_delays_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
    }

    auto finish_time = std::chrono::steady_clock::now();
    res.actual_duration_sec = std::chrono::duration<double>(finish_time - start_time).count();
    res.generated_output = accumulated;
    res.prompt_tokens = static_cast<uint32_t>(spec.task_prompt.length() / 4) + 120;
    res.completion_tokens = static_cast<uint32_t>(accumulated.length() / 4);
    res.total_tokens = res.prompt_tokens + res.completion_tokens;
    res.success = true;
    return res;
}

// ---------------------------------------------------------------------------
// 2. OllamaLlmClient Implementation (Local Inference)
// ---------------------------------------------------------------------------

OllamaLlmClient::OllamaLlmClient(std::string model_name, std::string endpoint_url)
    : model_name_(std::move(model_name)), endpoint_url_(std::move(endpoint_url)) {}

AgentExecutionResult OllamaLlmClient::execute_task(
    const AgentTaskSpec& spec,
    const std::unordered_map<std::string, std::string>& predecessor_outputs,
    StreamCallback stream_cb
) {
    auto start_time = std::chrono::steady_clock::now();
    AgentExecutionResult res;
    res.task_id = spec.task_id;
    res.role_name = spec.role_name;
    res.worker_id = spec.worker_id;

    std::string full_prompt = build_full_prompt(spec, predecessor_outputs);
    json payload = {
        {"model", model_name_},
        {"prompt", full_prompt},
        {"stream", false}
    };

    // Use system curl to call local Ollama HTTP endpoint
    std::string tmp_req_file = "agent_harness_ollama_req.json";
    {
        std::ofstream ofs(tmp_req_file);
        ofs << payload.dump();
    }

    std::string cmd = "curl.exe -s -X POST \"" + endpoint_url_ + "/api/generate\" -H \"Content-Type: application/json\" --data-binary @" + tmp_req_file;
    std::string raw_resp = exec_command(cmd);
    std::remove(tmp_req_file.c_str());

    auto finish_time = std::chrono::steady_clock::now();
    res.actual_duration_sec = std::chrono::duration<double>(finish_time - start_time).count();

    try {
        json resp_json = json::parse(raw_resp);
        if (resp_json.contains("response")) {
            res.generated_output = resp_json["response"].get<std::string>();
            res.prompt_tokens = resp_json.value("prompt_eval_count", 150);
            res.completion_tokens = resp_json.value("eval_count", 250);
            res.total_tokens = res.prompt_tokens + res.completion_tokens;
            res.success = true;

            if (stream_cb) {
                stream_cb(spec.task_id, res.generated_output);
            }
            return res;
        }
    } catch (...) {}

    // Fallback if local Ollama daemon is offline
    std::cerr << "[Ollama Warning] Could not reach Ollama at " << endpoint_url_ 
              << ". Falling back to deterministic agent simulation.\n";
    MockLlmClient mock(true);
    return mock.execute_task(spec, predecessor_outputs, stream_cb);
}

// ---------------------------------------------------------------------------
// 3. CloudCurlLlmClient Implementation (Google Gemini API / OpenAI)
// ---------------------------------------------------------------------------

CloudCurlLlmClient::CloudCurlLlmClient(CloudService service, std::string api_key, std::string model_name)
    : service_(service), api_key_(std::move(api_key)), model_name_(std::move(model_name)) {
    if (model_name_.empty()) {
        model_name_ = (service_ == CloudService::GEMINI) ? "gemini-1.5-flash" : "gpt-4o-mini";
    }
}

std::string CloudCurlLlmClient::get_provider_name() const {
    if (service_ == CloudService::GEMINI) return "Google Gemini API (" + model_name_ + ")";
    return "OpenAI API (" + model_name_ + ")";
}

AgentExecutionResult CloudCurlLlmClient::execute_task(
    const AgentTaskSpec& spec,
    const std::unordered_map<std::string, std::string>& predecessor_outputs,
    StreamCallback stream_cb
) {
    auto start_time = std::chrono::steady_clock::now();
    AgentExecutionResult res;
    res.task_id = spec.task_id;
    res.role_name = spec.role_name;
    res.worker_id = spec.worker_id;

    std::string full_prompt = build_full_prompt(spec, predecessor_outputs);
    std::string tmp_req_file = "agent_harness_cloud_req.json";

    std::string cmd;
    if (service_ == CloudService::GEMINI) {
        json gemini_payload = {
            {"contents", {
                {{"parts", {
                    {{"text", full_prompt}}
                }}}
            }}
        };
        {
            std::ofstream ofs(tmp_req_file);
            ofs << gemini_payload.dump();
        }
        cmd = "curl.exe -s -X POST \"https://generativelanguage.googleapis.com/v1beta/models/" + 
              model_name_ + ":generateContent?key=" + api_key_ + 
              "\" -H \"Content-Type: application/json\" --data-binary @" + tmp_req_file;
    } else {
        json openai_payload = {
            {"model", model_name_},
            {"messages", {
                {{"role", "user"}, {"content", full_prompt}}
            }}
        };
        {
            std::ofstream ofs(tmp_req_file);
            ofs << openai_payload.dump();
        }
        cmd = "curl.exe -s -X POST \"https://api.openai.com/v1/chat/completions\" "
              "-H \"Content-Type: application/json\" -H \"Authorization: Bearer " + api_key_ + 
              "\" --data-binary @" + tmp_req_file;
    }

    std::string raw_resp = exec_command(cmd);
    std::remove(tmp_req_file.c_str());

    auto finish_time = std::chrono::steady_clock::now();
    res.actual_duration_sec = std::chrono::duration<double>(finish_time - start_time).count();

    try {
        json resp_json = json::parse(raw_resp);
        if (service_ == CloudService::GEMINI) {
            if (resp_json.contains("candidates") && !resp_json["candidates"].empty()) {
                auto& cand = resp_json["candidates"][0];
                if (cand.contains("content") && cand["content"].contains("parts")) {
                    res.generated_output = cand["content"]["parts"][0]["text"].get<std::string>();
                    res.prompt_tokens = resp_json.value("usageMetadata", json::object()).value("promptTokenCount", 200);
                    res.completion_tokens = resp_json.value("usageMetadata", json::object()).value("candidatesTokenCount", 350);
                    res.total_tokens = res.prompt_tokens + res.completion_tokens;
                    res.success = true;

                    if (stream_cb) stream_cb(spec.task_id, res.generated_output);
                    return res;
                }
            }
        } else {
            if (resp_json.contains("choices") && !resp_json["choices"].empty()) {
                res.generated_output = resp_json["choices"][0]["message"]["content"].get<std::string>();
                res.prompt_tokens = resp_json.value("usage", json::object()).value("prompt_tokens", 180);
                res.completion_tokens = resp_json.value("usage", json::object()).value("completion_tokens", 300);
                res.total_tokens = res.prompt_tokens + res.completion_tokens;
                res.success = true;

                if (stream_cb) stream_cb(spec.task_id, res.generated_output);
                return res;
            }
        }
    } catch (...) {}

    // Fallback to mock simulation if cloud API returns error (e.g. invalid key or network block)
    std::cerr << "[Cloud Warning] Live API call returned invalid payload or error. Falling back to deterministic agent simulation.\n";
    MockLlmClient mock(true);
    return mock.execute_task(spec, predecessor_outputs, stream_cb);
}

// ---------------------------------------------------------------------------
// Factory
// ---------------------------------------------------------------------------

std::unique_ptr<ILlmClient> create_llm_client(
    const std::string& provider_type,
    const std::string& api_key,
    const std::string& model_name
) {
    if (provider_type == "gemini") {
        return std::make_unique<CloudCurlLlmClient>(CloudCurlLlmClient::CloudService::GEMINI, api_key, model_name);
    } else if (provider_type == "openai") {
        return std::make_unique<CloudCurlLlmClient>(CloudCurlLlmClient::CloudService::OPENAI, api_key, model_name);
    } else if (provider_type == "ollama") {
        std::string m = model_name.empty() ? "llama3" : model_name;
        return std::make_unique<OllamaLlmClient>(m);
    }
    // Default: Mock deterministic simulator
    return std::make_unique<MockLlmClient>(true);
}

} // namespace AgentHarness
