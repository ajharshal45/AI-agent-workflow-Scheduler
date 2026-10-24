#include "random_dag.hpp"
#include <random>
#include <cmath>
#include <algorithm>

Workflow RandomDAGGenerator::generate(
    int num_tasks,
    double dependency_density,
    int number_of_workers,
    double min_duration,
    double max_duration,
    unsigned int seed,
    const std::string& workflow_id
) {
    Workflow wf;
    wf.workflow_id = workflow_id.empty() ? ("synth_" + std::to_string(num_tasks) + "t_" + std::to_string(seed)) : workflow_id;
    wf.name = "Synthetic DAG (" + std::to_string(num_tasks) + " tasks, seed " + std::to_string(seed) + ")";
    wf.number_of_workers = std::max(1, number_of_workers);

    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> edge_dist(0.0, 1.0);
    std::uniform_real_distribution<double> dur_dist(min_duration, max_duration);
    std::uniform_int_distribution<int> prio_dist(1, 5);

    std::vector<std::string> task_ids;
    task_ids.reserve(num_tasks);
    for (int i = 0; i < num_tasks; ++i) {
        task_ids.push_back("T" + std::to_string(i + 1));
    }

    std::vector<std::vector<std::string>> predecessors(num_tasks);

    // Strictly forward edges: only i -> j where i < j (j depends on i)
    for (int j = 1; j < num_tasks; ++j) {
        for (int i = 0; i < j; ++i) {
            if (edge_dist(rng) < dependency_density) {
                predecessors[j].push_back(task_ids[i]);
            }
        }
    }

    for (int i = 0; i < num_tasks; ++i) {
        Task t;
        t.task_id = task_ids[i];
        t.name = "Task " + std::to_string(i + 1);
        // Round duration to 1 decimal place for realistic clean numbers
        double raw_dur = dur_dist(rng);
        t.duration = std::round(raw_dur * 10.0) / 10.0;
        if (t.duration <= 0.0) t.duration = 1.0;
        t.priority = prio_dist(rng);
        t.input_order = i;
        t.dependencies = predecessors[i];
        wf.tasks.push_back(t);
    }

    return wf;
}
