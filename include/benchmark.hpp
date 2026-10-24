#ifndef BENCHMARK_HPP
#define BENCHMARK_HPP

#include <string>
#include <vector>

struct BenchmarkConfig {
    std::vector<int> task_counts = {4, 6, 8, 10, 12, 14, 16};
    std::vector<int> worker_counts = {2, 3, 4};
    std::vector<double> densities = {0.2, 0.5};
    int seeds_per_config = 20;
    std::string csv_output_file = "results.csv";
    std::string plot_output_file = "bench_plot.svg";
};

// Algorithmic benchmark suite runner
class BenchmarkRunner {
public:
    static void run(const BenchmarkConfig& config = BenchmarkConfig());
};

#endif // BENCHMARK_HPP
