#ifndef VISUALS_HPP
#define VISUALS_HPP

#include "dag.hpp"
#include "critical_path.hpp"
#include "schedule_types.hpp"
#include <string>
#include <vector>

struct BenchmarkPlotData {
    std::vector<int> task_counts;
    std::vector<double> avg_runtime_greedy_us;
    std::vector<double> avg_runtime_bnb_us;
    std::vector<double> avg_runtime_backtrack_us;
    std::vector<double> avg_states_bnb;
    std::vector<double> avg_states_backtrack;
};

// Generates self-contained SVG and HTML visualizations
class Visualizer {
public:
    // Exports layered DAG SVG with critical path highlighted in red
    static void export_dag_svg(
        const DAG& dag,
        const CriticalPathResult& cp_res,
        const std::string& filepath
    );

    // Returns Gantt chart SVG as a string (or writes to file)
    static std::string generate_gantt_svg_string(
        const ScheduleResult& sched,
        const std::string& title = "Gantt Schedule Chart"
    );

    static void export_gantt_svg(
        const ScheduleResult& sched,
        const std::string& filepath,
        const std::string& title = "Gantt Schedule Chart"
    );

    // Exports side-by-side comparison HTML embedding Gantt charts for Greedy(CP), Greedy(LPT), and B&B
    static void export_compare_html(
        const ScheduleResult& sched_cp,
        const ScheduleResult& sched_lpt,
        const ScheduleResult& sched_bnb,
        const std::string& filepath,
        const std::string& workflow_title = "Workflow Scheduling Comparison"
    );

    // Exports benchmark curve plot as SVG
    static void export_benchmark_plot_svg(
        const BenchmarkPlotData& plot_data,
        const std::string& filepath
    );
};

#endif // VISUALS_HPP
