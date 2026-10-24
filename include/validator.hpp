#ifndef VALIDATOR_HPP
#define VALIDATOR_HPP

#include <string>
#include <vector>
#include "dag.hpp"

// Result of workflow structural validation
struct ValidationResult {
    bool valid = true;
    std::string message;
    std::vector<std::string> errors;
};

// Static semantic and structural validator for Workflows
class Validator {
public:
    static ValidationResult validate(const Workflow& workflow);
};

#endif // VALIDATOR_HPP
