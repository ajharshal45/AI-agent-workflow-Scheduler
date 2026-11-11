#ifndef LLM_CLIENT_HPP
#define LLM_CLIENT_HPP

#include "agent_types.hpp"
#include <string>
#include <memory>
#include <functional>

namespace AgentHarness {

// Callback type for real-time streaming output to the terminal or UI
using StreamCallback = std::function<void(const std::string& task_id, const std::string& token_chunk)>;

// Abstract interface for LLM backends
class ILlmClient {
public:
    virtual ~ILlmClient() = default;

    // Dispatches a prompt with predecessor context to the LLM backend
    virtual AgentExecutionResult execute_task(
        const AgentTaskSpec& spec,
        const std::unordered_map<std::string, std::string>& predecessor_outputs,
        StreamCallback stream_cb = nullptr
    ) = 0;

    virtual std::string get_provider_name() const = 0;
};

// 1. Mock LLM Client: 100% offline, zero API keys, realistic autonomous agent code & markdown generation
class MockLlmClient : public ILlmClient {
public:
    explicit MockLlmClient(bool simulate_delays = true);

    AgentExecutionResult execute_task(
        const AgentTaskSpec& spec,
        const std::unordered_map<std::string, std::string>& predecessor_outputs,
        StreamCallback stream_cb = nullptr
    ) override;

    std::string get_provider_name() const override { return "Mock Simulator (Deterministic Offline)"; }

private:
    bool simulate_delays_;
};

// 2. Ollama LLM Client: Local inference via localhost:11434 (Llama 3, Mistral, Phi-3, Qwen)
class OllamaLlmClient : public ILlmClient {
public:
    explicit OllamaLlmClient(std::string model_name = "llama3", std::string endpoint_url = "http://127.0.0.1:11434");

    AgentExecutionResult execute_task(
        const AgentTaskSpec& spec,
        const std::unordered_map<std::string, std::string>& predecessor_outputs,
        StreamCallback stream_cb = nullptr
    ) override;

    std::string get_provider_name() const override { return "Local Ollama (" + model_name_ + ")"; }

private:
    std::string model_name_;
    std::string endpoint_url_;
};

// 3. Cloud LLM Client: Calls Google Gemini API or OpenAI using native system curl (zero OpenSSL requirement)
class CloudCurlLlmClient : public ILlmClient {
public:
    enum class CloudService { GEMINI, OPENAI };

    CloudCurlLlmClient(CloudService service, std::string api_key, std::string model_name = "");

    AgentExecutionResult execute_task(
        const AgentTaskSpec& spec,
        const std::unordered_map<std::string, std::string>& predecessor_outputs,
        StreamCallback stream_cb = nullptr
    ) override;

    std::string get_provider_name() const override;

private:
    CloudService service_;
    std::string api_key_;
    std::string model_name_;
};

// Factory helper to instantiate clients from CLI arguments
std::unique_ptr<ILlmClient> create_llm_client(
    const std::string& provider_type,
    const std::string& api_key = "",
    const std::string& model_name = ""
);

} // namespace AgentHarness

#endif // LLM_CLIENT_HPP
