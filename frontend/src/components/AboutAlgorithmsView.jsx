import React, { useState } from 'react';
import { BookOpen, GitFork, Clock, Zap, ShieldCheck, DollarSign, RefreshCw, ChevronRight, RotateCcw } from 'lucide-react';

export default function AboutAlgorithmsView() {
  // Graham's Bound Calculator State
  const [grahamM, setGrahamM] = useState(3);

  // Kahn's Algorithm Step-by-Step State
  // Example DAG: T1 -> T2, T1 -> T3, T2 -> T4, T3 -> T4, T4 -> T5
  const kahnSteps = [
    {
      step: 0,
      description: 'Initial state: Calculate in-degrees for all tasks. T1 has in-degree 0 and enters the queue.',
      queue: ['T1'],
      activeNode: null,
      inDegrees: { T1: 0, T2: 1, T3: 1, T4: 2, T5: 1 },
      topologicalOrder: [],
    },
    {
      step: 1,
      description: 'Dequeue T1. Append T1 to order. Decrement in-degree of successors T2 and T3. Both reach in-degree 0 and enter the queue.',
      queue: ['T2', 'T3'],
      activeNode: 'T1',
      inDegrees: { T1: 0, T2: 0, T3: 0, T4: 2, T5: 1 },
      topologicalOrder: ['T1'],
    },
    {
      step: 2,
      description: 'Dequeue T2. Append T2 to order. Decrement in-degree of successor T4 (2 -> 1). T4 is not zero yet.',
      queue: ['T3'],
      activeNode: 'T2',
      inDegrees: { T1: 0, T2: 0, T3: 0, T4: 1, T5: 1 },
      topologicalOrder: ['T1', 'T2'],
    },
    {
      step: 3,
      description: 'Dequeue T3. Append T3 to order. Decrement in-degree of successor T4 (1 -> 0). T4 reaches in-degree 0 and enters the queue.',
      queue: ['T4'],
      activeNode: 'T3',
      inDegrees: { T1: 0, T2: 0, T3: 0, T4: 0, T5: 1 },
      topologicalOrder: ['T1', 'T2', 'T3'],
    },
    {
      step: 4,
      description: 'Dequeue T4. Append T4 to order. Decrement in-degree of successor T5 (1 -> 0). T5 reaches in-degree 0 and enters the queue.',
      queue: ['T5'],
      activeNode: 'T4',
      inDegrees: { T1: 0, T2: 0, T3: 0, T4: 0, T5: 0 },
      topologicalOrder: ['T1', 'T2', 'T3', 'T4'],
    },
    {
      step: 5,
      description: 'Dequeue T5. Append T5 to order. T5 has no successors. Queue is empty. All 5 nodes linearized without cycles!',
      queue: [],
      activeNode: 'T5',
      inDegrees: { T1: 0, T2: 0, T3: 0, T4: 0, T5: 0 },
      topologicalOrder: ['T1', 'T2', 'T3', 'T4', 'T5'],
    },
  ];

  const [currentKahnStep, setCurrentKahnStep] = useState(0);
  const activeKahn = kahnSteps[currentKahnStep];

  const grahamRatio = 2 - 1 / grahamM;
  const worstCaseExcessPct = ((1 - 1 / grahamM) * 100).toFixed(1);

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
          <GitFork size={18} /> 1. Graph Structural Algorithms &amp; Kahn's Linearization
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

          {/* Kahn's Queue Step-by-Step Visualizer */}
          <div style={{ background: 'rgba(0,0,0,0.3)', padding: '1.25rem', borderRadius: 'var(--radius-md)', border: '1px solid var(--border-subtle)', marginTop: '0.5rem' }}>
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.5rem', marginBottom: '0.75rem' }}>
              <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
                <span className="badge badge-primary" style={{ fontSize: '0.75rem' }}>
                  Step {activeKahn.step} of 5
                </span>
                <strong style={{ color: '#fff', fontSize: '0.95rem' }}>
                  Kahn's In-Degree Zero Queue Step-by-Step Trace
                </strong>
              </div>

              <div style={{ display: 'flex', gap: '0.5rem' }}>
                <button
                  type="button"
                  className="btn btn-secondary btn-sm"
                  onClick={() => setCurrentKahnStep((prev) => Math.max(0, prev - 1))}
                  disabled={currentKahnStep === 0}
                >
                  Previous
                </button>
                <button
                  type="button"
                  className="btn btn-primary btn-sm"
                  onClick={() => setCurrentKahnStep((prev) => Math.min(kahnSteps.length - 1, prev + 1))}
                  disabled={currentKahnStep === kahnSteps.length - 1}
                >
                  Next Step <ChevronRight size={14} />
                </button>
                <button
                  type="button"
                  className="btn btn-secondary btn-sm"
                  onClick={() => setCurrentKahnStep(0)}
                  title="Reset trace to step 0"
                >
                  <RotateCcw size={14} />
                </button>
              </div>
            </div>

            <p style={{ color: 'var(--text-primary)', fontSize: '0.825rem', marginBottom: '1rem', background: 'rgba(255,255,255,0.03)', padding: '0.5rem 0.75rem', borderRadius: 'var(--radius-sm)' }}>
              {activeKahn.description}
            </p>

            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(160px, 1fr))', gap: '1rem' }}>
              <div>
                <span style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase' }}>In-Degree Table:</span>
                <div style={{ display: 'flex', gap: '0.35rem', marginTop: '0.35rem', flexWrap: 'wrap' }}>
                  {Object.entries(activeKahn.inDegrees).map(([node, deg]) => (
                    <div
                      key={node}
                      className="mono"
                      style={{
                        padding: '0.25rem 0.5rem',
                        borderRadius: 4,
                        fontSize: '0.75rem',
                        background: deg === 0 ? 'rgba(16, 185, 129, 0.2)' : 'rgba(255,255,255,0.06)',
                        border: deg === 0 ? '1px solid var(--emerald)' : '1px solid var(--border-subtle)',
                        color: deg === 0 ? 'var(--emerald)' : 'var(--text-secondary)',
                      }}
                    >
                      {node}: {deg}
                    </div>
                  ))}
                </div>
              </div>

              <div>
                <span style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase' }}>Queue Q (in-deg = 0):</span>
                <div style={{ display: 'flex', gap: '0.35rem', marginTop: '0.35rem' }}>
                  {activeKahn.queue.length > 0 ? (
                    activeKahn.queue.map((node) => (
                      <span
                        key={node}
                        className="badge mono"
                        style={{ background: 'var(--primary)', color: '#fff', fontSize: '0.75rem' }}
                      >
                        {node}
                      </span>
                    ))
                  ) : (
                    <span style={{ color: 'var(--text-muted)', fontSize: '0.75rem' }}>[Empty]</span>
                  )}
                </div>
              </div>

              <div>
                <span style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase' }}>Topological Order:</span>
                <div style={{ display: 'flex', gap: '0.35rem', marginTop: '0.35rem', flexWrap: 'wrap' }}>
                  {activeKahn.topologicalOrder.length > 0 ? (
                    activeKahn.topologicalOrder.map((node, i) => (
                      <span key={node} className="mono" style={{ color: 'var(--cyan)', fontWeight: 700, fontSize: '0.8rem' }}>
                        {node}{i < activeKahn.topologicalOrder.length - 1 ? ' ->' : ''}
                      </span>
                    ))
                  ) : (
                    <span style={{ color: 'var(--text-muted)', fontSize: '0.75rem' }}>[Pending]</span>
                  )}
                </div>
              </div>
            </div>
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

      {/* 3. NP-Hardness and Graham's List Scheduling & Interactive Calculator */}
      <div className="card">
        <h3 className="card-title" style={{ color: 'var(--cyan)', marginBottom: '0.75rem' }}>
          <Zap size={18} /> 3. Parallel Machine Scheduling &amp; Graham's List Scheduling (1966)
        </h3>
        <div style={{ fontSize: '0.875rem', color: 'var(--text-secondary)', display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
          <p>
            Under Graham's notation, our problem is denoted <strong>P | prec | Cmax</strong> (identical parallel machines with arbitrary precedence constraints to minimize makespan).
          </p>
          <p>
            <strong>NP-Hardness:</strong> J.D. Ullman (1975) proved that P | prec | Cmax is NP-hard in general: 2 machines with durations in &#123;1, 2&#125;, or arbitrary m with unit execution times. Hence, no polynomial-time exact algorithm exists for the general problem unless P = NP.
          </p>
          <p>
            <strong>Graham's List Scheduling Heuristic (1966):</strong> Whenever a worker becomes idle, assign the highest-priority ready task. Graham proved the tight approximation ratio:
          </p>
          <div className="mono" style={{ background: 'rgba(0,0,0,0.3)', padding: '0.65rem 1rem', borderRadius: 'var(--radius-sm)', color: '#a5b4fc', fontSize: '0.85rem' }}>
            C_list &le; (2 - 1/m) &times; C_opt
          </div>

          {/* Interactive Graham's Bound Calculator */}
          <div style={{ background: 'rgba(0,0,0,0.3)', padding: '1.25rem', borderRadius: 'var(--radius-md)', border: '1px solid var(--border-subtle)', marginTop: '0.5rem' }}>
            <h4 style={{ fontSize: '0.95rem', fontWeight: 700, color: '#fff', marginBottom: '0.5rem' }}>
              Interactive Graham's (2 - 1/m) Approximation Ratio Explorer
            </h4>

            <div style={{ display: 'flex', alignItems: 'center', gap: '1.5rem', flexWrap: 'wrap', marginTop: '0.75rem' }}>
              <div style={{ flex: '1 1 200px' }}>
                <label style={{ fontSize: '0.8rem', color: 'var(--text-secondary)', display: 'block', marginBottom: '0.35rem' }}>
                  Parallel Machines / Workers (m = {grahamM}):
                </label>
                <input
                  type="range"
                  min="1"
                  max="16"
                  value={grahamM}
                  onChange={(e) => setGrahamM(parseInt(e.target.value, 10))}
                  style={{ width: '100%', accentColor: 'var(--primary)' }}
                />
              </div>

              <div style={{ display: 'flex', gap: '1rem', flexWrap: 'wrap' }}>
                <div style={{ background: 'rgba(255,255,255,0.03)', padding: '0.5rem 0.85rem', borderRadius: 'var(--radius-sm)' }}>
                  <span style={{ fontSize: '0.7rem', color: 'var(--text-muted)' }}>Approximation Ratio:</span>
                  <div className="mono" style={{ fontSize: '1.1rem', fontWeight: 800, color: 'var(--cyan)' }}>
                    R({grahamM}) = {grahamRatio.toFixed(3)}
                  </div>
                </div>

                <div style={{ background: 'rgba(255,255,255,0.03)', padding: '0.5rem 0.85rem', borderRadius: 'var(--radius-sm)' }}>
                  <span style={{ fontSize: '0.7rem', color: 'var(--text-muted)' }}>Worst-Case Makespan Bound:</span>
                  <div className="mono" style={{ fontSize: '1.1rem', fontWeight: 800, color: 'var(--amber)' }}>
                    +{worstCaseExcessPct}% of C_opt
                  </div>
                </div>
              </div>
            </div>

            {/* Visual ratio comparison bar */}
            <div style={{ marginTop: '1rem' }}>
              <div style={{ display: 'flex', justifyContent: 'space-between', fontSize: '0.75rem', marginBottom: '0.25rem' }}>
                <span style={{ color: 'var(--emerald)' }}>Optimal Makespan (1.00x)</span>
                <span style={{ color: 'var(--amber)' }}>Graham Guaranteed Ceiling ({grahamRatio.toFixed(2)}x)</span>
              </div>
              <div style={{ position: 'relative', height: '14px', background: 'rgba(255,255,255,0.05)', borderRadius: '7px', overflow: 'hidden' }}>
                <div style={{ position: 'absolute', left: 0, width: `${(1.0 / grahamRatio) * 100}%`, height: '100%', background: 'var(--emerald)' }} />
                <div style={{ position: 'absolute', left: `${(1.0 / grahamRatio) * 100}%`, right: 0, height: '100%', background: 'var(--amber)' }} />
              </div>
            </div>

            <p style={{ fontSize: '0.8rem', color: 'var(--text-muted)', marginTop: '0.75rem', lineHeight: 1.5 }}>
              Explanation: In any list schedule on m machines, total machine time divides into periods where all m machines are busy, and periods where &le; m-1 machines are busy. When &le; m-1 machines are busy, some task along the critical chain must be executing. Summing these two contributions yields Graham's celebrated theorem: C_list &le; (2 - 1/m) C_opt.
            </p>
          </div>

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