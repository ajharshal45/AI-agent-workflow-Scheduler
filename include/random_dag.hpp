#ifndef RANDOM_DAG_HPP
#define RANDOM_DAG_HPP

#include "dag.hpp"
#include <string>

// Synthetic DAG generator with guaranteed acyclicity
class RandomDAGGenerator {
public:
    static Workflow generate(
        int num_tasks = 8,
        double dependency_density = 0.3,
        int number_of_workers = 2,
        double min_duration = 1.0,
        double max_duration = 15.0,
        unsigned int seed = 42,
        const std::string& workflow_id = ""
    );
};

#endif // RANDOM_DAG_HPP
