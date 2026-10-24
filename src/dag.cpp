#include "dag.hpp"

const std::vector<std::string> DAG::empty_list_;

DAG::DAG(const std::vector<Task>& task_list) {
    for (const auto& task : task_list) {
        add_task(task);
    }
}

void DAG::add_task(const Task& task) {
    if (tasks_map_.find(task.task_id) == tasks_map_.end()) {
        nodes_.push_back(task.task_id);
    }
    tasks_map_[task.task_id] = task;

    // Ensure entries exist in adjacency lists
    if (successors_.find(task.task_id) == successors_.end()) {
        successors_[task.task_id] = {};
    }
    if (predecessors_.find(task.task_id) == predecessors_.end()) {
        predecessors_[task.task_id] = {};
    }
    if (indegree_.find(task.task_id) == indegree_.end()) {
        indegree_[task.task_id] = 0;
    }

    // Register incoming dependencies: dep -> task.task_id
    for (const auto& dep : task.dependencies) {
        predecessors_[task.task_id].push_back(dep);
        successors_[dep].push_back(task.task_id);
        indegree_[task.task_id]++;
        edge_count_++;
    }
}

bool DAG::has_task(const std::string& id) const {
    return tasks_map_.find(id) != tasks_map_.end();
}

const Task& DAG::get_task(const std::string& id) const {
    auto it = tasks_map_.find(id);
    if (it == tasks_map_.end()) {
        throw std::runtime_error("Task not found in DAG: " + id);
    }
    return it->second;
}

const std::vector<std::string>& DAG::get_nodes() const {
    return nodes_;
}

const std::vector<std::string>& DAG::get_successors(const std::string& id) const {
    auto it = successors_.find(id);
    if (it != successors_.end()) {
        return it->second;
    }
    return empty_list_;
}

const std::vector<std::string>& DAG::get_predecessors(const std::string& id) const {
    auto it = predecessors_.find(id);
    if (it != predecessors_.end()) {
        return it->second;
    }
    return empty_list_;
}

int DAG::get_indegree(const std::string& id) const {
    auto it = indegree_.find(id);
    if (it != indegree_.end()) {
        return it->second;
    }
    return 0;
}

int DAG::get_outdegree(const std::string& id) const {
    auto it = successors_.find(id);
    if (it != successors_.end()) {
        return static_cast<int>(it->second.size());
    }
    return 0;
}

std::unordered_map<std::string, int> DAG::get_indegree_map() const {
    return indegree_;
}

size_t DAG::num_nodes() const {
    return nodes_.size();
}

size_t DAG::num_edges() const {
    return edge_count_;
}
