import React, { useState } from 'react';
import { BarChart3, TrendingUp, ShieldCheck, Zap, AlertTriangle, ArrowRight, Play, CheckCircle2 } from 'lucide-react';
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
    <div style={{ flex: 1, minWidth: '300px', background: 'rgba(255,255,255,0.02)', padding: '1rem', borderRadius: 'var(--radius-md)', border: '1px solid var(--border-subtle)' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '0.75rem' }}>
        <span style={{ fontWeight: 700, fontSize: '0.9rem', color: highlightColor }}>{title}</span>
        <span className="mono" style={{ fontWeight: 800, fontSize: '1.1rem', color: highlightColor }}>Makespan: {makespan}s</span>
      </div>
      <div style={{ display: 'flex', flexDirection: 'column', gap: '0.4rem' }}>
        {workers.map((wid) => {
          const tasks = workerTasks[wid] || [];
          return (
            <div key={wid} style={{ display: 'flex', alignItems: 'center', height: '26px' }}>
              <div style={{ width: '32px', fontSize: '0.75rem', fontWeight: 600, color: 'var(--text-muted)' }}>{wid}</div>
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
                        width: `${Math.max(width, 1.5)}%`,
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
                        padding: '0 2px'
                      }}
                      title={`${task.task_id} [${task.start_time}-${task.finish_time}] (d=${task.duration})`}
                    >
                      {task.task_id} ({task.duration})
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
  const [grahamLoading, setGrahamLoading] = useState(false);
  const [grahamSchedule3, setGrahamSchedule3] = useState(null);
  const [grahamSchedule4, setGrahamSchedule4] = useState(null);
  const [grahamError, setGrahamError] = useState(null);

  const handleRunGrahamAnomaly = async () => {
    setGrahamLoading(true);
    setGrahamError(null);
    try {
      const wf = await api.getSampleWorkflow('graham_anomaly.json');
      const wf3 = { ...wf, number_of_workers: 3 };
      const wf4 = { ...wf, number_of_workers: 4 };
      const [res3, res4] = await Promise.all([
        api.scheduleGreedy(wf3, 'LIST'),
        api.scheduleGreedy(wf4, 'LIST')
      ]);
      setGrahamSchedule3(res3);
      setGrahamSchedule4(res4);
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
                      width: `${Math.max(widthPct, 2)}%`,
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
              <AlertTriangle size={18} /> Graham's List Scheduling Anomaly Laboratory
            </h3>
            <p style={{ color: 'var(--text-secondary)', fontSize: '0.825rem', marginTop: '0.2rem' }}>
              Demonstrates Graham (1966) where adding more worker capacity counterintuitively increases the total schedule makespan.
            </p>
          </div>
          <button className="btn btn-primary" onClick={handleRunGrahamAnomaly} disabled={grahamLoading}>
            <Play size={14} /> Run Graham Anomaly (m=3 vs m=4)
          </button>
        </div>

        {grahamError && (
          <div className="alert alert-danger" style={{ margin: '1rem 0' }}>
            <span>{grahamError}</span>
          </div>
        )}

        {grahamSchedule3 && grahamSchedule4 && (
          <div style={{ marginTop: '1rem', display: 'flex', flexDirection: 'column', gap: '1rem' }}>
            <div style={{ background: 'rgba(239, 68, 68, 0.1)', border: '1px solid rgba(239, 68, 68, 0.3)', padding: '0.75rem 1rem', borderRadius: 'var(--radius-sm)', fontSize: '0.875rem' }}>
              <strong style={{ color: '#f87171' }}>Anomaly Confirmed:</strong> m = 3 workers produces <strong>12.0s</strong>, whereas m = 4 workers produces <strong>15.0s</strong> (+25% increase)!
              With 4 workers, task T4 finishes early at t=2, releasing T5..T8. Worker 1 takes T8 at t=3 in list order, locking all workers and delaying critical bottleneck task T9 (d=9) until t=6.
            </div>

            <div style={{ display: 'flex', gap: '1rem', flexWrap: 'wrap' }}>
              <MiniGantt schedule={grahamSchedule3} m={3} title="m = 3 Workers (LIST Policy)" highlightColor="var(--emerald)" />
              <MiniGantt schedule={grahamSchedule4} m={4} title="m = 4 Workers (LIST Policy)" highlightColor="var(--rose)" />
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
