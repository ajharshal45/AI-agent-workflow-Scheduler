#include "visuals.hpp"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cmath>

namespace {
    std::string format_time(double t) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1) << t;
        return oss.str();
    }
}

void Visualizer::export_dag_svg(
    const DAG& dag,
    const CriticalPathResult& cp_res,
    const std::string& filepath
) {
    const auto& nodes = dag.get_nodes();
    if (nodes.empty()) return;

    // 1. Compute layer / rank for each node (longest distance in edges from any source)
    std::unordered_map<std::string, int> layer;
    for (const auto& u : cp_res.topological_order) {
        int max_p_layer = -1;
        for (const auto& p : dag.get_predecessors(u)) {
            if (layer[p] > max_p_layer) max_p_layer = layer[p];
        }
        layer[u] = max_p_layer + 1;
    }

    int max_layer = 0;
    for (const auto& pair : layer) {
        if (pair.second > max_layer) max_layer = pair.second;
    }

    std::vector<std::vector<std::string>> layer_nodes(max_layer + 1);
    for (const auto& u : nodes) {
        layer_nodes[layer[u]].push_back(u);
    }

    // Critical set of nodes and critical edges
    std::unordered_set<std::string> crit_nodes(cp_res.critical_tasks.begin(), cp_res.critical_tasks.end());
    std::unordered_set<std::string> crit_edges;
    for (size_t i = 0; i + 1 < cp_res.critical_path.size(); ++i) {
        crit_edges.insert(cp_res.critical_path[i] + "->" + cp_res.critical_path[i + 1]);
    }

    // Geometry layout
    const double node_w = 90.0;
    const double node_h = 44.0;
    const double layer_gap_x = 130.0;
    const double node_gap_y = 65.0;
    const double margin_x = 50.0;
    const double margin_y = 60.0;

    size_t max_nodes_in_layer = 0;
    for (const auto& l_vec : layer_nodes) {
        if (l_vec.size() > max_nodes_in_layer) max_nodes_in_layer = l_vec.size();
    }

    double width = margin_x * 2 + (max_layer) * (node_w + layer_gap_x) + node_w;
    double height = margin_y * 2 + (max_nodes_in_layer > 0 ? (max_nodes_in_layer - 1) * (node_h + node_gap_y) : 0) + node_h + 40.0;
    if (width < 600.0) width = 600.0;
    if (height < 350.0) height = 350.0;

    std::unordered_map<std::string, std::pair<double, double>> node_pos;
    for (int l = 0; l <= max_layer; ++l) {
        const auto& l_vec = layer_nodes[l];
        double total_layer_h = l_vec.size() * node_h + (l_vec.size() > 0 ? (l_vec.size() - 1) * node_gap_y : 0);
        double start_y = margin_y + (height - margin_y * 2 - 40.0 - total_layer_h) / 2.0;
        double x = margin_x + l * (node_w + layer_gap_x);

        for (size_t idx = 0; idx < l_vec.size(); ++idx) {
            double y = start_y + idx * (node_h + node_gap_y);
            node_pos[l_vec[idx]] = {x, y};
        }
    }

    std::ofstream out(filepath);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << width << "\" height=\"" << height
        << "\" viewBox=\"0 0 " << width << " " << height << "\" style=\"background:#ffffff; font-family:sans-serif;\">\n";

    // Arrow markers
    out << "  <defs>\n";
    out << "    <marker id=\"arrow-gray\" viewBox=\"0 0 10 10\" refX=\"9\" refY=\"5\" markerWidth=\"6\" markerHeight=\"6\" orient=\"auto-start-reverse\">\n";
    out << "      <path d=\"M 0 1 L 10 5 L 0 9 z\" fill=\"#94a3b8\" />\n";
    out << "    </marker>\n";
    out << "    <marker id=\"arrow-red\" viewBox=\"0 0 10 10\" refX=\"9\" refY=\"5\" markerWidth=\"7\" markerHeight=\"7\" orient=\"auto-start-reverse\">\n";
    out << "      <path d=\"M 0 1 L 10 5 L 0 9 z\" fill=\"#dc2626\" />\n";
    out << "    </marker>\n";
    out << "  </defs>\n";

    // Title
    out << "  <text x=\"" << (width / 2.0) << "\" y=\"30\" text-anchor=\"middle\" font-size=\"16\" font-weight=\"bold\" fill=\"#1e293b\">"
        << "Workflow DAG (Critical Path: " << format_time(cp_res.project_duration) << ")</text>\n";

    // Draw Edges
    for (const auto& u : nodes) {
        auto u_pos = node_pos[u];
        double ux = u_pos.first + node_w;
        double uy = u_pos.second + node_h / 2.0;

        for (const auto& v : dag.get_successors(u)) {
            auto v_pos = node_pos[v];
            double vx = v_pos.first;
            double vy = v_pos.second + node_h / 2.0;

            bool is_crit_edge = (crit_edges.find(u + "->" + v) != crit_edges.end());
            std::string stroke_color = is_crit_edge ? "#dc2626" : "#94a3b8";
            double stroke_width = is_crit_edge ? 3.0 : 1.5;
            std::string marker_id = is_crit_edge ? "arrow-red" : "arrow-gray";

            // Bezier curve
            double dx = (vx - ux) / 2.0;
            out << "  <path d=\"M " << ux << " " << uy << " C " << (ux + dx) << " " << uy
                << " " << (vx - dx) << " " << vy << " " << vx << " " << vy << "\" "
                << "fill=\"none\" stroke=\"" << stroke_color << "\" stroke-width=\"" << stroke_width
                << "\" marker-end=\"url(#" << marker_id << ")\" />\n";
        }
    }

    // Draw Nodes
    for (const auto& u : nodes) {
        auto pos = node_pos[u];
        bool is_crit = (crit_nodes.find(u) != crit_nodes.end());
        std::string fill_color = is_crit ? "#fee2e2" : "#f1f5f9";
        std::string stroke_color = is_crit ? "#dc2626" : "#64748b";
        std::string text_color = is_crit ? "#991b1b" : "#0f172a";
        double stroke_width = is_crit ? 2.5 : 1.5;

        const auto& t = dag.get_task(u);

        out << "  <g transform=\"translate(" << pos.first << "," << pos.second << ")\">\n";
        out << "    <rect width=\"" << node_w << "\" height=\"" << node_h << "\" rx=\"6\" ry=\"6\" "
            << "fill=\"" << fill_color << "\" stroke=\"" << stroke_color << "\" stroke-width=\"" << stroke_width << "\" />\n";
        out << "    <text x=\"" << (node_w / 2.0) << "\" y=\"18\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"bold\" fill=\""
            << text_color << "\">" << u << "</text>\n";
        out << "    <text x=\"" << (node_w / 2.0) << "\" y=\"34\" text-anchor=\"middle\" font-size=\"10\" fill=\"#64748b\">"
            << "d=" << format_time(t.duration) << "</text>\n";
        out << "  </g>\n";
    }

    // Legend
    double leg_y = height - 20.0;
    out << "  <g transform=\"translate(" << margin_x << "," << leg_y << ")\">\n";
    out << "    <line x1=\"0\" y1=\"-5\" x2=\"25\" y2=\"-5\" stroke=\"#dc2626\" stroke-width=\"3\" marker-end=\"url(#arrow-red)\"/>\n";
    out << "    <text x=\"32\" y=\"-1\" font-size=\"11\" fill=\"#1e293b\">Critical Path (Zero Slack)</text>\n";
    out << "    <line x1=\"220\" y1=\"-5\" x2=\"245\" y2=\"-5\" stroke=\"#94a3b8\" stroke-width=\"1.5\" marker-end=\"url(#arrow-gray)\"/>\n";
    out << "    <text x=\"252\" y=\"-1\" font-size=\"11\" fill=\"#64748b\">Regular Dependency</text>\n";
    out << "  </g>\n";

    out << "</svg>\n";
}

std::string Visualizer::generate_gantt_svg_string(
    const ScheduleResult& sched,
    const std::string& title
) {
    int m = sched.number_of_workers;
    double makespan = sched.makespan > 0.0 ? sched.makespan : 1.0;

    const double lane_h = 42.0;
    const double lane_gap = 16.0;
    const double margin_l = 75.0;
    const double margin_r = 40.0;
    const double margin_t = 65.0;
    const double margin_b = 60.0;

    const double chart_w = 640.0;
    double width = margin_l + chart_w + margin_r;
    double height = margin_t + m * (lane_h + lane_gap) + margin_b;

    double time_scale = chart_w / makespan;

    std::ostringstream out;
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << width << "\" height=\"" << height
        << "\" viewBox=\"0 0 " << width << " " << height << "\" style=\"background:#ffffff; font-family:sans-serif;\">\n";

    // Title & Subtitle
    out << "  <text x=\"" << (width / 2.0) << "\" y=\"28\" text-anchor=\"middle\" font-size=\"15\" font-weight=\"bold\" fill=\"#1e293b\">"
        << title << "</text>\n";
    out << "  <text x=\"" << (width / 2.0) << "\" y=\"46\" text-anchor=\"middle\" font-size=\"11\" fill=\"#64748b\">"
        << "Makespan: " << format_time(sched.makespan) << " | Utilization: "
        << std::fixed << std::setprecision(1) << (sched.worker_utilization * 100.0) << "%"
        << " | Proven Optimal: " << (sched.optimality_proven ? "Yes" : "No") << "</text>\n";

    // Background lanes & Worker Labels
    for (int w = 1; w <= m; ++w) {
        double y = margin_t + (w - 1) * (lane_h + lane_gap);
        // Worker label
        out << "  <text x=\"" << (margin_l - 12.0) << "\" y=\"" << (y + lane_h / 2.0 + 4.0)
            << "\" text-anchor=\"end\" font-size=\"12\" font-weight=\"bold\" fill=\"#334155\">W" << w << "</text>\n";

        // Lane track
        out << "  <rect x=\"" << margin_l << "\" y=\"" << y << "\" width=\"" << chart_w << "\" height=\"" << lane_h
            << "\" rx=\"4\" fill=\"#f8fafc\" stroke=\"#e2e8f0\" stroke-width=\"1\"/>\n";
    }

    // Time Axis grid lines and labels
    int num_ticks = 10;
    double tick_step = makespan / num_ticks;
    if (tick_step < 1.0) tick_step = 1.0;
    else tick_step = std::ceil(tick_step);

    double axis_y = margin_t + m * (lane_h + lane_gap) + 4.0;
    for (double t = 0.0; t <= makespan + 1e-9; t += tick_step) {
        double x = margin_l + t * time_scale;
        if (x > margin_l + chart_w + 1e-9) break;

        out << "  <line x1=\"" << x << "\" y1=\"" << margin_t << "\" x2=\"" << x << "\" y2=\"" << axis_y
            << "\" stroke=\"#e2e8f0\" stroke-dasharray=\"2,2\" />\n";
        out << "  <line x1=\"" << x << "\" y1=\"" << axis_y << "\" x2=\"" << x << "\" y2=\"" << (axis_y + 5.0)
            << "\" stroke=\"#64748b\" stroke-width=\"1\" />\n";
        out << "  <text x=\"" << x << "\" y=\"" << (axis_y + 18.0)
            << "\" text-anchor=\"middle\" font-size=\"10\" fill=\"#64748b\">" << format_time(t) << "</text>\n";
    }

    // Scheduled Task Blocks
    for (const auto& st : sched.tasks) {
        int w = st.worker_index;
        double y = margin_t + (w - 1) * (lane_h + lane_gap);
        double x = margin_l + st.start_time * time_scale;
        double bw = st.duration * time_scale;

        std::string fill_color = st.is_critical ? "#dc2626" : "#2563eb";
        std::string stroke_color = st.is_critical ? "#b91c1c" : "#1d4ed8";

        out << "  <g>\n";
        out << "    <title>Task " << st.task_id << " [" << format_time(st.start_time) << " -> "
            << format_time(st.finish_time) << "] (d=" << format_time(st.duration) << ")</title>\n";
        out << "    <rect x=\"" << x << "\" y=\"" << (y + 3.0) << "\" width=\"" << bw << "\" height=\"" << (lane_h - 6.0)
            << "\" rx=\"4\" fill=\"" << fill_color << "\" stroke=\"" << stroke_color << "\" stroke-width=\"1.5\" />\n";

        // Label if block is wide enough
        if (bw >= 24.0) {
            out << "    <text x=\"" << (x + bw / 2.0) << "\" y=\"" << (y + lane_h / 2.0 + 4.0)
                << "\" text-anchor=\"middle\" font-size=\"11\" font-weight=\"bold\" fill=\"#ffffff\">"
                << st.task_id << "</text>\n";
        }
        out << "  </g>\n";
    }

    // Legend at bottom
    double leg_y = height - 18.0;
    out << "  <g transform=\"translate(" << margin_l << "," << leg_y << ")\">\n";
    out << "    <rect x=\"0\" y=\"-8\" width=\"12\" height=\"12\" rx=\"2\" fill=\"#dc2626\" />\n";
    out << "    <text x=\"18\" y=\"2\" font-size=\"10\" fill=\"#1e293b\">Critical Path Task</text>\n";
    out << "    <rect x=\"150\" y=\"-8\" width=\"12\" height=\"12\" rx=\"2\" fill=\"#2563eb\" />\n";
    out << "    <text x=\"168\" y=\"2\" font-size=\"10\" fill=\"#1e293b\">Standard Task</text>\n";
    out << "  </g>\n";

    out << "</svg>\n";
    return out.str();
}

void Visualizer::export_gantt_svg(
    const ScheduleResult& sched,
    const std::string& filepath,
    const std::string& title
) {
    std::string svg = generate_gantt_svg_string(sched, title);
    std::ofstream out(filepath);
    out << svg;
}

void Visualizer::export_compare_html(
    const ScheduleResult& sched_cp,
    const ScheduleResult& sched_lpt,
    const ScheduleResult& sched_bnb,
    const std::string& filepath,
    const std::string& workflow_title
) {
    double opt_makespan = sched_bnb.makespan;
    double gap_cp = opt_makespan > 0.0 ? ((sched_cp.makespan - opt_makespan) / opt_makespan * 100.0) : 0.0;
    double gap_lpt = opt_makespan > 0.0 ? ((sched_lpt.makespan - opt_makespan) / opt_makespan * 100.0) : 0.0;

    std::string svg_cp = generate_gantt_svg_string(sched_cp, "Greedy (Critical Path Policy)");
    std::string svg_lpt = generate_gantt_svg_string(sched_lpt, "Greedy (Longest Processing Time Policy)");
    std::string svg_bnb = generate_gantt_svg_string(sched_bnb, "Branch & Bound (Proven Optimal)");

    std::ofstream out(filepath);
    out << "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n";
    out << "  <meta charset=\"UTF-8\">\n  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n";
    out << "  <title>" << workflow_title << " - Scheduling Comparison</title>\n";
    out << "  <style>\n";
    out << "    body { font-family: system-ui, -apple-system, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; padding: 24px; }\n";
    out << "    .container { max-width: 1200px; margin: 0 auto; }\n";
    out << "    h1 { font-size: 26px; font-weight: 700; margin-bottom: 8px; color: #38bdf8; }\n";
    out << "    .subtitle { font-size: 14px; color: #94a3b8; margin-bottom: 24px; }\n";
    out << "    .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(280px, 1fr)); gap: 16px; margin-bottom: 24px; }\n";
    out << "    .card { background: #1e293b; border-radius: 8px; padding: 16px; border: 1px solid #334155; }\n";
    out << "    .card h3 { font-size: 15px; margin-top: 0; color: #94a3b8; text-transform: uppercase; letter-spacing: 0.5px; }\n";
    out << "    .metric { font-size: 28px; font-weight: 700; color: #f8fafc; margin: 4px 0; }\n";
    out << "    .badge-opt { display: inline-block; padding: 2px 8px; font-size: 11px; font-weight: 600; border-radius: 4px; background: #059669; color: #fff; }\n";
    out << "    .badge-sub { display: inline-block; padding: 2px 8px; font-size: 11px; font-weight: 600; border-radius: 4px; background: #d97706; color: #fff; }\n";
    out << "    table { width: 100%; border-collapse: collapse; margin-bottom: 32px; background: #1e293b; border-radius: 8px; overflow: hidden; }\n";
    out << "    th, td { padding: 12px 16px; text-align: left; border-bottom: 1px solid #334155; font-size: 14px; }\n";
    out << "    th { background: #0f172a; color: #94a3b8; font-weight: 600; }\n";
    out << "    tr:last-child td { border-bottom: none; }\n";
    out << "    .svg-section { background: #ffffff; border-radius: 8px; padding: 16px; margin-bottom: 20px; overflow-x: auto; box-shadow: 0 4px 6px -1px rgba(0,0,0,0.1); }\n";
    out << "    .chart-label { font-size: 14px; font-weight: 600; color: #0f172a; margin-bottom: 8px; }\n";
    out << "  </style>\n</head>\n<body>\n";
    out << "<div class=\"container\">\n";
    out << "  <h1>" << workflow_title << "</h1>\n";
    out << "  <div class=\"subtitle\">Algorithmic Comparison: Event-Driven Greedy vs Exact Branch and Bound (P | prec | Cmax)</div>\n";

    // Summary Metric Cards
    out << "  <div class=\"grid\">\n";
    out << "    <div class=\"card\">\n";
    out << "      <h3>Branch &amp; Bound (Optimal)</h3>\n";
    out << "      <div class=\"metric\">" << format_time(sched_bnb.makespan) << "s</div>\n";
    out << "      <span class=\"badge-opt\">PROVEN OPTIMAL</span>\n";
    out << "      <div style=\"font-size:12px; color:#94a3b8; margin-top:8px;\">States explored: " << sched_bnb.states_explored << " (pruned: " << sched_bnb.states_pruned << ")</div>\n";
    out << "    </div>\n";

    out << "    <div class=\"card\">\n";
    out << "      <h3>Greedy (Critical Path)</h3>\n";
    out << "      <div class=\"metric\">" << format_time(sched_cp.makespan) << "s</div>\n";
    if (std::abs(sched_cp.makespan - opt_makespan) < 1e-9) {
        out << "      <span class=\"badge-opt\">OPTIMAL (0% GAP)</span>\n";
    } else {
        out << "      <span class=\"badge-sub\">GAP: +" << std::fixed << std::setprecision(1) << gap_cp << "%</span>\n";
    }
    out << "      <div style=\"font-size:12px; color:#94a3b8; margin-top:8px;\">Utilization: " << std::fixed << std::setprecision(1) << (sched_cp.worker_utilization * 100.0) << "%</div>\n";
    out << "    </div>\n";

    out << "    <div class=\"card\">\n";
    out << "      <h3>Greedy (LPT)</h3>\n";
    out << "      <div class=\"metric\">" << format_time(sched_lpt.makespan) << "s</div>\n";
    if (std::abs(sched_lpt.makespan - opt_makespan) < 1e-9) {
        out << "      <span class=\"badge-opt\">OPTIMAL (0% GAP)</span>\n";
    } else {
        out << "      <span class=\"badge-sub\">GAP: +" << std::fixed << std::setprecision(1) << gap_lpt << "%</span>\n";
    }
    out << "      <div style=\"font-size:12px; color:#94a3b8; margin-top:8px;\">Utilization: " << std::fixed << std::setprecision(1) << (sched_lpt.worker_utilization * 100.0) << "%</div>\n";
    out << "    </div>\n";
    out << "  </div>\n";

    // Comparison Table
    out << "  <table>\n";
    out << "    <thead><tr><th>Metric</th><th>Greedy (CP)</th><th>Greedy (LPT)</th><th>Branch &amp; Bound</th></tr></thead>\n";
    out << "    <tbody>\n";
    out << "      <tr><td><strong>Makespan (Cmax)</strong></td><td>" << format_time(sched_cp.makespan) << "</td><td>" << format_time(sched_lpt.makespan) << "</td><td><strong>" << format_time(sched_bnb.makespan) << "</strong></td></tr>\n";
    out << "      <tr><td><strong>Precedence Lower Bound (CP)</strong></td><td>" << format_time(sched_bnb.precedence_lower_bound) << "</td><td>" << format_time(sched_bnb.precedence_lower_bound) << "</td><td>" << format_time(sched_bnb.precedence_lower_bound) << "</td></tr>\n";
    out << "      <tr><td><strong>Capacity Lower Bound (Work/m)</strong></td><td>" << format_time(sched_bnb.workload_lower_bound) << "</td><td>" << format_time(sched_bnb.workload_lower_bound) << "</td><td>" << format_time(sched_bnb.workload_lower_bound) << "</td></tr>\n";
    out << "      <tr><td><strong>Optimality Gap</strong></td><td>" << (std::abs(sched_cp.makespan - opt_makespan) < 1e-9 ? "0.0%" : ("+" + format_time(sched_cp.makespan - opt_makespan) + " (" + format_time(gap_cp) + "%)")) << "</td>";
    out << "<td>" << (std::abs(sched_lpt.makespan - opt_makespan) < 1e-9 ? "0.0%" : ("+" + format_time(sched_lpt.makespan - opt_makespan) + " (" + format_time(gap_lpt) + "%)")) << "</td><td>0.0% (Exact)</td></tr>\n";
    out << "      <tr><td><strong>Worker Utilization</strong></td><td>" << format_time(sched_cp.worker_utilization * 100.0) << "%</td><td>" << format_time(sched_lpt.worker_utilization * 100.0) << "%</td><td>" << format_time(sched_bnb.worker_utilization * 100.0) << "%</td></tr>\n";
    out << "      <tr><td><strong>States Explored</strong></td><td>" << sched_cp.states_explored << "</td><td>" << sched_lpt.states_explored << "</td><td>" << sched_bnb.states_explored << "</td></tr>\n";
    out << "      <tr><td><strong>States Pruned</strong></td><td>-</td><td>-</td><td>" << sched_bnb.states_pruned << "</td></tr>\n";
    out << "      <tr><td><strong>Runtime (&mu;s)</strong></td><td>" << sched_cp.runtime_us << " &mu;s</td><td>" << sched_lpt.runtime_us << " &mu;s</td><td>" << sched_bnb.runtime_us << " &mu;s</td></tr>\n";
    out << "    </tbody>\n";
    out << "  </table>\n";

    // Embed SVGs
    out << "  <div class=\"svg-section\">\n" << svg_bnb << "\n  </div>\n";
    out << "  <div class=\"svg-section\">\n" << svg_cp << "\n  </div>\n";
    out << "  <div class=\"svg-section\">\n" << svg_lpt << "\n  </div>\n";

    out << "</div>\n</body>\n</html>\n";
}

void Visualizer::export_benchmark_plot_svg(
    const BenchmarkPlotData& plot_data,
    const std::string& filepath
) {
    const double width = 850.0;
    const double height = 520.0;
    const double margin_l = 80.0;
    const double margin_r = 80.0;
    const double margin_t = 60.0;
    const double margin_b = 60.0;

    const double plot_w = width - margin_l - margin_r;
    const double half_h = (height - margin_t - margin_b - 30.0) / 2.0;

    // Top plot: Runtime (us)
    // Bottom plot: States Explored
    std::ofstream out(filepath);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << width << "\" height=\"" << height
        << "\" viewBox=\"0 0 " << width << " " << height << "\" style=\"background:#ffffff; font-family:sans-serif;\">\n";

    out << "  <text x=\"" << (width / 2.0) << "\" y=\"30\" text-anchor=\"middle\" font-size=\"16\" font-weight=\"bold\" fill=\"#1e293b\">"
        << "Algorithmic Scalability: Runtime &amp; Search Space vs Task Count</text>\n";

    if (plot_data.task_counts.empty()) {
        out << "</svg>\n";
        return;
    }

    int min_n = plot_data.task_counts.front();
    int max_n = plot_data.task_counts.back();
    if (min_n == max_n) max_n = min_n + 1;

    auto x_coord = [&](int n) -> double {
        return margin_l + (static_cast<double>(n - min_n) / (max_n - min_n)) * plot_w;
    };

    // Plot 1: Runtime
    double max_rt = 100.0;
    for (double v : plot_data.avg_runtime_greedy_us) if (v > max_rt) max_rt = v;
    for (double v : plot_data.avg_runtime_bnb_us) if (v > max_rt) max_rt = v;
    for (double v : plot_data.avg_runtime_backtrack_us) if (v > max_rt) max_rt = v;

    double p1_top = margin_t;
    double p1_bot = p1_top + half_h;

    out << "  <!-- Runtime Plot Title -->\n";
    out << "  <text x=\"" << margin_l << "\" y=\"" << (p1_top - 10.0) << "\" font-size=\"12\" font-weight=\"bold\" fill=\"#334155\">"
        << "A. Mean Execution Runtime (&mu;s)</text>\n";

    // Axes for Plot 1
    out << "  <rect x=\"" << margin_l << "\" y=\"" << p1_top << "\" width=\"" << plot_w << "\" height=\"" << half_h
        << "\" fill=\"#f8fafc\" stroke=\"#cbd5e1\" />\n";

    // Horizontal grid lines
    for (int i = 0; i <= 4; ++i) {
        double y = p1_bot - (static_cast<double>(i) / 4.0) * half_h;
        double val = (static_cast<double>(i) / 4.0) * max_rt;
        out << "  <line x1=\"" << margin_l << "\" y1=\"" << y << "\" x2=\"" << (margin_l + plot_w) << "\" y2=\"" << y
            << "\" stroke=\"#e2e8f0\" stroke-dasharray=\"2,2\" />\n";
        out << "  <text x=\"" << (margin_l - 8.0) << "\" y=\"" << (y + 4.0) << "\" text-anchor=\"end\" font-size=\"10\" fill=\"#64748b\">"
            << static_cast<long long>(val) << "</text>\n";
    }

    auto y_rt = [&](double rt) -> double {
        return p1_bot - (rt / max_rt) * half_h;
    };

    // Draw lines for greedy, bnb, backtrack
    auto draw_line = [&](const std::vector<double>& vals, const std::string& color, int stroke_w) {
        out << "  <polyline fill=\"none\" stroke=\"" << color << "\" stroke-width=\"" << stroke_w << "\" points=\"";
        for (size_t i = 0; i < plot_data.task_counts.size() && i < vals.size(); ++i) {
            out << x_coord(plot_data.task_counts[i]) << "," << y_rt(vals[i]) << " ";
        }
        out << "\"/>\n";
        for (size_t i = 0; i < plot_data.task_counts.size() && i < vals.size(); ++i) {
            out << "  <circle cx=\"" << x_coord(plot_data.task_counts[i]) << "\" cy=\"" << y_rt(vals[i])
                << "\" r=\"3.5\" fill=\"" << color << "\" />\n";
        }
    };

    draw_line(plot_data.avg_runtime_greedy_us, "#059669", 2);
    draw_line(plot_data.avg_runtime_bnb_us, "#2563eb", 2);
    draw_line(plot_data.avg_runtime_backtrack_us, "#dc2626", 2);

    // Plot 2: States Explored
    double p2_top = p1_bot + 35.0;
    double p2_bot = p2_top + half_h;

    double max_states = 100.0;
    for (double v : plot_data.avg_states_bnb) if (v > max_states) max_states = v;
    for (double v : plot_data.avg_states_backtrack) if (v > max_states) max_states = v;

    out << "  <!-- States Plot Title -->\n";
    out << "  <text x=\"" << margin_l << "\" y=\"" << (p2_top - 10.0) << "\" font-size=\"12\" font-weight=\"bold\" fill=\"#334155\">"
        << "B. States Explored (Exponential Growth &amp; B&amp;B Pruning Reduction)</text>\n";

    out << "  <rect x=\"" << margin_l << "\" y=\"" << p2_top << "\" width=\"" << plot_w << "\" height=\"" << half_h
        << "\" fill=\"#f8fafc\" stroke=\"#cbd5e1\" />\n";

    for (int i = 0; i <= 4; ++i) {
        double y = p2_bot - (static_cast<double>(i) / 4.0) * half_h;
        double val = (static_cast<double>(i) / 4.0) * max_states;
        out << "  <line x1=\"" << margin_l << "\" y1=\"" << y << "\" x2=\"" << (margin_l + plot_w) << "\" y2=\"" << y
            << "\" stroke=\"#e2e8f0\" stroke-dasharray=\"2,2\" />\n";
        out << "  <text x=\"" << (margin_l - 8.0) << "\" y=\"" << (y + 4.0) << "\" text-anchor=\"end\" font-size=\"10\" fill=\"#64748b\">"
            << static_cast<long long>(val) << "</text>\n";
    }

    auto y_st = [&](double st) -> double {
        return p2_bot - (st / max_states) * half_h;
    };

    auto draw_states_line = [&](const std::vector<double>& vals, const std::string& color) {
        out << "  <polyline fill=\"none\" stroke=\"" << color << "\" stroke-width=\"2\" points=\"";
        for (size_t i = 0; i < plot_data.task_counts.size() && i < vals.size(); ++i) {
            out << x_coord(plot_data.task_counts[i]) << "," << y_st(vals[i]) << " ";
        }
        out << "\"/>\n";
        for (size_t i = 0; i < plot_data.task_counts.size() && i < vals.size(); ++i) {
            out << "  <circle cx=\"" << x_coord(plot_data.task_counts[i]) << "\" cy=\"" << y_st(vals[i])
                << "\" r=\"3.5\" fill=\"" << color << "\" />\n";
        }
    };

    draw_states_line(plot_data.avg_states_bnb, "#2563eb");
    draw_states_line(plot_data.avg_states_backtrack, "#dc2626");

    // X-axis ticks along bottom
    for (int n : plot_data.task_counts) {
        double x = x_coord(n);
        out << "  <line x1=\"" << x << "\" y1=\"" << p2_bot << "\" x2=\"" << x << "\" y2=\"" << (p2_bot + 5.0)
            << "\" stroke=\"#64748b\" stroke-width=\"1\" />\n";
        out << "  <text x=\"" << x << "\" y=\"" << (p2_bot + 18.0)
            << "\" text-anchor=\"middle\" font-size=\"10\" fill=\"#64748b\">" << n << "</text>\n";
    }
    out << "  <text x=\"" << (margin_l + plot_w / 2.0) << "\" y=\"" << (p2_bot + 35.0)
        << "\" text-anchor=\"middle\" font-size=\"11\" font-weight=\"bold\" fill=\"#334155\">Number of Tasks (|V|)</text>\n";

    // Legend
    out << "  <g transform=\"translate(" << (width - margin_r - 260.0) << ", 42)\">\n";
    out << "    <line x1=\"0\" y1=\"0\" x2=\"15\" y2=\"0\" stroke=\"#059669\" stroke-width=\"2\"/>\n";
    out << "    <circle cx=\"7.5\" cy=\"0\" r=\"3\" fill=\"#059669\" />\n";
    out << "    <text x=\"20\" y=\"4\" font-size=\"10\" fill=\"#1e293b\">Greedy (CP)</text>\n";

    out << "    <line x1=\"90\" y1=\"0\" x2=\"105\" y2=\"0\" stroke=\"#2563eb\" stroke-width=\"2\"/>\n";
    out << "    <circle cx=\"97.5\" cy=\"0\" r=\"3\" fill=\"#2563eb\" />\n";
    out << "    <text x=\"110\" y=\"4\" font-size=\"10\" fill=\"#1e293b\">Branch &amp; Bound</text>\n";

    out << "    <line x1=\"200\" y1=\"0\" x2=\"215\" y2=\"0\" stroke=\"#dc2626\" stroke-width=\"2\"/>\n";
    out << "    <circle cx=\"207.5\" cy=\"0\" r=\"3\" fill=\"#dc2626\" />\n";
    out << "    <text x=\"220\" y=\"4\" font-size=\"10\" fill=\"#1e293b\">Backtracking</text>\n";
    out << "  </g>\n";

    out << "</svg>\n";
}
