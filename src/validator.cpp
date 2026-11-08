#include "validator.hpp"
#include <unordered_set>
#include <algorithm>

ValidationResult Validator::validate(const Workflow& workflow) {
    ValidationResult result;

    // 1. Empty workflow check
    if (workflow.tasks.empty()) {
        result.valid = false;
        result.message = "Validation failed: workflow is empty.";
        result.errors.push_back("Workflow cannot be empty; it must contain at least one task.");
        return result;
    }

    // 2. Worker count check
    if (workflow.number_of_workers < 1) {
        result.valid = false;
        result.errors.push_back("Invalid worker count (" + std::to_string(workflow.number_of_workers) +
                                "). Must be at least 1.");
    }

    // 2b. LLM slots check (if set, must be >= 1; warn if K >= workers)
    if (workflow.k_llm_slots.has_value()) {
        int k = workflow.k_llm_slots.value();
        if (k < 1) {
            result.valid = false;
            result.errors.push_back("Invalid k_llm_slots (" + std::to_string(k) +
                                    "). When set, k_llm_slots must be an integer >= 1.");
        } else if (k >= workflow.number_of_workers) {
            result.warnings.push_back("k_llm_slots (" + std::to_string(k) +
                                      ") is greater than or equal to worker count (" +
                                      std::to_string(workflow.number_of_workers) +
                                      "); the LLM slot limit cannot bind.");
        }
    }

    // 3. Duplicate task IDs check
    std::unordered_set<std::string> seen_ids;
    std::vector<std::string> duplicate_ids;
    for (const auto& task : workflow.tasks) {
        if (seen_ids.find(task.task_id) != seen_ids.end()) {
            if (std::find(duplicate_ids.begin(), duplicate_ids.end(), task.task_id) == duplicate_ids.end()) {
                duplicate_ids.push_back(task.task_id);
            }
        }
        seen_ids.insert(task.task_id);
    }
    if (!duplicate_ids.empty()) {
        result.valid = false;
        std::string dup_msg = "Duplicate task IDs found: ";
        for (size_t i = 0; i < duplicate_ids.size(); ++i) {
            dup_msg += (i > 0 ? ", " : "") + duplicate_ids[i];
        }
        result.errors.push_back(dup_msg);
    }

    // 4, 5, 6. Task-level validations
    for (const auto& task : workflow.tasks) {
        // Duration check (> 0)
        if (task.duration <= 0.0) {
            result.valid = false;
            result.errors.push_back("Task '" + task.task_id + "' has non-positive duration (" +
                                    std::to_string(task.duration) + "). Duration must be positive.");
        }

        // Dependencies check
        for (const auto& dep : task.dependencies) {
            // Self-dependency
            if (dep == task.task_id) {
                result.valid = false;
                result.errors.push_back("Task '" + task.task_id + "' cannot depend on itself (self-dependency).");
            }
            // Missing dependency
            else if (seen_ids.find(dep) == seen_ids.end()) {
                result.valid = false;
                result.errors.push_back("Task '" + task.task_id + "' depends on missing task '" + dep + "'.");
            }
        }
    }

    if (!result.valid) {
        result.message = "Workflow contains structural validation errors.";
    } else {
        result.message = "Workflow structural validation passed.";
    }

    return result;
}
