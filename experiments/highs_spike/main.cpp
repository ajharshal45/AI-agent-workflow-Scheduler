#include <iostream>
#include <vector>
#include <cmath>
#include <cstdlib>

#if __has_include(<highs/Highs.h>)
#include <highs/Highs.h>
#else
#include "Highs.h"
#endif

int main() {
    std::cout << "=================================================\n";
    std::cout << " HiGHS 0-1 Integer Linear Programming Spike\n";
    std::cout << " Maximize: 5*x1 + 4*x2 + 3*x3\n";
    std::cout << " Subject to:\n";
    std::cout << "   2*x1 + 3*x2 +   x3 <= 5\n";
    std::cout << "     x1 +   x2 +   x3 <= 2\n";
    std::cout << "   x1, x2, x3 in {0, 1}\n";
    std::cout << "=================================================\n\n";

    Highs highs;

    // Set objective sense to MAXIMIZE
    highs.changeObjectiveSense(ObjSense::kMaximize);

    // Add binary variables x1 (col 0), x2 (col 1), x3 (col 2)
    // Bounds [0.0, 1.0]
    highs.addVar(0.0, 1.0);
    highs.addVar(0.0, 1.0);
    highs.addVar(0.0, 1.0);

    // Set objective coefficients (costs)
    highs.changeColCost(0, 5.0);
    highs.changeColCost(1, 4.0);
    highs.changeColCost(2, 3.0);

    // Set integrality to Integer (binary bounds [0, 1] + Integer = 0-1 variable)
    highs.changeColIntegrality(0, HighsVarType::kInteger);
    highs.changeColIntegrality(1, HighsVarType::kInteger);
    highs.changeColIntegrality(2, HighsVarType::kInteger);

    // Constraint 1: 2*x1 + 3*x2 + 1*x3 <= 5
    {
        double row_lower = -kHighsInf;
        double row_upper = 5.0;
        HighsInt num_nz = 3;
        std::vector<HighsInt> indices = {0, 1, 2};
        std::vector<double> values = {2.0, 3.0, 1.0};
        highs.addRow(row_lower, row_upper, num_nz, indices.data(), values.data());
    }

    // Constraint 2: 1*x1 + 1*x2 + 1*x3 <= 2
    {
        double row_lower = -kHighsInf;
        double row_upper = 2.0;
        HighsInt num_nz = 3;
        std::vector<HighsInt> indices = {0, 1, 2};
        std::vector<double> values = {1.0, 1.0, 1.0};
        highs.addRow(row_lower, row_upper, num_nz, indices.data(), values.data());
    }

    // Solve model
    HighsStatus run_status = highs.run();
    HighsModelStatus model_status = highs.getModelStatus();

    std::cout << "Solver Run Status: " << highs.statusToString(run_status) << "\n";
    std::cout << "Model Status:      " << highs.modelStatusToString(model_status) << "\n";

    if (model_status != HighsModelStatus::kOptimal) {
        std::cerr << "ERROR: Model was not solved to optimality!\n";
        return 1;
    }

    const HighsSolution& solution = highs.getSolution();
    const HighsInfo& info = highs.getInfo();

    double obj_val = info.objective_function_value;
    double x1 = solution.col_value[0];
    double x2 = solution.col_value[1];
    double x3 = solution.col_value[2];

    std::cout << "Objective Value:   " << obj_val << "\n";
    std::cout << "Variable Values:\n";
    std::cout << "  x1 = " << x1 << "\n";
    std::cout << "  x2 = " << x2 << "\n";
    std::cout << "  x3 = " << x3 << "\n\n";

    // Verification check:
    // The correct answer is objective 9 with x1 = 1, x2 = 1, x3 = 0.
    // Exit with an error if the objective is not 9.
    if (std::abs(obj_val - 9.0) > 1e-6) {
        std::cerr << "ERROR: Objective value " << obj_val << " != expected 9.0!\n";
        return 1;
    }

    if (std::abs(x1 - 1.0) > 1e-6 || std::abs(x2 - 1.0) > 1e-6 || std::abs(x3 - 0.0) > 1e-6) {
        std::cerr << "ERROR: Solution vector (" << x1 << ", " << x2 << ", " << x3
                  << ") != expected (1, 1, 0)!\n";
        return 1;
    }

    std::cout << "SUCCESS: Objective is exactly 9 with x1 = 1, x2 = 1, x3 = 0. HiGHS spike passed!\n";
    return 0;
}
