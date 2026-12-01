import React, { useState, useMemo } from 'react';
import {
  Layers,
  Plus,
  Trash2,
  CheckCircle2,
  AlertTriangle,
  FileText,
  Cpu,
  GitFork,
  X,
} from 'lucide-react';

export default function WorkflowBuilderView({
  workflow,
  setWorkflow,
  validation,
  onValidate,
  onLoadSample,
  sampleList,
  loading,
}) {
  const [showJsonModal, setShowJsonModal] = useState(false);
  const [showDagPreview, setShowDagPreview] = useState(true);
  const [jsonInput, setJsonInput] = useState('');
  const [newTask, setNewTask] = useState({
    task_id: '',
    name: '',
    duration: 5.0,
    dependencies: [],
    task_type: 'compute',
    uses_llm: false,
  });

  const tasks = useMemo(() => workflow?.tasks || [], [workflow]);

  // Mini DAG Layout for Live Preview
  const { previewNodes, previewEdges } = useMemo(() => {
    if (!tasks.length) return { previewNodes: [], previewEdges: [] };

    const ranks = {};
    tasks.forEach((t) => { ranks[t.task_id] = 0; });

    let changed = true;
    let iter = 0;
    while (changed && iter < tasks.length + 2) {
      changed = false;
      iter++;
      tasks.forEach((t) => {
        t.dependencies?.forEach((dep) => {
          if (ranks[dep] !== undefined && ranks[dep] + 1 > ranks[t.task_id]) {
            ranks[t.task_id] = ranks[dep] + 1;
            changed = true;
          }
        });
      });
    }

    const layerMap = {};
    tasks.forEach((t) => {
      const r = ranks[t.task_id] || 0;
      if (!layerMap[r]) layerMap[r] = [];
      layerMap[r].push(t);
    });

    const positions = {};
    Object.entries(layerMap).forEach(([rStr, bucket]) => {
      const r = parseInt(rStr, 10);
      const x = 70 + r * 150;
      const startY = 40;
      bucket.forEach((t, i) => {
        positions[t.task_id] = {
          x,
          y: startY + i * 65,
          task: t,
        };
      });
    });

    const edges = [];
    tasks.forEach((t) => {
      t.dependencies?.forEach((dep) => {
        if (positions[dep] && positions[t.task_id]) {
          edges.push({
            from: dep,
            to: t.task_id,
            x1: positions[dep].x + 45,
            y1: positions[dep].y + 18,
            x2: positions[t.task_id].x - 45,
            y2: positions[t.task_id].y + 18,
          });
        }
      });
    });

    return { previewNodes: Object.values(positions), previewEdges: edges };
  }, [tasks]);

  const handleUpdateWorkerCount = (val) => {
    const num = Math.max(1, parseInt(val, 10) || 1);
    setWorkflow((prev) => ({ ...prev, number_of_workers: num }));
  };

  const handleUpdateKSlots = (val) => {
    if (val === '' || val === null || val === undefined) {
      setWorkflow((prev) => ({ ...prev, k_llm_slots: null }));
    } else {
      const num = Math.max(1, parseInt(val, 10) || 1);
      setWorkflow((prev) => ({ ...prev, k_llm_slots: num }));
    }
  };

  const handleToggleDepForTask = (idx, depId) => {
    setWorkflow((prev) => {
      const updated = [...prev.tasks];
      const cur = updated[idx].dependencies || [];
      const next = cur.includes(depId) ? cur.filter((d) => d !== depId) : [...cur, depId];
      updated[idx] = { ...updated[idx], dependencies: next };
      return { ...prev, tasks: updated };
    });
  };

  const handleToggleDepForNewTask = (depId) => {
    setNewTask((prev) => {
      const cur = Array.isArray(prev.dependencies)
        ? prev.dependencies
        : prev.dependencies.split(',').map((s) => s.trim()).filter(Boolean);
      const next = cur.includes(depId) ? cur.filter((d) => d !== depId) : [...cur, depId];
      return { ...prev, dependencies: next };
    });
  };

  const handleUpdateTask = (index, field, value) => {
    setWorkflow((prev) => {
      const updated = [...prev.tasks];
      if (field === 'duration') {
        updated[index] = { ...updated[index], duration: Math.max(0.1, parseFloat(value) || 1.0) };
      } else if (field === 'dependencies') {
        const deps = value.split(',').map((s) => s.trim()).filter(Boolean);
        updated[index] = { ...updated[index], dependencies: deps };
      } else {
        updated[index] = { ...updated[index], [field]: value };
      }
      return { ...prev, tasks: updated };
    });
  };

  const handleDeleteTask = (index) => {
    setWorkflow((prev) => {
      const taskToDelete = prev.tasks[index].task_id;
      const updated = prev.tasks.filter((_, i) => i !== index);
      // Remove references in dependencies
      const cleaned = updated.map((t) => ({
        ...t,
        dependencies: t.dependencies?.filter((d) => d !== taskToDelete) || [],
      }));
      return { ...prev, tasks: cleaned };
    });
  };

  const handleAddTask = (e) => {
    e.preventDefault();
    if (!newTask.task_id.trim()) return;

    const deps = Array.isArray(newTask.dependencies)
      ? newTask.dependencies
      : newTask.dependencies
          .split(',')
          .map((s) => s.trim())
          .filter(Boolean);

    setWorkflow((prev) => ({
      ...prev,
      tasks: [
        ...prev.tasks,
        {
          task_id: newTask.task_id.trim(),
          name: newTask.name.trim() || newTask.task_id.trim(),
          duration: parseFloat(newTask.duration) || 5.0,
          dependencies: deps,
          task_type: newTask.task_type || 'compute',
          uses_llm: !!newTask.uses_llm,
        },
      ],
    }));

    setNewTask({
      task_id: '',
      name: '',
      duration: 5.0,
      dependencies: [],
      task_type: 'compute',
      uses_llm: false,
    });
  };

  const handleOpenJsonModal = () => {
    setJsonInput(JSON.stringify(workflow, null, 2));
    setShowJsonModal(true);
  };

  const handleApplyJson = () => {
    try {
      const parsed = JSON.parse(jsonInput);
      if (!parsed.tasks || !Array.isArray(parsed.tasks)) {
        alert("Invalid workflow schema: missing 'tasks' array.");
        return;
      }
      setWorkflow(parsed);
      setShowJsonModal(false);
    } catch (err) {
      alert(`JSON Parse Error: ${err.message}`);
    }
  };

  return (
    <div className="animate-fade-in" style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem' }}>
      {/* Validation Status Banner */}
      {validation && (
        <div className={`alert ${validation.valid ? 'alert-success' : 'alert-danger'}`}>
          {validation.valid ? <CheckCircle2 size={18} /> : <AlertTriangle size={18} />}
          <div>
            <strong>{validation.valid ? 'DAG Invariants Satisfied' : 'Validation Error Detected'}</strong>
            <p style={{ marginTop: '0.2rem' }}>{validation.message}</p>
            {validation.errors?.length > 0 && (
              <ul style={{ marginLeft: '1.25rem', marginTop: '0.4rem', fontSize: '0.8rem' }}>
                {validation.errors.map((err, i) => (
                  <li key={i}>{err}</li>
                ))}
              </ul>
            )}
          </div>
        </div>
      )}

      {/* Top Controls: Preset Loader & Worker Count */}
      <div className="card">
        <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '1rem' }}>
          <div>
            <h2 style={{ fontSize: '1.25rem', fontWeight: 700, display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
              <Layers size={18} style={{ color: 'var(--primary)' }} /> Workflow Configuration
            </h2>
            <p style={{ color: 'var(--text-secondary)', fontSize: '0.825rem' }}>
              Define task nodes, execution durations, directed dependencies, and worker capacity.
            </p>
          </div>

          <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem', flexWrap: 'wrap' }}>
            {/* Worker Capacity Input */}
            <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', background: 'rgba(255,255,255,0.04)', padding: '0.35rem 0.75rem', borderRadius: 'var(--radius-md)', border: '1px solid var(--border-subtle)' }}>
              <Cpu size={16} style={{ color: 'var(--cyan)' }} />
              <label style={{ fontSize: '0.8rem', fontWeight: 600 }}>Workers (m):</label>
              <input
                type="number"
                min="1"
                max="16"
                className="form-input"
                style={{ width: '60px', padding: '0.25rem 0.5rem', textAlign: 'center' }}
                value={workflow?.number_of_workers || 2}
                onChange={(e) => handleUpdateWorkerCount(e.target.value)}
              />
            </div>

            {/* LLM Slot Capacity Input */}
            <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', background: 'rgba(255,255,255,0.04)', padding: '0.35rem 0.75rem', borderRadius: 'var(--radius-md)', border: '1px solid var(--border-subtle)' }}>
              <span style={{ fontSize: '0.9rem', color: '#c084fc' }}>⚡</span>
              <label style={{ fontSize: '0.8rem', fontWeight: 600 }}>LLM Slots (K):</label>
              <input
                type="number"
                min="1"
                max="16"
                placeholder="Unset"
                className="form-input"
                style={{ width: '65px', padding: '0.25rem 0.5rem', textAlign: 'center' }}
                value={workflow?.k_llm_slots !== undefined && workflow?.k_llm_slots !== null ? workflow.k_llm_slots : ''}
                onChange={(e) => handleUpdateKSlots(e.target.value)}
              />
            </div>

            {/* Built-in Preset Dropdown */}
            <select
              className="form-select"
              onChange={(e) => e.target.value && onLoadSample(e.target.value)}
              defaultValue=""
            >
              <option value="" disabled>Load Sample Workflow...</option>
              {sampleList?.map((s) => (
                <option key={s.filename} value={s.filename}>
                  {s.name} ({s.tasks_count} tasks, {s.number_of_workers}W)
                </option>
              ))}
            </select>

            <button
              className={`btn ${showDagPreview ? 'btn-primary' : 'btn-secondary'}`}
              onClick={() => setShowDagPreview(!showDagPreview)}
              title="Toggle Live DAG Structural Preview"
            >
              <GitFork size={15} /> {showDagPreview ? 'Hide DAG Preview' : 'Live DAG Preview'}
            </button>
            <button className="btn btn-secondary" onClick={handleOpenJsonModal}>
              <FileText size={15} /> JSON Payload
            </button>
            <button className="btn btn-primary" onClick={onValidate} disabled={loading}>
              <CheckCircle2 size={15} /> Validate DAG
            </button>
          </div>
        </div>
      </div>

      {/* Live DAG Structural Preview Pane */}
      {showDagPreview && previewNodes.length > 0 && (
        <div className="card" style={{ background: 'rgba(12, 16, 26, 0.95)', border: '1px solid var(--border-subtle)' }}>
          <div className="card-header" style={{ paddingBottom: '0.5rem' }}>
            <h3 className="card-title" style={{ fontSize: '0.95rem' }}>
              <GitFork size={15} style={{ color: 'var(--cyan)' }} /> Live DAG Structural Preview
            </h3>
            <span style={{ fontSize: '0.75rem', color: 'var(--text-muted)' }}>
              {previewNodes.length} nodes &bull; {previewEdges.length} precedence edges
            </span>
          </div>
          <div style={{ overflowX: 'auto', padding: '0.5rem 0' }}>
            <svg
              width={Math.max(650, previewNodes.reduce((max, n) => Math.max(max, n.x + 120), 0))}
              height={Math.max(160, previewNodes.reduce((max, n) => Math.max(max, n.y + 70), 0))}
              style={{ display: 'block' }}
            >
              <defs>
                <marker id="builder-arrow" viewBox="0 0 10 10" refX="18" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse">
                  <path d="M 0 0 L 10 5 L 0 10 z" fill="#6366f1" />
                </marker>
              </defs>
              {previewEdges.map((e, i) => (
                <path
                  key={i}
                  d={`M ${e.x1} ${e.y1} C ${(e.x1 + e.x2) / 2} ${e.y1}, ${(e.x1 + e.x2) / 2} ${e.y2}, ${e.x2} ${e.y2}`}
                  fill="none"
                  stroke="#6366f1"
                  strokeWidth={1.5}
                  markerEnd="url(#builder-arrow)"
                />
              ))}
              {previewNodes.map((n) => (
                <g key={n.task.task_id} transform={`translate(${n.x - 45}, ${n.y})`}>
                  <rect
                    width="90"
                    height="36"
                    rx="6"
                    fill="rgba(22, 30, 46, 0.95)"
                    stroke="var(--border-medium)"
                    strokeWidth="1"
                  />
                  <text x="45" y="18" textAnchor="middle" fill="#f8fafc" fontSize="10.5" fontWeight="700" fontFamily="var(--font-mono)">
                    {n.task.task_id}
                  </text>
                  <text x="45" y="30" textAnchor="middle" fill="var(--text-muted)" fontSize="9" fontFamily="var(--font-mono)">
                    {n.task.duration}s
                  </text>
                </g>
              ))}
            </svg>
          </div>
        </div>
      )}

      {/* Task List Table */}
      <div className="card">
        <div className="card-header">
          <h3 className="card-title">Tasks in Workflow ({workflow?.tasks?.length || 0})</h3>
        </div>

        <div className="table-wrapper">
          <table className="data-table">
            <thead>
              <tr>
                <th style={{ width: '120px' }}>Task ID</th>
                <th>Task Name</th>
                <th style={{ width: '120px' }}>Duration (s)</th>
                <th>Dependencies (IDs separated by comma)</th>
                <th style={{ width: '130px' }}>Role / Type</th>
                <th style={{ width: '85px', textAlign: 'center' }}>Uses LLM</th>
                <th style={{ width: '80px', textAlign: 'center' }}>Action</th>
              </tr>
            </thead>
            <tbody>
              {workflow?.tasks?.map((task, idx) => (
                <tr key={idx}>
                  <td>
                    <input
                      type="text"
                      className="form-input mono"
                      style={{ width: '100%', fontWeight: 700 }}
                      value={task.task_id}
                      onChange={(e) => handleUpdateTask(idx, 'task_id', e.target.value)}
                    />
                  </td>
                  <td>
                    <input
                      type="text"
                      className="form-input"
                      style={{ width: '100%' }}
                      value={task.name}
                      onChange={(e) => handleUpdateTask(idx, 'name', e.target.value)}
                    />
                  </td>
                  <td>
                    <input
                      type="number"
                      step="0.5"
                      min="0.1"
                      className="form-input mono"
                      style={{ width: '100%' }}
                      value={task.duration}
                      onChange={(e) => handleUpdateTask(idx, 'duration', e.target.value)}
                    />
                  </td>
                  <td>
                    <div style={{ display: 'flex', flexDirection: 'column', gap: '0.35rem' }}>
                      <div style={{ display: 'flex', flexWrap: 'wrap', gap: '0.25rem', alignItems: 'center' }}>
                        {task.dependencies?.map((dep) => (
                          <span
                            key={dep}
                            className="badge mono"
                            style={{
                              background: 'rgba(99, 102, 241, 0.15)',
                              border: '1px solid rgba(99, 102, 241, 0.35)',
                              color: 'var(--primary)',
                              fontSize: '0.72rem',
                              padding: '0.15rem 0.35rem',
                              display: 'inline-flex',
                              alignItems: 'center',
                              gap: '0.25rem',
                            }}
                          >
                            {dep}
                            <button
                              type="button"
                              onClick={() => handleToggleDepForTask(idx, dep)}
                              style={{ background: 'none', border: 'none', color: 'inherit', cursor: 'pointer', padding: 0, display: 'flex' }}
                              title={`Remove ${dep}`}
                            >
                              <X size={11} />
                            </button>
                          </span>
                        ))}
                        <select
                          className="form-select mono"
                          style={{ padding: '0.2rem 0.45rem', fontSize: '0.72rem', width: 'auto' }}
                          value=""
                          onChange={(e) => {
                            if (e.target.value) {
                              handleToggleDepForTask(idx, e.target.value);
                              e.target.value = '';
                            }
                          }}
                        >
                          <option value="">+ Predecessor</option>
                          {tasks
                            .filter((t) => t.task_id !== task.task_id && !task.dependencies?.includes(t.task_id))
                            .map((t) => (
                              <option key={t.task_id} value={t.task_id}>
                                {t.task_id} ({t.name})
                              </option>
                            ))}
                        </select>
                      </div>
                    </div>
                  </td>
                  <td>
                    <input
                      type="text"
                      className="form-input"
                      style={{ width: '100%' }}
                      value={task.task_type || ''}
                      onChange={(e) => handleUpdateTask(idx, 'task_type', e.target.value)}
                    />
                  </td>
                  <td style={{ textAlign: 'center' }}>
                    <input
                      type="checkbox"
                      checked={!!task.uses_llm}
                      onChange={(e) => handleUpdateTask(idx, 'uses_llm', e.target.checked)}
                      style={{ accentColor: '#a855f7', width: 16, height: 16, cursor: 'pointer' }}
                      title="Toggle LLM slot requirement"
                    />
                  </td>
                  <td style={{ textAlign: 'center' }}>
                    <button
                      className="btn btn-danger btn-sm"
                      title="Delete task"
                      onClick={() => handleDeleteTask(idx)}
                    >
                      <Trash2 size={14} />
                    </button>
                  </td>
                </tr>
              ))}
              {workflow?.tasks?.length === 0 && (
                <tr>
                  <td colSpan={7} style={{ textAlign: 'center', color: 'var(--text-muted)', padding: '2rem' }}>
                    No tasks currently in workflow. Add tasks below or load a preset.
                  </td>
                </tr>
              )}
            </tbody>
          </table>
        </div>

        {/* Quick Add Task Form */}
        <form onSubmit={handleAddTask} style={{ marginTop: '1.25rem', display: 'flex', gap: '0.75rem', flexWrap: 'wrap', alignItems: 'flex-end', background: 'rgba(255,255,255,0.02)', padding: '1rem', borderRadius: 'var(--radius-md)', border: '1px dashed var(--border-subtle)' }}>
          <div className="form-group" style={{ flex: '1 1 110px' }}>
            <label className="form-label">Task ID</label>
            <input
              type="text"
              placeholder="e.g. T6"
              className="form-input mono"
              value={newTask.task_id}
              onChange={(e) => setNewTask({ ...newTask, task_id: e.target.value })}
              required
            />
          </div>
          <div className="form-group" style={{ flex: '2 1 180px' }}>
            <label className="form-label">Task Name</label>
            <input
              type="text"
              placeholder="Human readable title"
              className="form-input"
              value={newTask.name}
              onChange={(e) => setNewTask({ ...newTask, name: e.target.value })}
            />
          </div>
          <div className="form-group" style={{ flex: '1 1 90px' }}>
            <label className="form-label">Duration</label>
            <input
              type="number"
              step="0.5"
              min="0.1"
              className="form-input mono"
              value={newTask.duration}
              onChange={(e) => setNewTask({ ...newTask, duration: e.target.value })}
              required
            />
          </div>
          <div className="form-group" style={{ flex: '2 1 200px' }}>
            <label className="form-label">Predecessors</label>
            <div style={{ display: 'flex', gap: '0.35rem', flexWrap: 'wrap', alignItems: 'center', minHeight: '34px' }}>
              {tasks.length > 0 ? (
                tasks.map((t) => {
                  const isDep = Array.isArray(newTask.dependencies)
                    ? newTask.dependencies.includes(t.task_id)
                    : newTask.dependencies.split(',').map((s) => s.trim()).includes(t.task_id);
                  return (
                    <button
                      key={t.task_id}
                      type="button"
                      onClick={() => handleToggleDepForNewTask(t.task_id)}
                      className="badge mono"
                      style={{
                        background: isDep ? 'var(--primary)' : 'rgba(255,255,255,0.06)',
                        color: isDep ? '#fff' : 'var(--text-secondary)',
                        border: isDep ? '1px solid var(--primary)' : '1px solid var(--border-subtle)',
                        cursor: 'pointer',
                        padding: '0.2rem 0.5rem',
                        fontSize: '0.75rem',
                      }}
                    >
                      {t.task_id}
                    </button>
                  );
                })
              ) : (
                <span style={{ fontSize: '0.75rem', color: 'var(--text-muted)' }}>None (first task)</span>
              )}
            </div>
          </div>
          <div className="form-group" style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', minWidth: '70px', paddingBottom: '0.25rem' }}>
            <label className="form-label" style={{ marginBottom: '0.4rem', fontSize: '0.75rem' }}>LLM Slot?</label>
            <input
              type="checkbox"
              checked={newTask.uses_llm}
              onChange={(e) => setNewTask({ ...newTask, uses_llm: e.target.checked })}
              style={{ accentColor: '#a855f7', width: 18, height: 18, cursor: 'pointer' }}
            />
          </div>
          <button type="submit" className="btn btn-primary" style={{ height: '38px' }}>
            <Plus size={16} /> Add Task
          </button>
        </form>
      </div>

      {/* JSON Editor Modal */}
      {showJsonModal && (
        <div
          style={{
            position: 'fixed',
            inset: 0,
            background: 'rgba(0,0,0,0.7)',
            backdropFilter: 'blur(8px)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            zIndex: 1000,
            padding: '1rem',
          }}
        >
          <div className="card" style={{ maxWidth: '700px', width: '100%', maxHeight: '85vh', display: 'flex', flexDirection: 'column' }}>
            <div className="card-header">
              <h3 className="card-title">
                <FileText size={18} /> Edit Workflow JSON Payload
              </h3>
            </div>
            <textarea
              className="form-input mono"
              rows={16}
              style={{ width: '100%', fontSize: '0.8rem', resize: 'vertical' }}
              value={jsonInput}
              onChange={(e) => setJsonInput(e.target.value)}
            />
            <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.75rem', marginTop: '1rem' }}>
              <button className="btn btn-secondary" onClick={() => setShowJsonModal(false)}>
                Cancel
              </button>
              <button className="btn btn-primary" onClick={handleApplyJson}>
                Apply Workflow JSON
              </button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
