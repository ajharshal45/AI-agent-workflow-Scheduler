#ifndef CYCLE_DETECT_HPP
#define CYCLE_DETECT_HPP

#include <string>
#include <vector>
#include "dag.hpp"

// Cycle detection result
struct CycleResult {
    bool has_cycle = false;
    std::vector<std::string> cycle_path; // Sequence of nodes forming the cycle, e.g. ["A", "B", "A"]
    std::string error_message;
};

// DFS 3-Colour Cycle Detector: O(V + E)
class CycleDetector {
public:
    static CycleResult detect_cycle(const DAG& dag);
};

#endif // CYCLE_DETECT_HPP
