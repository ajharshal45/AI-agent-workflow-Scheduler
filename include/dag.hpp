#ifndef DAG_HPP
#define DAG_HPP

#include <string>
#include <vector>
#include <unordered_map>
#include <stdexcept>
#include <optional>
#include <cstdint>

// Represents a single task in a workflow DAG
struct Task {
    std::string task_id;
    std::string name;
    double duration = 0.0;
    std::vector<std::string> dependencies; // Predecessor task IDs
    int priority = 0;                      // User priority (higher = more urgent)
    std::string task_type = "default";
    int input_order = 0;                   // Order of definition in input file (for LIST policy)
    bool uses_llm = false;                 // Whether this task consumes an LLM slot
    uint32_t estimated_tokens = 0;         // Estimated token consumption for rate-limit tracking
};

// Represents a full workflow definition
struct Workflow {
    std::string workflow_id;
    std::string name;
    int number_of_workers = 1;
    std::optional<int> k_llm_slots = std::nullopt; // Concurrency limit on LLM tasks (nullopt = unconstrained)
    std::optional<uint32_t> m_tpm = std::nullopt;  // Rolling Tokens-Per-Minute limit (nullopt = unconstrained)
    std::optional<uint32_t> m_rpm = std::nullopt;  // Rolling Requests-Per-Minute limit (nullopt = unconstrained)
    double window_duration_sec = 60.0;             // Sliding window horizon in seconds (default 60.0s)
    std::vector<Task> tasks;
};

// Directed Acyclic Graph data structure for scheduling
class DAG {
public:
    DAG() = default;
    explicit DAG(const std::vector<Task>& task_list);

    void add_task(const Task& task);

    bool has_task(const std::string& id) const;
    const Task& get_task(const std::string& id) const;
    const std::vector<std::string>& get_nodes() const;

    const std::vector<std::string>& get_successors(const std::string& id) const;
    const std::vector<std::string>& get_predecessors(const std::string& id) const;

    int get_indegree(const std::string& id) const;
    int get_outdegree(const std::string& id) const;
    std::unordered_map<std::string, int> get_indegree_map() const;

    size_t num_nodes() const;
    size_t num_edges() const;

private:
    std::vector<std::string> nodes_;
    std::unordered_map<std::string, Task> tasks_map_;
    std::unordered_map<std::string, std::vector<std::string>> successors_;   // u -> list of v
    std::unordered_map<std::string, std::vector<std::string>> predecessors_; // v -> list of u
    std::unordered_map<std::string, int> indegree_;
    size_t edge_count_ = 0;

    static const std::vector<std::string> empty_list_;
};

#endif // DAG_HPP
