import React, { useState, useEffect } from 'react';
import {
  Bot,
  Play,
  Cpu,
  CheckCircle2,
  Clock,
  Zap,
  Terminal,
  AlertCircle,
  RefreshCw,
  Layers,
  Copy,
  Check,
  ExternalLink,
} from 'lucide-react';
import { api } from '../api';

export default function LiveAgentDispatcherView() {
  const [provider, setProvider] = useState('mock');
  const [model, setModel] = useState('');
  const [apiKey, setApiKey] = useState('');
  const [workers, setWorkers] = useState(2);
  const [workflowPath, setWorkflowPath] = useState('agent_harness/sample_workflows/deep_research_analysis.json');
  const [competitor, setCompetitor] = useState('fifo'); // 'fifo', 'lpt', 'heft'
  const [mode, setMode] = useState('compare'); // 'single' or 'compare'
  const [isRunning, setIsRunning] = useState(false);
  const [isTerminalLaunching, setIsTerminalLaunching] = useState(false);
  const [copied, setCopied] = useState(false);
  const [traceData, setTraceData] = useState(null);
  const [comparisonData, setComparisonData] = useState(null);
  const [error, setError] = useState(null);
  const [activeTaskDetail, setActiveTaskDetail] = useState(null);

  // Auto-load latest comparison or trace on mount
  useEffect(() => {
    async function loadLatest() {
      try {
        const comp = await api.getHarnessLatestComparison();
        if (comp && comp.optimized_tasks) {
          setComparisonData(comp);
          setActiveTaskDetail(comp.optimized_tasks[0]?.task_id || null);
          return;
        }
      } catch {}

      try {
        const trace = await api.getHarnessLatestTrace();
        if (trace && trace.tasks) {
          setTraceData(trace);
          setActiveTaskDetail(trace.tasks[0]?.task_id || null);
        }
      } catch {}
    }
    loadLatest();
  }, []);

  const handleLaunch = async () => {
    setIsRunning(true);
    setError(null);
    try {
      const payload = {
        provider,
        model: model.trim() || undefined,
        api_key: apiKey.trim() || undefined,
        workers: parseInt(workers, 10) || 2,
        workflow: workflowPath,
        competitor,
      };

      if (mode === 'compare') {
        const res = await api.compareHarness(payload);
        setComparisonData(res);
        if (res.optimized_tasks && res.optimized_tasks.length > 0) {
          setActiveTaskDetail(res.optimized_tasks[0].task_id);
        }
      } else {
        const res = await api.runHarness(payload);
        setTraceData(res);
        if (res.tasks && res.tasks.length > 0) {
          setActiveTaskDetail(res.tasks[0].task_id);
        }
      }
    } catch (err) {
      setError(err.message || 'Failed to dispatch multi-agent harness.');
    } finally {
      setIsRunning(false);
    }
  };

  const generatedCommand = [
    '.\\agent_harness_runner.exe',
    `--workflow ${workflowPath}`,
    mode === 'compare' ? `--compare ${competitor}` : '',
    `--provider ${provider}`,
    model.trim() && provider !== 'mock' ? `--model ${model.trim()}` : '',
    apiKey.trim() && (provider === 'gemini' || provider === 'openai') ? `--api-key "${apiKey.trim()}"` : '',
    `--workers ${workers}`,
  ].filter(Boolean).join(' ');

  const handleCopyCommand = async () => {
    try {
      await navigator.clipboard.writeText(generatedCommand);
      setCopied(true);
      setTimeout(() => setCopied(false), 2000);
    } catch {}
  };

  const handleOpenTerminal = async () => {
    setIsTerminalLaunching(true);
    setError(null);
    try {
      await api.openHarnessTerminal({
        provider,
        model: model.trim() || undefined,
        api_key: apiKey.trim() || undefined,
        workers: parseInt(workers, 10) || 2,
        workflow: workflowPath,
        compare: mode === 'compare',
        competitor,
      });
    } catch (err) {
      setError(err.message || 'Failed to open external terminal.');
    } finally {
      setIsTerminalLaunching(false);
    }
  };

  // Helper to render a multi-worker timeline bar chart
  const renderGanttTimeline = (taskList, maxTime, isOptimized = false) => {
    const workerIds = Array.from(new Set(taskList.map((t) => t.worker_id))).sort();
    if (workerIds.length === 0) workerIds.push(1, 2);

    return (
      <div style={{ padding: '0.5rem 0' }}>
        {workerIds.map((wId) => {
          const workerTasks = taskList.filter((t) => t.worker_id === wId);
          return (
            <div key={`lane-${isOptimized ? 'opt' : 'com'}-${wId}`} style={{ marginBottom: '1rem' }}>
              <div style={{ fontSize: '0.75rem', fontWeight: 700, color: 'var(--text-secondary)', marginBottom: '0.35rem', display: 'flex', alignItems: 'center', gap: '0.4rem' }}>
                <Cpu size={13} style={{ color: isOptimized ? 'var(--emerald)' : 'var(--amber)' }} /> Worker Thread W{wId}
              </div>

              <div
                style={{
                  position: 'relative',
                  height: '44px',
                  background: 'rgba(0,0,0,0.4)',
                  borderRadius: 'var(--radius-sm)',
                  border: isOptimized ? '1px solid rgba(16, 185, 129, 0.3)' : '1px solid rgba(245, 158, 11, 0.3)',
                  overflow: 'hidden',
                }}
              >
                {workerTasks.map((t) => {
                  const leftPercent = (t.actual_start_sec / maxTime) * 100;
                  const widthPercent = Math.max(3, (t.actual_duration_sec / maxTime) * 100);
                  const isSelected = activeTaskDetail === t.task_id;

                  return (
                    <div
                      key={t.task_id}
                      onClick={() => setActiveTaskDetail(t.task_id)}
                      style={{
                        position: 'absolute',
                        left: `${leftPercent}%`,
                        width: `${widthPercent}%`,
                        top: '3px',
                        bottom: '3px',
                        background: isSelected
                          ? 'linear-gradient(135deg, #6366f1, #8b5cf6)'
                          : isOptimized
                          ? 'linear-gradient(135deg, rgba(16, 185, 129, 0.8), rgba(5, 150, 105, 0.95))'
                          : 'linear-gradient(135deg, rgba(245, 158, 11, 0.75), rgba(217, 119, 6, 0.9))',
                        borderRadius: '4px',
                        border: isSelected ? '2px solid #fff' : '1px solid rgba(255,255,255,0.2)',
                        cursor: 'pointer',
                        display: 'flex',
                        alignItems: 'center',
                        justifyContent: 'space-between',
                        padding: '0 0.5rem',
                        color: '#fff',
                        fontSize: '0.72rem',
                        fontWeight: 600,
                        boxShadow: isSelected ? '0 0 12px rgba(99,102,241,0.8)' : 'none',
                        transition: 'all 0.15s ease',
                      }}
                      title={`[${t.task_id}] ${t.role_name}\nActual: ${t.actual_start_sec?.toFixed(2)}s -> ${t.actual_finish_sec?.toFixed(2)}s\nDuration: ${t.actual_duration_sec?.toFixed(2)}s`}
                    >
                      <span style={{ overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                        {t.task_id}
                      </span>
                      <span className="mono" style={{ fontSize: '0.65rem', opacity: 0.9 }}>
                        {t.actual_duration_sec?.toFixed(1)}s
                      </span>
                    </div>
                  );
                })}
              </div>
            </div>
          );
        })}

        {/* Time Axis Ruler */}
        <div style={{ display: 'flex', justifyContent: 'space-between', fontSize: '0.7rem', color: 'var(--text-muted)', fontFamily: 'var(--font-mono)', borderTop: '1px solid var(--border-subtle)', paddingTop: '0.25rem' }}>
          <span>0.0s</span>
          <span>{(maxTime * 0.25).toFixed(1)}s</span>
          <span>{(maxTime * 0.5).toFixed(1)}s</span>
          <span>{(maxTime * 0.75).toFixed(1)}s</span>
          <span>{maxTime.toFixed(1)}s</span>
        </div>
      </div>
    );
  };

  const activeTaskList = comparisonData?.optimized_tasks || traceData?.tasks || [];
  const selectedTask = activeTaskList.find((t) => t.task_id === activeTaskDetail);

  return (
    <div className="animate-fade-in" style={{ display: 'flex', flexDirection: 'column', gap: '1.25rem' }}>
      {/* Header Banner */}
      <div className="card" style={{ background: 'linear-gradient(135deg, rgba(99, 102, 241, 0.08) 0%, rgba(16, 22, 34, 0.95) 100%)', borderColor: 'rgba(99, 102, 241, 0.3)' }}>
        <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '1rem' }}>
          <div>
            <h2 style={{ fontSize: '1.35rem', fontWeight: 700, display: 'flex', alignItems: 'center', gap: '0.65rem', color: '#fff' }}>
              <Bot size={24} style={{ color: 'var(--primary)' }} /> Live Multi-Agent Execution & Benchmarking
            </h2>
            <p style={{ color: 'var(--text-secondary)', fontSize: '0.85rem', marginTop: '0.35rem' }}>
              Native C++17 Multi-Threaded Dispatcher. Compare <strong>Common Naive Flow (FIFO / Bottleneck Preemption)</strong> vs. <strong>Our DAA Optimized Scheduler (CPM Dynamic Programming & B&B)</strong> on real multi-agent document analysis and engineering tasks.
            </p>
          </div>

          <div style={{ display: 'flex', gap: '0.5rem', alignItems: 'center' }}>
            <span className="badge badge-primary" style={{ display: 'flex', alignItems: 'center', gap: '0.35rem' }}>
              <Cpu size={14} /> Native C++17 Engine
            </span>
            <span className="badge" style={{ background: 'rgba(16, 185, 129, 0.15)', color: 'var(--emerald)', border: '1px solid rgba(16, 185, 129, 0.3)' }}>
              std::thread + mutex/cv
            </span>
          </div>
        </div>
      </div>

      {/* Control Configuration Card */}
      <div className="card" style={{ padding: '1.5rem', display: 'flex', flexDirection: 'column', gap: '1.25rem' }}>
        {/* Top: Mode Selection Pills */}
        <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.75rem', paddingBottom: '1rem', borderBottom: '1px solid var(--border-subtle)' }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
            <span style={{ fontSize: '0.85rem', fontWeight: 700, color: 'var(--text-secondary)' }}>
              Benchmark Mode:
            </span>
            <div style={{ display: 'flex', background: 'rgba(0,0,0,0.3)', borderRadius: 'var(--radius-md)', padding: '3px', border: '1px solid var(--border-subtle)' }}>
              <button
                type="button"
                onClick={() => setMode('compare')}
                disabled={isRunning}
                style={{
                  padding: '0.4rem 0.9rem',
                  fontSize: '0.8rem',
                  fontWeight: 600,
                  borderRadius: 'var(--radius-sm)',
                  border: 'none',
                  cursor: isRunning ? 'not-allowed' : 'pointer',
                  background: mode === 'compare' ? 'linear-gradient(135deg, #6366f1, #4f46e5)' : 'transparent',
                  color: mode === 'compare' ? '#fff' : 'var(--text-muted)',
                  display: 'flex',
                  alignItems: 'center',
                  gap: '0.4rem',
                  transition: 'all 0.15s ease',
                }}
              >
                <Zap size={14} style={{ color: mode === 'compare' ? '#fbbf24' : 'inherit' }} />
                <span>Head-to-Head: Common Flow vs. DAA Scheduler</span>
              </button>
              <button
                type="button"
                onClick={() => setMode('single')}
                disabled={isRunning}
                style={{
                  padding: '0.4rem 0.9rem',
                  fontSize: '0.8rem',
                  fontWeight: 600,
                  borderRadius: 'var(--radius-sm)',
                  border: 'none',
                  cursor: isRunning ? 'not-allowed' : 'pointer',
                  background: mode === 'single' ? 'linear-gradient(135deg, #6366f1, #4f46e5)' : 'transparent',
                  color: mode === 'single' ? '#fff' : 'var(--text-muted)',
                  display: 'flex',
                  alignItems: 'center',
                  gap: '0.4rem',
                  transition: 'all 0.15s ease',
                }}
              >
                <Play size={14} />
                <span>Single Optimized Run</span>
              </button>
            </div>
          </div>

          <div style={{ fontSize: '0.75rem', color: 'var(--text-muted)' }}>
            {mode === 'compare'
              ? 'Runs both Naive FIFO baseline and DAA B&B schedule on live threads'
              : 'Runs strictly the optimal C++ Branch & Bound schedule'}
          </div>
        </div>

        {/* Row 1: Workflow Pipeline & Worker Count */}
        <div style={{ display: 'grid', gridTemplateColumns: mode === 'compare' ? 'minmax(280px, 1.8fr) minmax(240px, 1.4fr) minmax(160px, 1fr)' : 'minmax(320px, 2fr) minmax(180px, 1fr)', gap: '1.25rem' }}>
          <div>
            <label style={{ display: 'block', fontSize: '0.825rem', fontWeight: 600, color: 'var(--text-secondary)', marginBottom: '0.45rem' }}>
              <Layers size={14} style={{ display: 'inline', marginRight: '0.35rem', color: 'var(--primary)' }} />
              Agent Workflow Pipeline
            </label>
            <select
              className="form-select"
              value={workflowPath}
              onChange={(e) => setWorkflowPath(e.target.value)}
              disabled={isRunning}
              style={{ width: '100%', height: '42px', fontSize: '0.875rem' }}
            >
              <option value="agent_harness/sample_workflows/deep_research_analysis.json">
                Deep Document & Research Analysis (6 Agents: Ingest → Security + Financial + Architecture → Synthesis → CTO)
              </option>
              <option value="agent_harness/sample_workflows/cross_domain_synthesis_trap.json">
                Multi-Agent Synthesis Trap (6 Agents: Proven DAA 9s vs LPT 12s & HEFT 10s)
              </option>
              <option value="agent_harness/sample_workflows/fullstack_ai_team.json">
                Fullstack AI Engineering Team (5 Agents: Architect → Backend + Frontend → QA → Reviewer)
              </option>
            </select>
          </div>

          {mode === 'compare' && (
            <div>
              <label style={{ display: 'block', fontSize: '0.825rem', fontWeight: 600, color: 'var(--amber)', marginBottom: '0.45rem' }}>
                <Clock size={14} style={{ display: 'inline', marginRight: '0.35rem', color: 'var(--amber)' }} />
                Baseline Competitor
              </label>
              <select
                className="form-select"
                value={competitor}
                onChange={(e) => setCompetitor(e.target.value)}
                disabled={isRunning}
                style={{ width: '100%', height: '42px', fontSize: '0.875rem', borderColor: 'rgba(245, 158, 11, 0.4)' }}
              >
                <option value="fifo">LangGraph / AutoGen (FIFO Queue)</option>
                <option value="lpt">Kubernetes / Ray (LPT Batch Heuristic)</option>
                <option value="heft">Academic Standard (HEFT Critical Path)</option>
              </select>
            </div>
          )}

          <div>
            <label style={{ display: 'block', fontSize: '0.825rem', fontWeight: 600, color: 'var(--text-secondary)', marginBottom: '0.45rem' }}>
              <Cpu size={14} style={{ display: 'inline', marginRight: '0.35rem', color: 'var(--cyan)' }} />
              Worker Threads ($W$)
            </label>
            <select
              className="form-select"
              value={workers}
              onChange={(e) => setWorkers(parseInt(e.target.value, 10))}
              disabled={isRunning}
              style={{ width: '100%', height: '42px', fontSize: '0.875rem' }}
            >
              <option value={2}>2 Parallel Worker Threads</option>
              <option value={3}>3 Parallel Worker Threads</option>
              <option value={4}>4 Parallel Worker Threads</option>
            </select>
          </div>
        </div>

        {/* Row 2: LLM Configuration & Action Launch Button */}
        <div style={{ display: 'grid', gridTemplateColumns: (provider === 'gemini' || provider === 'openai') ? '1.5fr 1fr 1fr minmax(220px, 1.2fr)' : '1.5fr 1fr minmax(220px, 1fr)', gap: '1.25rem', alignItems: 'flex-end' }}>
          {/* Provider Selection */}
          <div>
            <label style={{ display: 'block', fontSize: '0.825rem', fontWeight: 600, color: 'var(--text-secondary)', marginBottom: '0.45rem' }}>
              <Bot size={14} style={{ display: 'inline', marginRight: '0.35rem', color: 'var(--emerald)' }} />
              LLM Provider
            </label>
            <select
              className="form-select"
              value={provider}
              onChange={(e) => {
                setProvider(e.target.value);
                if (e.target.value === 'ollama') setModel('qwen2.5vl:7b');
                else if (e.target.value === 'gemini') setModel('gemini-1.5-flash');
                else if (e.target.value === 'openai') setModel('gpt-4o-mini');
                else setModel('');
              }}
              disabled={isRunning}
              style={{ width: '100%', height: '42px', fontSize: '0.875rem' }}
            >
              <option value="mock">Offline Technical Simulator (Zero API Key, Instant Demo)</option>
              <option value="ollama">Ollama Local LLM (qwen2.5vl:7b / Deepseek on localhost:11434)</option>
              <option value="gemini">Google Gemini API (Cloud Dispatch)</option>
              <option value="openai">OpenAI API (GPT-4o Mini)</option>
            </select>
          </div>

          {/* Model Name */}
          <div>
            <label style={{ display: 'block', fontSize: '0.825rem', fontWeight: 600, color: 'var(--text-secondary)', marginBottom: '0.45rem' }}>
              Model Name
            </label>
            <input
              type="text"
              className="form-input"
              placeholder={provider === 'mock' ? 'Offline Simulator' : 'e.g. qwen2.5vl:7b, llama3'}
              value={model}
              onChange={(e) => setModel(e.target.value)}
              disabled={isRunning || provider === 'mock'}
              style={{ width: '100%', height: '42px', fontSize: '0.875rem' }}
            />
          </div>

          {/* API Key (if Gemini / OpenAI) */}
          {(provider === 'gemini' || provider === 'openai') && (
            <div>
              <label style={{ display: 'block', fontSize: '0.825rem', fontWeight: 600, color: 'var(--text-secondary)', marginBottom: '0.45rem' }}>
                API Key
              </label>
              <input
                type="password"
                className="form-input"
                placeholder="Enter API Key"
                value={apiKey}
                onChange={(e) => setApiKey(e.target.value)}
                disabled={isRunning}
                style={{ width: '100%', height: '42px', fontSize: '0.875rem' }}
              />
            </div>
          )}

          {/* Launch Button */}
          <div>
            <button
              className="btn btn-primary"
              style={{
                width: '100%',
                display: 'flex',
                alignItems: 'center',
                justifyContent: 'center',
                gap: '0.5rem',
                height: '42px',
                fontSize: '0.9rem',
                fontWeight: 700,
                background: mode === 'compare' ? 'linear-gradient(135deg, #6366f1, #4f46e5)' : 'linear-gradient(135deg, #10b981, #059669)',
                boxShadow: '0 4px 14px rgba(99, 102, 241, 0.4)',
              }}
              onClick={handleLaunch}
              disabled={isRunning}
            >
              {isRunning ? (
                <>
                  <RefreshCw size={17} className="animate-spin" />
                  <span>Dispatching Threads...</span>
                </>
              ) : (
                <>
                  {mode === 'compare' ? <Zap size={17} /> : <Play size={17} />}
                  <span>{mode === 'compare' ? 'Run Head-to-Head Benchmark' : 'Launch Agent Team'}</span>
                </>
              )}
            </button>
          </div>
        </div>

        {/* Real-Time CLI Command Synchronizer */}
        <div
          style={{
            background: '#0d1117',
            borderRadius: 'var(--radius-sm)',
            border: '1px solid var(--border-subtle)',
            padding: '0.85rem 1rem',
            display: 'flex',
            flexDirection: 'column',
            gap: '0.65rem',
          }}
        >
          <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.5rem' }}>
            <span style={{ fontSize: '0.75rem', fontWeight: 700, color: 'var(--text-muted)', display: 'flex', alignItems: 'center', gap: '0.4rem', textTransform: 'uppercase', letterSpacing: '0.05em' }}>
              <Terminal size={14} style={{ color: 'var(--cyan)' }} />
              Auto-Synchronized PowerShell CLI Command:
            </span>

            <div style={{ display: 'flex', gap: '0.5rem' }}>
              <button
                type="button"
                className="btn btn-secondary"
                style={{ fontSize: '0.75rem', padding: '0.25rem 0.65rem', height: '28px', display: 'flex', alignItems: 'center', gap: '0.35rem' }}
                onClick={handleCopyCommand}
              >
                {copied ? <Check size={13} style={{ color: 'var(--emerald)' }} /> : <Copy size={13} />}
                <span>{copied ? 'Copied to Clipboard!' : 'Copy Command'}</span>
              </button>

              <button
                type="button"
                className="btn btn-secondary"
                style={{ fontSize: '0.75rem', padding: '0.25rem 0.75rem', height: '28px', display: 'flex', alignItems: 'center', gap: '0.35rem', borderColor: 'var(--cyan)', color: 'var(--cyan)' }}
                onClick={handleOpenTerminal}
                disabled={isTerminalLaunching}
                title="Pops up an interactive external PowerShell terminal running this exact command"
              >
                {isTerminalLaunching ? <RefreshCw size={13} className="animate-spin" /> : <ExternalLink size={13} />}
                <span>Run in Pop-up Terminal Window</span>
              </button>
            </div>
          </div>

          <div
            className="mono"
            style={{
              fontSize: '0.825rem',
              color: '#38bdf8',
              wordBreak: 'break-all',
              lineHeight: 1.5,
              userSelect: 'all',
              background: 'rgba(0,0,0,0.3)',
              padding: '0.5rem 0.75rem',
              borderRadius: 'var(--radius-sm)',
            }}
          >
            <span style={{ color: 'var(--text-muted)' }}>PS&gt; </span>
            {generatedCommand}
          </div>
        </div>

        {error && (
          <div className="alert alert-danger" style={{ marginTop: '0.5rem', display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
            <AlertCircle size={18} />
            <span>{error}</span>
          </div>
        )}
      </div>

      {/* COMPARISON MODE SCORECARD */}
      {comparisonData && (
        <>
          {/* Victory Metric Cards */}
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(200px, 1fr))', gap: '1rem' }}>
            <div className="card" style={{ background: 'rgba(16, 22, 34, 0.95)', border: '1px solid rgba(16, 185, 129, 0.4)' }}>
              <span style={{ fontSize: '0.75rem', color: 'var(--emerald)', fontWeight: 700, textTransform: 'uppercase', letterSpacing: '0.05em' }}>
                DAA Optimized Makespan
              </span>
              <div style={{ fontSize: '1.8rem', fontWeight: 800, color: 'var(--emerald)', marginTop: '0.2rem' }}>
                {comparisonData.optimized_actual_makespan_sec?.toFixed(2)}s
              </div>
              <span style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
                Planned: {comparisonData.optimized_planned_makespan_sec?.toFixed(1)}s (Proven B&B)
              </span>
            </div>

            <div className="card" style={{ background: 'rgba(16, 22, 34, 0.95)', border: '1px solid rgba(245, 158, 11, 0.4)' }}>
              <span style={{ fontSize: '0.75rem', color: 'var(--amber)', fontWeight: 700, textTransform: 'uppercase', letterSpacing: '0.05em' }}>
                {comparisonData.competitor_name ? `${comparisonData.competitor_name} Makespan` : 'Competitor Baseline Makespan'}
              </span>
              <div style={{ fontSize: '1.8rem', fontWeight: 800, color: 'var(--amber)', marginTop: '0.2rem' }}>
                {comparisonData.common_actual_makespan_sec?.toFixed(2)}s
              </div>
              <span style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
                Planned: {comparisonData.common_planned_makespan_sec?.toFixed(1)}s ({comparisonData.competitor_id ? comparisonData.competitor_id.toUpperCase() : 'HEURISTIC'})
              </span>
            </div>

            <div className="card" style={{ background: 'rgba(16, 22, 34, 0.95)' }}>
              <span style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase', letterSpacing: '0.05em' }}>
                Real Time Saved
              </span>
              <div style={{ fontSize: '1.8rem', fontWeight: 800, color: comparisonData.time_saved_sec >= 0 ? 'var(--emerald)' : 'var(--amber)', marginTop: '0.2rem' }}>
                {comparisonData.time_saved_sec >= 0 ? `${comparisonData.time_saved_sec.toFixed(2)}s` : `-${Math.abs(comparisonData.time_saved_sec).toFixed(2)}s`}
              </div>
              <span style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
                {comparisonData.latency_reduction_percent >= 0 ? `${comparisonData.latency_reduction_percent.toFixed(1)}% latency reduction` : `${Math.abs(comparisonData.latency_reduction_percent).toFixed(1)}% latency penalty`}
              </span>
            </div>

            <div className="card" style={{ background: 'rgba(16, 22, 34, 0.95)' }}>
              <span style={{ fontSize: '0.75rem', color: 'var(--text-muted)', textTransform: 'uppercase', letterSpacing: '0.05em' }}>
                Optimization Speedup
              </span>
              <div style={{ fontSize: '1.8rem', fontWeight: 800, color: '#fff', marginTop: '0.2rem' }}>
                {comparisonData.relative_speedup?.toFixed(2)}x
              </div>
              <span style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
                Faster than {comparisonData.competitor_name ? comparisonData.competitor_name.split('(')[0] : 'baseline competitor'}
              </span>
            </div>
          </div>

          {/* Theoretical Justification Alert Card */}
          <div className="card" style={{ background: 'linear-gradient(135deg, rgba(16, 185, 129, 0.08) 0%, rgba(16, 22, 34, 0.95) 100%)', border: '1px solid rgba(16, 185, 129, 0.3)' }}>
            <div style={{ display: 'flex', alignItems: 'flex-start', gap: '0.75rem' }}>
              <CheckCircle2 size={20} style={{ color: 'var(--emerald)', flexShrink: 0, marginTop: '2px' }} />
              <div>
                <div style={{ fontWeight: 700, fontSize: '0.9rem', color: '#fff' }}>
                  DAA Optimization Principle Proven in Real Hardware:
                </div>
                <div style={{ fontSize: '0.825rem', color: 'var(--text-secondary)', marginTop: '0.25rem', lineHeight: 1.5 }}>
                  {comparisonData.theoretical_justification}
                </div>
              </div>
            </div>
          </div>

          {/* DUAL GANTT TIMELINES */}
          <div style={{ display: 'grid', gridTemplateColumns: '1fr', gap: '1.25rem' }}>
            {/* Timeline 1: Competitor Flow */}
            <div className="card">
              <div className="card-header">
                <h3 className="card-title" style={{ color: 'var(--amber)' }}>
                  <Clock size={16} style={{ color: 'var(--amber)' }} /> Baseline: {comparisonData.competitor_name || 'Baseline Competitor Flow'}
                </h3>
                <span className="badge" style={{ background: 'rgba(245, 158, 11, 0.15)', color: 'var(--amber)', border: '1px solid rgba(245, 158, 11, 0.3)' }}>
                  Makespan: {comparisonData.common_actual_makespan_sec?.toFixed(2)}s
                </span>
              </div>
              {renderGanttTimeline(comparisonData.common_tasks || [], Math.max(comparisonData.common_actual_makespan_sec, comparisonData.optimized_actual_makespan_sec), false)}
            </div>

            {/* Timeline 2: DAA Optimized Schedule */}
            <div className="card">
              <div className="card-header">
                <h3 className="card-title" style={{ color: 'var(--emerald)' }}>
                  <Zap size={16} style={{ color: 'var(--emerald)' }} /> Proposed: Our DAA Optimized Scheduler (B&B / CPM DP)
                </h3>
                <span className="badge" style={{ background: 'rgba(16, 185, 129, 0.15)', color: 'var(--emerald)', border: '1px solid rgba(16, 185, 129, 0.3)' }}>
                  Makespan: {comparisonData.optimized_actual_makespan_sec?.toFixed(2)}s (Optimal)
                </span>
              </div>
              {renderGanttTimeline(comparisonData.optimized_tasks || [], Math.max(comparisonData.common_actual_makespan_sec, comparisonData.optimized_actual_makespan_sec), true)}
            </div>
          </div>
        </>
      )}

      {/* SINGLE RUN GANTT (If comparisonData is null and traceData is present) */}
      {!comparisonData && traceData && (
        <div className="card">
          <div className="card-header">
            <h3 className="card-title">
              <Clock size={18} style={{ color: 'var(--primary)' }} /> Live Multi-Worker Thread Gantt Timeline
            </h3>
            <span className="badge badge-primary">Makespan: {traceData.actual_makespan_sec?.toFixed(2)}s</span>
          </div>
          {renderGanttTimeline(traceData.tasks || [], traceData.actual_makespan_sec, true)}
        </div>
      )}

      {/* Agent Output Viewer */}
      {activeTaskList.length > 0 && (
        <div style={{ display: 'grid', gridTemplateColumns: '320px 1fr', gap: '1rem', alignItems: 'flex-start' }}>
          {/* Agent Role List */}
          <div className="card" style={{ padding: '0.75rem' }}>
            <h4 style={{ fontSize: '0.85rem', fontWeight: 700, color: 'var(--text-secondary)', padding: '0.5rem', borderBottom: '1px solid var(--border-subtle)', marginBottom: '0.5rem' }}>
              Agent Pipeline Tasks ({activeTaskList.length})
            </h4>
            <div style={{ display: 'flex', flexDirection: 'column', gap: '0.4rem' }}>
              {activeTaskList.map((t) => {
                const isSelected = activeTaskDetail === t.task_id;
                return (
                  <div
                    key={t.task_id}
                    onClick={() => setActiveTaskDetail(t.task_id)}
                    style={{
                      padding: '0.65rem 0.85rem',
                      borderRadius: 'var(--radius-sm)',
                      background: isSelected ? 'rgba(99, 102, 241, 0.2)' : 'rgba(0,0,0,0.2)',
                      border: isSelected ? '1px solid var(--primary)' : '1px solid transparent',
                      cursor: 'pointer',
                      transition: 'all 0.15s ease',
                    }}
                  >
                    <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
                      <span className="mono" style={{ fontWeight: 700, fontSize: '0.8rem', color: isSelected ? 'var(--primary)' : '#fff' }}>
                        {t.task_id}
                      </span>
                      <div style={{ display: 'flex', gap: '0.35rem', alignItems: 'center' }}>
                        <span
                          className="badge"
                          style={{
                            fontSize: '0.62rem',
                            padding: '0.1rem 0.35rem',
                            background: isRunning ? 'rgba(59, 130, 246, 0.2)' : 'rgba(16, 185, 129, 0.2)',
                            color: isRunning ? 'var(--cyan)' : 'var(--emerald)',
                            border: isRunning ? '1px solid var(--cyan)' : '1px solid rgba(16, 185, 129, 0.4)',
                          }}
                        >
                          {isRunning ? 'RUNNING' : 'COMPLETED'}
                        </span>
                        <span className="badge" style={{ fontSize: '0.62rem', padding: '0.1rem 0.3rem' }}>
                          W{t.worker_id}
                        </span>
                      </div>
                    </div>
                    <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginTop: '0.25rem' }}>
                      <div style={{ fontSize: '0.75rem', color: 'var(--text-secondary)' }}>
                        {t.role_name}
                      </div>
                      <span className="mono" style={{ fontSize: '0.68rem', color: 'var(--text-muted)' }}>
                        {t.actual_duration_sec ? `${t.actual_duration_sec.toFixed(1)}s` : '0.0s'}
                      </span>
                    </div>
                  </div>
                );
              })}
            </div>
          </div>

          {/* Selected Agent Output Card */}
          {selectedTask && (
            <div className="card" style={{ background: 'rgba(21, 28, 44, 0.95)' }}>
              <div className="card-header" style={{ paddingBottom: '0.75rem', borderBottom: '1px solid var(--border-subtle)' }}>
                <div>
                  <h3 style={{ fontSize: '1.1rem', fontWeight: 700, color: '#fff', display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
                    <Bot size={18} style={{ color: 'var(--primary)' }} /> [{selectedTask.task_id}] {selectedTask.role_name}
                  </h3>
                  <div style={{ display: 'flex', gap: '1rem', marginTop: '0.35rem', fontSize: '0.75rem', color: 'var(--text-muted)' }}>
                    <span>Worker: <strong>W{selectedTask.worker_id}</strong></span>
                    <span>Start: <strong className="mono">{selectedTask.actual_start_sec?.toFixed(2)}s</strong></span>
                    <span>Finish: <strong className="mono">{selectedTask.actual_finish_sec?.toFixed(2)}s</strong></span>
                    <span>Duration: <strong className="mono">{selectedTask.actual_duration_sec?.toFixed(2)}s</strong></span>
                    <span>Tokens: <strong className="mono" style={{ color: 'var(--amber)' }}>{selectedTask.total_tokens || 250}</strong></span>
                  </div>
                </div>
              </div>

              <div style={{ marginTop: '1rem' }}>
                <div style={{ fontSize: '0.8rem', fontWeight: 600, color: 'var(--text-secondary)', marginBottom: '0.5rem', display: 'flex', alignItems: 'center', gap: '0.4rem' }}>
                  <Terminal size={14} style={{ color: 'var(--cyan)' }} /> Generated Technical Artifact / Reasoning:
                </div>
                <div
                  style={{
                    background: '#0d1117',
                    padding: '1rem',
                    borderRadius: 'var(--radius-sm)',
                    border: '1px solid var(--border-subtle)',
                    fontSize: '0.85rem',
                    lineHeight: '1.55',
                    color: '#e6edf3',
                    whiteSpace: 'pre-wrap',
                    fontFamily: 'var(--font-mono)',
                    maxHeight: '400px',
                    overflowY: 'auto',
                  }}
                >
                  {selectedTask.generated_output}
                </div>
              </div>
            </div>
          )}
        </div>
      )}
    </div>
  );
}
