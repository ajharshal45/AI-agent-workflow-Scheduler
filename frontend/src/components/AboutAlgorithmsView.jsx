import React from 'react';
import { BookOpen, GitFork, Clock, Zap, ShieldCheck, DollarSign, RefreshCw } from 'lucide-react';

export default function AboutAlgorithmsView() {
  return (
    <div className="animate-fade-in" style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem', maxWidth: '1100px', margin: '0 auto', paddingBottom: '3rem' }}>
      <div className="card">
        <h2 style={{ fontSize: '1.5rem', fontWeight: 800, marginBottom: '0.5rem', display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
          <BookOpen size={22} style={{ color: 'var(--primary)' }} /> DAA Academic Algorithmic Reference
        </h2>
        <p style={{ color: 'var(--text-secondary)', fontSize: '0.9rem', lineHeight: 1.6 }}>
          Comprehensive documentation of mathematical foundations, recurrence relations, complexity proofs, and scheduling theorems implemented in native C++17 for the AI Agent Workflow Scheduler project.
        </p>
      </div>

      {/* 1. DAG Engine & Graph Algorithms */}
      <div className="card">
        <h3 className="card-title" style={{ color: 'var(--cyan)', marginBottom: '0.75rem' }}>
          <GitFork size={18} /> 1. Graph Structural Algorithms (Phase 1)
        </h3>
        <div style={{ display: 'flex', flexDirection: 'column', gap: '1rem', fontSize: '0.875rem', color: 'var(--text-secondary)' }}>
          <div>
            <strong style={{ color: 'var(--text-primary)' }}>A. Graph Engine (Adjacency &amp; Predecessors):</strong>
            <p>
              Workflows are modeled as a Directed Acyclic Graph <code>G = (V, E)</code>, where vertices <code>V</code> represent agent tasks with positive durations <code>d(v) &gt; 0</code>, and directed edges <code>(u, v) &isin; E</code> denote that task <code>u</code> must finish before task <code>v</code> starts.
            </p>
            <p className="mono" style={{ fontSize: '0.8rem', color: 'var(--text-muted)' }}>
              Complexity: Construction O(V + E) time, O(V + E) space.
            </p>
          </div>

          <div>
            <strong style={{ color: 'var(--text-primary)' }}>B. DFS 3-State Cycle Detection:</strong>
            <p>
              Uses vertex coloring: WHITE (0 = unvisited), GRAY (1 = currently on active recursion call stack), and BLACK (2 = fully processed). Encountering a GRAY vertex identifies a back-edge, proving a directed cycle.
            </p>
            <p className="mono" style={{ fontSize: '0.8rem', color: 'var(--text-muted)' }}>
              Complexity: O(V + E) time, O(V) recursion stack space.
            </p>
          </div>

          <div>
            <strong style={{ color: 'var(--text-primary)' }}>C. Kahn's Topological Sort:</strong>
            <p>
              Maintains an in-degree map. Initial sources (in-degree 0) are placed in a queue. Dequeuing vertex <code>u</code> decrements in-degrees of successors <code>v</code>. When in-degree reaches 0, <code>v</code> enters the queue. If total dequeued nodes &lt; |V|, a cycle exists.
            </p>
            <p className="mono" style={{ fontSize: '0.8rem', color: 'var(--text-muted)' }}>
              Complexity: O(V + E) time, O(V) space.
            </p>
          </div>
        </div>
      </div>

      {/* 2. Dynamic Programming Critical Path */}
      <div className="card">
        <h3 className="card-title" style={{ color: 'var(--amber)', marginBottom: '0.75rem' }}>
          <Clock size={18} /> 2. Dynamic Programming Critical Path Method (CPM)
        </h3>
        <div style={{ fontSize: '0.875rem', color: 'var(--text-secondary)', display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
          <p>
            Computes earliest and latest start/finish boundaries and identifies the precedence-only lower bound (<code>C_max</code> under unlimited workers).
          </p>
          <div style={{ background: 'rgba(0,0,0,0.3)', padding: '1rem', borderRadius: 'var(--radius-md)', fontFamily: 'var(--font-mono)', fontSize: '0.8rem' }}>
            <div>1. Forward Pass (Topological order):</div>
            <div>   ES(u) = 0 if Preds(u) is empty, else max &#123; EF(p) : p &isin; Preds(u) &#125;</div>
            <div>   EF(u) = ES(u) + d(u)</div>
            <div>   Cmax = max &#123; EF(u) : u &isin; V &#125;</div>
            <div style={{ marginTop: '0.5rem' }}>2. Reverse Pass (Reverse Topological order):</div>
            <div>   LF(u) = Cmax if Succs(u) is empty, else min &#123; LS(s) : s &isin; Succs(u) &#125;</div>
            <div>   LS(u) = LF(u) - d(u)</div>
            <div>   Total Slack(u) = LS(u) - ES(u) = LF(u) - EF(u)</div>
            <div style={{ marginTop: '0.5rem' }}>3. Critical Tasks &amp; Path:</div>
            <div>   Task u is critical iff Slack(u) == 0. Sequence of zero-slack edges forms the Critical Path.</div>
          </div>
          <p className="mono" style={{ fontSize: '0.8rem', color: 'var(--text-muted)' }}>
            Complexity: O(V + E) time, O(V) space.
          </p>
        </div>
      </div>

      {/* 3. NP-Hardness and Graham's List Scheduling */}
      <div className="card">
        <h3 className="card-title" style={{ color: 'var(--cyan)', marginBottom: '0.75rem' }}>
          <Zap size={18} /> 3. Parallel Machine Scheduling &amp; Graham's List Scheduling (Phase 2)
        </h3>
        <div style={{ fontSize: '0.875rem', color: 'var(--text-secondary)', display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
          <p>
            Under Graham's notation, our problem is denoted <strong>P | prec | Cmax</strong> (identical parallel machines with arbitrary precedence constraints to minimize makespan).
          </p>
          <p>
            <strong>NP-Hardness:</strong> J.D. Ullman (1975) proved that P | prec | Cmax is NP-hard in general: 2 machines with durations in &#123;1, 2&#125;, or arbitrary m with unit execution times. Hence, no polynomial-time exact algorithm exists for the general problem unless P = NP.
          </p>
          <p>
            <strong>Graham's List Scheduling Heuristic (1966):</strong> Whenever a worker becomes idle, assign the highest-priority ready task. Graham proved the approximation ratio:
          </p>
          <div className="mono" style={{ background: 'rgba(0,0,0,0.3)', padding: '0.65rem 1rem', borderRadius: 'var(--radius-sm)', color: '#a5b4fc', fontSize: '0.85rem' }}>
            C_list &le; (2 - 1/m) &times; C_opt
          </div>
          <p>
            <strong>Greedy is Not Optimal:</strong> Local priority decisions (such as picking a longer remaining path) can trap the scheduler into suboptimal interleavings.
          </p>
          <p>
            <strong>Graham's Anomaly:</strong> Increasing worker count (e.g. from m=3 to m=4), shortening task durations, or relaxing precedence constraints can counterintuitively <em>increase</em> the list schedule makespan!
          </p>
        </div>
      </div>

      {/* 4. Exact Backtracking & Branch and Bound */}
      <div className="card">
        <h3 className="card-title" style={{ color: 'var(--emerald)', marginBottom: '0.75rem' }}>
          <ShieldCheck size={18} /> 4. Exact Backtracking &amp; Branch &amp; Bound Pruning (Phases 3 &amp; 4)
        </h3>
        <div style={{ fontSize: '0.875rem', color: 'var(--text-secondary)', display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
          <p>
            <strong>Active Schedule Search Space:</strong> A schedule is active if no task can be made to start earlier without delaying another task or violating constraints. Giffler &amp; Thompson (1960) proved that the set of active schedules is a dominant set containing at least one global optimal schedule for makespan minimization.
          </p>
          <p>
            <strong>Branch &amp; Bound Mathematical Lower Bounds:</strong>
          </p>
          <div style={{ background: 'rgba(0,0,0,0.3)', padding: '1rem', borderRadius: 'var(--radius-md)', fontFamily: 'var(--font-mono)', fontSize: '0.8rem', display: 'flex', flexDirection: 'column', gap: '0.5rem' }}>
            <div>
              <strong>1. Precedence Chain Lower Bound (LB_prec):</strong>
              <br />
              LB_prec = max( &#123; F(u) + b(u) - d(u) : u running &#125; &cup; &#123; ES_est(u) + b(u) : u unstarted &#125; )
            </div>
            <div>
              <strong>2. Workload / Capacity Lower Bound (LB_workload):</strong>
              <br />
              LB_workload = ( &sum; A(w) + &sum;_{'{'}u unstarted{'}'} d(u) ) / m
            </div>
            <div>
              <strong>3. Sliding-Window Token Lower Bound (LB_token):</strong>
              <br />
              LB_token = min S_i + (&lceil; &sum; &tau; / M_TPM &rceil; - 1) &times; W + min p_j
            </div>
            <div>
              <strong>4. Composite Pruning Rule:</strong>
              <br />
              LB(node) = max( LB_prec, LB_workload, LB_token, max_running F(u) )
              <br />
              If LB(node) &ge; Incumbent_Makespan: PRUNE SUBTREE!
            </div>
          </div>
          <p>
            By initializing the incumbent with the Greedy schedule makespan, Branch &amp; Bound achieves orders-of-magnitude pruning compared to exhaustive Backtracking while guaranteeing mathematical optimality.
          </p>
        </div>
      </div>

      {/* 5. Production Extensions: Multi-Mode Cost Optimization & Token Tracking */}
      <div className="card">
        <h3 className="card-title" style={{ color: 'var(--primary)', marginBottom: '0.75rem' }}>
          <DollarSign size={18} /> 5. Multi-Mode Cost Optimization &amp; Sliding-Window Rate Limiting
        </h3>
        <div style={{ fontSize: '0.875rem', color: 'var(--text-secondary)', display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
          <p>
            <strong>Multi-Mode RCPSP &amp; Discrete Time-Cost Trade-Off (DTCTP):</strong> Each agent task can be dispatched to different LLM tiers (e.g. Fast/Cheaper vs Large/Higher Quality).
          </p>
          <div style={{ background: 'rgba(0,0,0,0.3)', padding: '1rem', borderRadius: 'var(--radius-md)', fontFamily: 'var(--font-mono)', fontSize: '0.8rem' }}>
            <div>Cost-Time Objective Function: J(&alpha;) = &alpha; &times; (C_max / C_max_base) + (1 - &alpha;) &times; (Cost / Cost_base)</div>
            <div style={{ marginTop: '0.5rem' }}>Critical-Path Slack Crashing Algorithm:</div>
            <div>1. Initialize all tasks in minimum-cost mode.</div>
            <div>2. Compute CPM critical path. Identify critical task with highest crashing efficiency: &Delta;d / &Delta;Cost.</div>
            <div>3. Upgrade mode to compress makespan; recompute CPM until budget exhausted or Pareto frontier sweep complete.</div>
          </div>
        </div>
      </div>

      {/* 6. Bounded Acyclic Graph Unrolling */}
      <div className="card">
        <h3 className="card-title" style={{ color: 'var(--text-primary)', marginBottom: '0.75rem' }}>
          <RefreshCw size={18} /> 6. Cyclic Multi-Agent Loops via Bounded DAG Unrolling
        </h3>
        <div style={{ fontSize: '0.875rem', color: 'var(--text-secondary)', display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
          <p>
            Real-world agent workflows frequently contain feedback/retry cycles (e.g., Code Gen &rarr; Unit Test Fail &rarr; Fix Code). Standard topological sorting requires acyclicity.
          </p>
          <p>
            Our engine handles cyclic feedback by <strong>Bounded Acyclic Graph Unrolling</strong>: unrolling each cyclic component up to a maximum recursion bound <code>B</code> with geometric failure probability discounting <code>Pr(k) = p_fail^(k-1)</code>, preserving strict DAG mathematical properties for CPM and Branch &amp; Bound.
          </p>
        </div>
      </div>
    </div>
  );
}