# Academic References & Literature Notes

<!-- Graham 1966 (BSTJ) and Graham 1969 (SIAM J. Appl. Math.): TO VERIFY which paper contains the 9-task example; open both papers and confirm. -->

## Core Scheduling Theory

1. **Graham, R. L. (1966).** "Bounds for Certain Multiprocessing Anomalies." *Bell System Technical Journal*, 45(9), 1563–1581.
   - Proved the $(2 - 1/m)$ approximation ratio for greedy list scheduling on identical parallel processors with precedence constraints ($P \mid prec \mid C_{\max}$).
   - Discovered multiprocessing anomalies where adding capacity, shortening execution times, or relaxing constraints increases the total makespan.

2. **Graham, R. L. (1969).** "Bounds on Multiprocessing Timing Anomalies." *SIAM Journal on Applied Mathematics*, 17(2), 416–429.
   - Extended timing anomaly analysis and bounds under arbitrary task processing systems.

3. **Coffman, E. G., & Graham, R. L. (1972).** "Optimal scheduling for two-processor systems." *Acta Informatica*, 1(3), 200–213.
   - Polynomial-time $O(V^2)$ algorithm for $P2 \mid prec, p_j=1 \mid C_{\max}$.

4. **Ullman, J. D. (1975).** "NP-complete scheduling problems." *Journal of Computer and System Sciences*, 10(3), 384–393.
   - Proof that $P \mid prec \mid C_{\max}$ is strongly NP-hard even with unit processing times or $m=2$ machines.

5. **Giffler, B., & Thompson, G. L. (1960).** "Algorithms for solving production-scheduling problems." *Operations Research*, 8(4), 487–503.
   - Foundation for active schedule state space generation.
