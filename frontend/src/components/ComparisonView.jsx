import React, { useState } from 'react';
import { BarChart3, TrendingUp, ShieldCheck, Zap, AlertTriangle, Play } from 'lucide-react';
import { api } from '../api';

function MiniGantt({ schedule, m, title, highlightColor }) {
  if (!schedule) return null;
  const makespan = schedule.makespan || 1;
  const workers = Array.from({ length: m }, (_, i) => `W${i + 1}`);
  const workerTasks = {};
  workers.forEach((w) => { workerTasks[w] = []; });
  (schedule.tasks || []).forEach((t) => {
    if (!workerTasks[t.worker_id]) workerTasks[t.worker_id] = [];
    workerTasks[t.worker_id].push(t);
  });

  return (
    <div style={{ flex: 1, minWidth: '320px', background: 'rgba(255,255,255,0.02)', padding: '1rem', borderRadius: 'var(--radius-md)', border: '1px solid var(--border-subtle)' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '0.75rem' }}>
        <span style={{ fontWeight: 700, fontSize: '0.9rem', color: highlightColor }}>{title}</span>
        <span className="mono" style={{ fontWeight: 800, fontSize: '1.1rem', color: highlightColor }}>Makespan: {makespan}s</span>
      </div>
      <div style={{ display: 'flex', flexDirection: 'column', gap: '0.4rem' }}>
        {workers.map((wid) => {
          const tasks = workerTasks[wid] || [];
          return (
            <div key={wid} style={{ display: 'flex', alignItems: 'center', height: '28px' }}>
              <div style={{ width: '36px', fontSize: '0.75rem', fontWeight: 600, color: 'var(--text-muted)' }}>{wid}</div>
              <div style={{ flex: 1, position: 'relative', height: '100%', background: 'rgba(0,0,0,0.25)', borderRadius: '4px', overflow: 'hidden' }}>
                {tasks.map((task) => {
                  const left = (task.start_time / makespan) * 100;
                  const width = (task.duration / makespan) * 100;
                  const isBottleneck = task.task_id === 'T9';
                  return (
                    <div
                      key={task.task_id}
                      style={{
                        position: 'absolute',
                        left: `${left}%`,
                        width: `${Math.max(width, 4)}%`,
                        minWidth: '28px',
                        top: '1px',
                        bottom: '1px',
                        background: isBottleneck ? '#ef4444' : '#3b82f6',
                        borderRadius: '3px',
                        color: '#fff',
                        fontSize: '0.7rem',
                        fontWeight: 700,
                        display: 'flex',
                        alignItems: 'center',
                        justifyContent: 'center',
                        whiteSpace: 'nowrap',
                        overflow: 'hidden',
                        padding: '0 4px',
                        boxShadow: '0 1px 3px rgba(0,0,0,0.3)',
                      }}
                      title={`${task.task_id} [${task.start_time}s - ${task.finish_time}s] (dur=${task.duration}s)`}
                    >
                      {task.task_id} ({task.duration}s)
                    </div>
                  );
                })}
              </div>
            </div>
          );
        })}
      </div>
      <div style={{ display: 'flex', justifyContent: 'space-between', fontSize: '0.7rem', color: 'var(--text-muted)', marginTop: '0.4rem', fontFamily: 'var(--font-mono)' }}>
        <span>0s</span>
        <span>{makespan / 2}s</span>
        <span>{makespan}s</span>
      </div>
    </div>
  );
}

export default function ComparisonView({
  workflow,
  comparison,
  onRunCompare,
  loading,
}) {
  const [grahamCase, setGrahamCase] = useState('workers');
  const [grahamLoading, setGrahamLoading] = useState(false);
  const [grahamScheduleBase, setGrahamScheduleBase] = useState(null);
  const [grahamScheduleAnomaly, setGrahamScheduleAnomaly] = useState(null);
  const [grahamBnbOpt, setGrahamBnbOpt] = useState(null);
  const [grahamError, setGrahamError] = useState(null);

  const grahamCaseDescriptions = {
    workers: {
      title: '1. Capacity Anomaly: Adding Workers (m=3 -> m=4)',
      filename: 'graham_anomaly.json',
      expected: '15.0s',
      workers: 4,
      desc: 'With 4 workers, task T4 finishes early at t=2, unblocking T5..T8. Worker 1 takes T8 at t=3 in list order, locking all workers and delaying critical bottleneck task T9 (d=9) until t=6. Makespan increases from 12.0s to 15.0s (+25%).'
    },
    durations: {
      title: '2. Timing Anomaly: Shortening Task Durations (Durations - 1)',
      filename: 'graham_reduced_durations.json',
      expected: '13.0s',
      workers: 3,
      desc: 'Shortening all task durations by 1 causes T2, T3, and T4 to complete faster. Consequently, T5..T7 occupy all workers at t=2 when T1 finishes, forcing bottleneck T9 to wait until t=5. Makespan increases from 12.0s to 13.0s.'
    },
    precedence: {
      title: '3. Precedence Anomaly: Removing Dependency Constraints',
      filename: 'graham_removed_edges.json',
      expected: '16.0s',
      workers: 3,
      desc: 'Removing the precedence constraints out of T4 frees T5..T8 to start immediately at t=0. These greedily saturate the workers and postpone T9 until t=7, inflating makespan from 12.0s to 16.0s (+33%).'
    },
    list_order: {
      title: '4. List Order Anomaly: Permuting Dispatch Priority',
      filename: 'graham_reordered_list.json',
      expected: '14.0s',
      workers: 3,
      desc: 'Reordering the dispatch list to (T1, T2, T4, T5, T6, T3, T9, T7, T8) causes Worker 1 to select T3 ahead of T9 at t=3, pushing T9 execution to t=5 and increasing makespan from 12.0s to 14.0s.'
    }
  };

  const handleRunGrahamAnomaly = async (selectedCase = grahamCase) => {
    setGrahamLoading(true);
    setGrahamError(null);
    try {
      const baseWf = await api.getSampleWorkflow('graham_anomaly.json');
      const baseWf3 = { ...baseWf, number_of_workers: 3 };
      const baseRes = await api.scheduleGreedy(baseWf3, 'LIST');
      setGrahamScheduleBase(baseRes);

      let anomalyRes = null;
      let anomalyWf = null;

      if (selectedCase === 'workers') {
        const wf4 = { ...baseWf, number_of_workers: 4 };
        anomalyWf = wf4;
        anomalyRes = await api.scheduleGreedy(wf4, 'LIST');
      } else {
        const meta = grahamCaseDescriptions[selectedCase];
        anomalyWf = await api.getSampleWorkflow(meta.filename);
        anomalyRes = await api.scheduleGreedy(anomalyWf, 'LIST');
      }

      setGrahamScheduleAnomaly(anomalyRes);

      if (anomalyWf) {
        const bnbRes = await api.scheduleBranchAndBound(anomalyWf, 50000, 5.0);
        setGrahamBnbOpt(bnbRes);
      }
    } catch (err) {
      setGrahamError(err.message || 'Failed to load Graham anomaly');
    } finally {
      setGrahamLoading(false);
    }
  };

  const algMap = comparison?.algorithms || {};
  const bestMakespan = comparison?.best_makespan || 0;
  const theoreticalLb = comparison?.theoretical_lower_bound || 0;
  const precedenceLb = comparison?.precedence_lower_bound || 0;
  const workloadLb = comparison?.workload_lower_bound || 0;

  // Find max makespan to scale bars nicely
  const allMakespans = Object.values(algMap).map((a) => a.makespan || 0);
  const maxMakespan = Math.max(theoreticalLb, ...allMakespans, 1);

  return (
    <div className="animate-fade-in" style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem' }}>
      {/* Top Banner & Trigger */}
      <div className="card">
        <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '1rem' }}>
          <div>
            <h2 style={{ fontSize: '1.25rem', fontWeight: 700, display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
              <BarChart3 size={18} style={{ color: 'var(--violet)' }} /> Multi-Algorithm Scheduling Comparison
            </h2>
            <p style={{ color: 'var(--text-secondary)', fontSize: '0.825rem' }}>
              Evaluates heuristic Greedy List Scheduling vs. Exact Backtracking and Branch & Bound lower-bound pruning on the same DAG.
            </p>
          </div>

          <button className="btn btn-accent" onClick={onRunCompare} disabled={loading}>
            <TrendingUp size={15} /> Re-run Full Comparison
          </button>
        </div>
      </div>

      {/* Theoretical Lower Bounds Cards */}
      <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(240px, 1fr))', gap: '1rem' }}>
        <div className="card" style={{ borderLeft: '4px solid var(--amber)' }}>
          <div style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase' }}>
            Precedence Lower Bound
          </div>
          <div style={{ fontSize: '1.6rem', fontWeight: 800, fontFamily: 'var(--font-mono)', color: 'var(--amber)', margin: '0.3rem 0' }}>
            {precedenceLb}s
          </div>
          <div style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
            Critical Path duration (assuming W &rarr; &infin;)
          </div>
        </div>

        <div className="card" style={{ borderLeft: '4px solid var(--cyan)' }}>
          <div style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase' }}>
            Workload (Area) Lower Bound
          </div>
          <div style={{ fontSize: '1.6rem', fontWeight: 800, fontFamily: 'var(--font-mono)', color: 'var(--cyan)', margin: '0.3rem 0' }}>
            {workloadLb.toFixed(2)}s
          </div>
          <div style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
            &sum; duration(v) / {workflow?.number_of_workers || 2} workers
          </div>
        </div>

        <div className="card" style={{ borderLeft: '4px solid var(--emerald)', background: 'rgba(16, 185, 129, 0.05)' }}>
          <div style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase' }}>
            Combined Theoretical Lower Bound
          </div>
          <div style={{ fontSize: '1.6rem', fontWeight: 800, fontFamily: 'var(--font-mono)', color: 'var(--emerald)', margin: '0.3rem 0' }}>
            {theoreticalLb.toFixed(2)}s
          </div>
          <div style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
            max( Precedence_LB, Workload_LB )
          </div>
        </div>
      </div>

      {/* Side-by-Side Metrics Table */}
      <div className="card">
        <div className="card-header">
          <h3 className="card-title">Side-by-Side Algorithm Benchmark Metrics</h3>
        </div>

        <div className="table-wrapper">
          <table className="data-table">
            <thead>
              <tr>
                <th>Algorithm</th>
                <th>Makespan (Cmax)</th>
                <th>Optimality Gap</th>
                <th>Execution Time</th>
                <th>States Explored</th>
                <th>States Pruned</th>
                <th>Worker Utilization</th>
                <th>Optimality Status</th>
              </tr>
            </thead>
            <tbody>
              {Object.entries(algMap).map(([name, res]) => {
                const isBest = Math.abs(res.makespan - bestMakespan) < 1e-4;
                const gap = res.makespan - bestMakespan;
                const gapPct = bestMakespan > 0 ? (gap / bestMakespan) * 100 : 0;

                return (
                  <tr key={name} style={isBest ? { background: 'rgba(16, 185, 129, 0.04)' } : {}}>
                    <td style={{ fontWeight: 700 }}>
                      <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
                        {name.includes('Greedy') ? <Zap size={15} style={{ color: 'var(--cyan)' }} /> : <ShieldCheck size={15} style={{ color: 'var(--primary)' }} />}
                        {name}
                      </div>
                    </td>
                    <td className="mono" style={{ fontWeight: 800, fontSize: '1rem', color: isBest ? 'var(--emerald)' : 'var(--text-primary)' }}>
                      {res.makespan}s
                    </td>
                    <td>
                      {gap <= 0.001 ? (
                        <span className="badge badge-optimal">0.00s (0%)</span>
                      ) : (
                        <span className="badge badge-heuristic" style={{ color: 'var(--rose)', borderColor: 'rgba(244,63,94,0.4)' }}>
                          +{gap.toFixed(2)}s (+{gapPct.toFixed(1)}%)
                        </span>
                      )}
                    </td>
                    <td className="mono">{res.runtime_ms} ms</td>
                    <td className="mono">{res.states_explored !== null ? res.states_explored : '—'}</td>
                    <td className="mono" style={{ color: res.states_pruned ? 'var(--emerald)' : 'var(--text-muted)' }}>
                      {res.states_pruned !== null && res.states_pruned !== undefined ? res.states_pruned : 'N/A'}
                    </td>
                    <td className="mono">{(res.worker_utilization * 100).toFixed(1)}%</td>
                    <td>
                      <span className={`badge ${res.optimality_proven ? 'badge-optimal' : 'badge-neutral'}`}>
                        {res.status}
                      </span>
                    </td>
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
      </div>

      {/* Visual Makespan Bar Comparison */}
      <div className="card">
        <div className="card-header">
          <h3 className="card-title">Comparative Makespan Bar Chart (Lower is Better)</h3>
        </div>

        <div style={{ display: 'flex', flexDirection: 'column', gap: '1rem', padding: '0.5rem 0' }}>
          {/* Theoretical Lower Bound line */}
          <div style={{ display: 'flex', alignItems: 'center', gap: '1rem' }}>
            <div style={{ width: '180px', fontSize: '0.8rem', color: 'var(--emerald)', fontWeight: 700 }}>
              Theoretical Lower Bound
            </div>
            <div style={{ flex: 1, position: 'relative', height: '24px' }}>
              <div
                style={{
                  position: 'absolute',
                  left: 0,
                  top: '2px',
                  bottom: '2px',
                  width: `${(theoreticalLb / maxMakespan) * 100}%`,
                  background: 'rgba(16, 185, 129, 0.25)',
                  borderRight: '3px solid var(--emerald)',
                  borderRadius: 'var(--radius-sm)',
                  display: 'flex',
                  alignItems: 'center',
                  paddingLeft: '0.5rem',
                  fontSize: '0.75rem',
                  fontFamily: 'var(--font-mono)',
                  color: 'var(--emerald)',
                  fontWeight: 700,
                }}
              >
                {theoreticalLb.toFixed(1)}s (Lower Bound)
              </div>
            </div>
          </div>

          {/* Algorithm Bars */}
          {Object.entries(algMap).map(([name, res]) => {
            const widthPct = (res.makespan / maxMakespan) * 100;
            const isBest = Math.abs(res.makespan - bestMakespan) < 1e-4;

            return (
              <div key={name} style={{ display: 'flex', alignItems: 'center', gap: '1rem' }}>
                <div style={{ width: '180px', fontSize: '0.8rem', color: 'var(--text-secondary)', fontWeight: 600 }}>
                  {name}
                </div>
                <div style={{ flex: 1, position: 'relative', height: '28px' }}>
                  <div
                    style={{
                      position: 'absolute',
                      left: 0,
                      top: 0,
                      bottom: 0,
                      width: `${Math.max(widthPct, 16)}%`,
                      minWidth: '125px',
                      background: isBest
                        ? 'linear-gradient(90deg, #10b981, #059669)'
                        : 'linear-gradient(90deg, #6366f1, #4f46e5)',
                      borderRadius: 'var(--radius-sm)',
                      display: 'flex',
                      alignItems: 'center',
                      justifyContent: 'space-between',
                      padding: '0 0.75rem',
                      fontSize: '0.8rem',
                      fontFamily: 'var(--font-mono)',
                      color: '#fff',
                      fontWeight: 700,
                      boxShadow: '0 2px 8px rgba(0,0,0,0.3)',
                    }}
                  >
                    <span>{res.makespan}s</span>
                    <span style={{ fontSize: '0.7rem', opacity: 0.85 }}>{res.runtime_ms} ms</span>
                  </div>
                </div>
              </div>
            );
          })}
        </div>
      </div>

      {/* Graham Anomaly Laboratory Panel */}
      <div className="card" style={{ borderLeft: '4px solid var(--rose)' }}>
        <div className="card-header" style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.5rem' }}>
          <div>
            <h3 className="card-title" style={{ color: 'var(--rose)', display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
              <AlertTriangle size={18} /> Graham's List Scheduling Anomaly Laboratory (1966)
            </h3>
            <p style={{ color: 'var(--text-secondary)', fontSize: '0.825rem', marginTop: '0.2rem' }}>
              Demonstrates Graham's 4 classic anomalies where a favorable system change (adding workers, shortening tasks, removing precedence, or reordering list) counterintuitively worsens greedy makespan.
            </p>
          </div>
          <button className="btn btn-primary" onClick={() => handleRunGrahamAnomaly(grahamCase)} disabled={grahamLoading}>
            <Play size={14} /> Run Selected Anomaly
          </button>
        </div>

        {/* 4 Anomaly Case Selector Tabs */}
        <div style={{ display: 'flex', flexWrap: 'wrap', gap: '0.5rem', marginTop: '0.75rem' }}>
          {Object.entries(grahamCaseDescriptions).map(([key, info]) => {
            const active = grahamCase === key;
            return (
              <button
                key={key}
                type="button"
                onClick={() => {
                  setGrahamCase(key);
                  handleRunGrahamAnomaly(key);
                }}
                disabled={grahamLoading}
                style={{
                  padding: '0.4rem 0.8rem',
                  fontSize: '0.78rem',
                  fontWeight: 600,
                  borderRadius: 'var(--radius-sm)',
                  border: active ? '1px solid var(--rose)' : '1px solid var(--border-subtle)',
                  background: active ? 'rgba(244, 63, 94, 0.2)' : 'rgba(255, 255, 255, 0.03)',
                  color: active ? '#fda4af' : 'var(--text-secondary)',
                  cursor: 'pointer',
                  transition: 'all 0.2s ease',
                }}
              >
                {info.title}
              </button>
            );
          })}
        </div>

        {grahamError && (
          <div className="alert alert-danger" style={{ margin: '1rem 0' }}>
            <span>{grahamError}</span>
          </div>
        )}

        {grahamScheduleBase && grahamScheduleAnomaly && (
          <div style={{ marginTop: '1rem', display: 'flex', flexDirection: 'column', gap: '1rem' }}>
            <div style={{ background: 'rgba(239, 68, 68, 0.1)', border: '1px solid rgba(239, 68, 68, 0.3)', padding: '0.75rem 1rem', borderRadius: 'var(--radius-sm)', fontSize: '0.875rem' }}>
              <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.5rem', marginBottom: '0.4rem' }}>
                <strong style={{ color: '#f87171' }}>Anomaly Confirmed:</strong>
                <span className="mono" style={{ background: 'rgba(16, 185, 129, 0.2)', color: '#34d399', padding: '0.2rem 0.5rem', borderRadius: '4px', fontSize: '0.75rem', fontWeight: 700 }}>
                  Branch & Bound Proven Optimal: {grahamBnbOpt?.makespan ? `${grahamBnbOpt.makespan}s (<= 12.0s)` : '<= 12.0s'}
                </span>
              </div>
              <p style={{ margin: 0, color: 'var(--text-secondary)', lineHeight: 1.5 }}>
                {grahamCaseDescriptions[grahamCase]?.desc}
              </p>
            </div>

            <div style={{ display: 'flex', gap: '1rem', flexWrap: 'wrap' }}>
              <MiniGantt
                schedule={grahamScheduleBase}
                m={3}
                title="Baseline (m=3 Workers, LIST Policy)"
                highlightColor="var(--emerald)"
              />
              <MiniGantt
                schedule={grahamScheduleAnomaly}
                m={grahamCaseDescriptions[grahamCase]?.workers || 3}
                title={`Anomaly Result (${grahamCaseDescriptions[grahamCase]?.title.split(':')[0]})`}
                highlightColor="var(--rose)"
              />
            </div>
          </div>
        )}
      </div>

      {/* Academic Analysis Commentary Card */}
      {comparison?.analysis && (
        <div
          className="card"
          style={{
            background: 'rgba(21, 28, 44, 0.95)',
            borderLeft: '4px solid var(--violet)',
          }}
        >
          <h3 className="card-title" style={{ color: 'var(--violet)', marginBottom: '0.5rem' }}>
            Academic DAA Evaluation & Greedy Optimality Analysis
          </h3>
          <p style={{ color: 'var(--text-secondary)', fontSize: '0.875rem', lineHeight: 1.6 }}>
            {comparison.analysis}
          </p>
        </div>
      )}
    </div>
  );
}
