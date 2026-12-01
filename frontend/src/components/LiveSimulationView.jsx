import React, { useState, useEffect, useMemo, useRef } from 'react';
import {
  Play,
  Pause,
  RotateCcw,
  Square,
  Bot,
  Sparkles,
  Zap,
  Send,
  Activity,
  Gauge,
  Terminal,
  Clock,
  KeyRound,
  Cpu,
  MessageSquareText,
  AlertTriangle,
  ShieldCheck,
  Wrench,
  Eye,
  Brain,
  Wand2,
} from 'lucide-react';
import {
  MODEL_PROVIDERS,
  ENV_CONFIG,
  getEnvKeyForProvider,
  planWorkflowWithAI,
  runReActAgent,
  resolveAgentProfile,
} from '../llmRunner';

const SHOWCASE_MISSIONS = [
  {
    label: 'Algorithms Benchmark + Theory',
    prompt: 'Compare Merge Sort vs Quick Sort empirically with a real JavaScript benchmark, Wikipedia theory, and final recommendation',
    workflow: {
      workflow_id: 'showcase_sort_agents',
      name: 'Multi-Agent Mission: Sort Algorithms Lab',
      number_of_workers: 3,
      k_llm_slots: 2,
      tasks: [
        { task_id: 'T1', name: 'Wiki Research: Merge Sort', duration: 4, dependencies: [], task_type: 'researcher', uses_llm: true },
        { task_id: 'T2', name: 'Wiki Research: Quick Sort', duration: 4, dependencies: [], task_type: 'researcher', uses_llm: true },
        { task_id: 'T3', name: 'JS Benchmark: Merge vs Quick', duration: 6, dependencies: ['T1', 'T2'], task_type: 'coder', uses_llm: true },
        { task_id: 'T4', name: 'Academic Papers Lookup', duration: 4, dependencies: ['T1'], task_type: 'researcher', uses_llm: true },
        { task_id: 'T5', name: 'Synthesize Comparison Report', duration: 5, dependencies: ['T3', 'T4'], task_type: 'writer', uses_llm: true },
        { task_id: 'T6', name: 'Critic Audit & Verify Numbers', duration: 3, dependencies: ['T5'], task_type: 'critic', uses_llm: true },
      ],
    },
  },
  {
    label: 'Parallel Scheduling & Graham Bound',
    prompt: 'Investigate Graham List Scheduling Theorem on Wikipedia, run a JS simulation proving the 2-1/m bound, and audit results',
    workflow: {
      workflow_id: 'showcase_graham_agents',
      name: 'Multi-Agent Mission: Graham Scheduling Proof',
      number_of_workers: 3,
      k_llm_slots: 2,
      tasks: [
        { task_id: 'T1', name: 'Research P||Cmax & Graham 1966', duration: 4, dependencies: [], task_type: 'researcher', uses_llm: true },
        { task_id: 'T2', name: 'JS Simulation: 3 vs 4 Workers', duration: 5, dependencies: [], task_type: 'coder', uses_llm: true },
        { task_id: 'T3', name: 'Verify Approximation Ratio in JS', duration: 4, dependencies: ['T1', 'T2'], task_type: 'analyst', uses_llm: true },
        { task_id: 'T4', name: 'Critic Review & Summary', duration: 4, dependencies: ['T3'], task_type: 'critic', uses_llm: true },
      ],
    },
  },
];

function buildFallbackWorkflow(goalText, numWorkers = 3, kLlmSlots = 2) {
  const cleanGoal = (goalText || '').trim() || 'Analyze topic with live research & quantitative code verification';
  const shortLabel = cleanGoal.length > 42 ? `${cleanGoal.slice(0, 42)}...` : cleanGoal;

  return {
    workflow_id: `live_mission_${Date.now().toString().slice(-4)}`,
    name: `Live Mission: ${shortLabel}`,
    number_of_workers: Math.max(3, numWorkers),
    k_llm_slots: kLlmSlots,
    tasks: [
      { task_id: 'T1', name: 'Live Wiki Research: Background', duration: 4, dependencies: [], task_type: 'researcher', uses_llm: true },
      { task_id: 'T2', name: 'Live Papers & Tech Search', duration: 4, dependencies: [], task_type: 'researcher', uses_llm: true },
      { task_id: 'T3', name: 'Run JS Quantitative Analysis', duration: 5, dependencies: ['T1', 'T2'], task_type: 'coder', uses_llm: true },
      { task_id: 'T4', name: 'Synthesize Draft Deliverable', duration: 5, dependencies: ['T3'], task_type: 'writer', uses_llm: true },
      { task_id: 'T5', name: 'Critic Verification & Audit', duration: 3, dependencies: ['T4'], task_type: 'critic', uses_llm: true },
    ],
  };
}

export default function LiveSimulationView({
  workflow,
  setWorkflow,
  activeSchedule,
  onRunSchedule,
  onLoadSample,
  sampleList,
  loading,
}) {
  const [goalInput, setGoalInput] = useState(SHOWCASE_MISSIONS[0].prompt);
  const [selectedAlgo, setSelectedAlgo] = useState('branch_and_bound');
  const [selectedPolicy, setSelectedPolicy] = useState('CRITICAL_PATH');
  const [useAiPlanner, setUseAiPlanner] = useState(true);

  // Execution Mode: 'real' (ReAct + real tools + LLM) vs 'sim' (timeline playback)
  const [execMode, setExecMode] = useState('real');
  const [provider, setProvider] = useState(ENV_CONFIG.defaultProvider);
  const [modelName, setModelName] = useState(
    ENV_CONFIG.defaultModel || MODEL_PROVIDERS[ENV_CONFIG.defaultProvider]?.defaultModel || 'gemini-2.5-flash'
  );
  const [apiKey, setApiKey] = useState(() => sessionStorage.getItem('daa_agent_api_key') || '');
  const [showKeyOverride, setShowKeyOverride] = useState(false);
  const [ollamaUrl, setOllamaUrl] = useState(ENV_CONFIG.ollamaUrl);
  const [planningStatus, setPlanningStatus] = useState('');

  // Timeline Simulation state
  const [simTime, setSimTime] = useState(0);
  const [isPlaying, setIsPlaying] = useState(false);
  const [speed, setSpeed] = useState(1);

  // Real ReAct Execution state
  const [realRunning, setRealRunning] = useState(false);
  const [realElapsed, setRealElapsed] = useState(0);
  const [realTaskStates, setRealTaskStates] = useState({});
  const [realOutputs, setRealOutputs] = useState({});
  const [realEvents, setRealEvents] = useState([]);
  const [realActiveLlm, setRealActiveLlm] = useState(0);
  const [realError, setRealError] = useState(null);
  const [selectedTaskId, setSelectedTaskId] = useState(null);

  const rafRef = useRef(null);
  const lastFrameRef = useRef(null);
  const logEndRef = useRef(null);
  const abortRef = useRef(null);
  const realTimerRef = useRef(null);

  const tasks = workflow?.tasks || [];
  const scheduledTasks = activeSchedule?.tasks || [];
  const makespan = activeSchedule?.makespan || 0;
  const numWorkers = activeSchedule?.number_of_workers || workflow?.number_of_workers || 3;
  const kLlmSlots = workflow?.k_llm_slots || null;

  const envApiKey = getEnvKeyForProvider(provider);
  const effectiveApiKey = apiKey.trim() || envApiKey;

  const scheduleMap = useMemo(() => {
    const m = {};
    scheduledTasks.forEach((st) => {
      m[st.task_id] = st;
    });
    return m;
  }, [scheduledTasks]);

  useEffect(() => {
    if (apiKey) {
      sessionStorage.setItem('daa_agent_api_key', apiKey);
    } else {
      sessionStorage.removeItem('daa_agent_api_key');
    }
  }, [apiKey]);

  useEffect(() => {
    setSimTime(0);
    setIsPlaying(false);
  }, [activeSchedule]);

  // Simulation playback loop
  useEffect(() => {
    if (execMode !== 'sim' || !isPlaying || makespan <= 0) {
      if (rafRef.current) cancelAnimationFrame(rafRef.current);
      lastFrameRef.current = null;
      return;
    }

    const tick = (now) => {
      if (lastFrameRef.current === null) lastFrameRef.current = now;
      const dtSec = ((now - lastFrameRef.current) / 1000) * speed;
      lastFrameRef.current = now;

      setSimTime((prev) => {
        const next = prev + dtSec;
        if (next >= makespan) {
          setIsPlaying(false);
          return makespan;
        }
        return next;
      });
      rafRef.current = requestAnimationFrame(tick);
    };

    rafRef.current = requestAnimationFrame(tick);
    return () => {
      if (rafRef.current) cancelAnimationFrame(rafRef.current);
      lastFrameRef.current = null;
    };
  }, [execMode, isPlaying, speed, makespan]);

  // Real wall-clock timer
  useEffect(() => {
    if (!realRunning) {
      if (realTimerRef.current) clearInterval(realTimerRef.current);
      return;
    }
    const t0 = performance.now();
    realTimerRef.current = setInterval(() => {
      setRealElapsed((performance.now() - t0) / 1000);
    }, 100);
    return () => clearInterval(realTimerRef.current);
  }, [realRunning]);

  useEffect(() => {
    if (logEndRef.current && (isPlaying || realRunning)) {
      logEndRef.current.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
    }
  }, [simTime, realEvents.length, isPlaying, realRunning]);

  // Real parallel ReAct agent executor following the C++17 schedule
  const executeRealWorkflow = async (targetWf, targetSchedule, missionText) => {
    if (!targetSchedule?.tasks?.length) {
      setRealError('No scheduled tasks available. Schedule a workflow first.');
      return;
    }
    if (MODEL_PROVIDERS[provider]?.requiresKey && !effectiveApiKey) {
      setRealError(`No ${MODEL_PROVIDERS[provider].label} key found. Add GEMINI_API_KEY in DAA-CP/.env (and restart npm run dev), switch to Local Ollama, or enter a key above.`);
      return;
    }

    if (abortRef.current) abortRef.current.abort();
    const controller = new AbortController();
    abortRef.current = controller;

    setRealError(null);
    setRealRunning(true);
    setRealElapsed(0);
    setRealOutputs({});
    setRealEvents([]);
    setRealActiveLlm(0);
    setSelectedTaskId(null);

    const wfTasks = targetWf?.tasks || [];
    const schTasks = targetSchedule.tasks;
    const taskById = Object.fromEntries(wfTasks.map((t) => [t.task_id, t]));
    const startClock = performance.now();
    const nowSec = () => (performance.now() - startClock) / 1000;

    const initStates = {};
    wfTasks.forEach((t) => {
      const st = schTasks.find((s) => s.task_id === t.task_id);
      initStates[t.task_id] = {
        status: (t.dependencies || []).length === 0 ? 'READY' : 'BLOCKED',
        workerId: st?.worker_id || null,
        liveStep: '',
        trace: [],
        st,
      };
    });
    setRealTaskStates(initStates);

    const pushEvent = (ev) => {
      setRealEvents((prev) => [...prev, ev]);
    };

    const resolvers = {};
    const donePromises = {};
    const outputsMap = {};
    wfTasks.forEach((t) => {
      donePromises[t.task_id] = new Promise((res) => {
        resolvers[t.task_id] = res;
      });
    });

    const maxLlmSlots = targetWf?.k_llm_slots || 99;
    let currentLlmInFlight = 0;
    const llmWaitQueue = [];
    const acquireLlmSlot = () =>
      new Promise((resolve) => {
        if (currentLlmInFlight < maxLlmSlots) {
          currentLlmInFlight++;
          setRealActiveLlm(currentLlmInFlight);
          resolve();
        } else {
          llmWaitQueue.push(() => {
            currentLlmInFlight++;
            setRealActiveLlm(currentLlmInFlight);
            resolve();
          });
        }
      });
    const releaseLlmSlot = () => {
      currentLlmInFlight = Math.max(0, currentLlmInFlight - 1);
      setRealActiveLlm(currentLlmInFlight);
      if (llmWaitQueue.length > 0) llmWaitQueue.shift()();
    };

    const workerQueues = {};
    for (let i = 1; i <= (targetSchedule.number_of_workers || 1); i++) {
      workerQueues[`W${i}`] = [];
    }
    [...schTasks]
      .sort((a, b) => a.start_time - b.start_time)
      .forEach((st) => {
        if (!workerQueues[st.worker_id]) workerQueues[st.worker_id] = [];
        workerQueues[st.worker_id].push(st);
      });

    try {
      await Promise.all(
        Object.entries(workerQueues).map(async ([workerId, queue]) => {
          for (const st of queue) {
            if (controller.signal.aborted) return;
            const taskDef = taskById[st.task_id] || { task_id: st.task_id, name: st.name, dependencies: [] };
            const profile = resolveAgentProfile(taskDef);

            const deps = taskDef.dependencies || [];
            if (deps.length > 0) {
              await Promise.all(deps.map((d) => donePromises[d]));
            }
            if (controller.signal.aborted) return;

            setRealTaskStates((prev) => ({
              ...prev,
              [st.task_id]: { ...prev[st.task_id], status: 'READY', liveStep: 'Acquiring LLM slot...' },
            }));

            await acquireLlmSlot();
            const startedAt = nowSec();

            setRealTaskStates((prev) => ({
              ...prev,
              [st.task_id]: {
                ...prev[st.task_id],
                status: 'RUNNING',
                liveStep: `Step 1: ${profile.roleName} thinking...`,
              },
            }));

            pushEvent({
              time: startedAt,
              type: 'START',
              workerId,
              taskId: st.task_id,
              name: taskDef.name || st.task_id,
              roleBadge: profile.badge,
              model: modelName,
            });

            let agentResult;
            try {
              const predOuts = {};
              deps.forEach((d) => {
                if (outputsMap[d]) predOuts[d] = outputsMap[d];
              });

              agentResult = await runReActAgent({
                provider,
                model: modelName,
                apiKey: effectiveApiKey,
                ollamaUrl,
                missionGoal: missionText || targetWf?.name,
                task: taskDef,
                workerId,
                predecessorOutputs: predOuts,
                maxSteps: 3,
                signal: controller.signal,
                onStep: (entry, fullTrace) => {
                  const stepLabel =
                    entry.action === 'final'
                      ? `Step ${entry.step}: Synthesizing final answer`
                      : `Step ${entry.step}: ${entry.action}(${String(entry.actionInput).slice(0, 28)}...)`;

                  setRealTaskStates((prev) => ({
                    ...prev,
                    [st.task_id]: {
                      ...prev[st.task_id],
                      liveStep: stepLabel,
                      trace: fullTrace,
                    },
                  }));

                  if (entry.action !== 'final' && entry.observation !== 'Executing real tool...') {
                    pushEvent({
                      time: nowSec(),
                      type: 'TOOL',
                      workerId,
                      taskId: st.task_id,
                      name: `${entry.action}`,
                      detail: String(entry.actionInput).slice(0, 70),
                      roleBadge: profile.badge,
                    });
                  }
                },
              });
            } finally {
              releaseLlmSlot();
            }

            const finishedAt = nowSec();
            outputsMap[st.task_id] = agentResult.finalAnswer;

            setRealOutputs((prev) => ({
              ...prev,
              [st.task_id]: {
                text: agentResult.finalAnswer,
                trace: agentResult.trace,
                roleName: agentResult.roleName,
                roleBadge: agentResult.roleBadge,
                modelUsed: agentResult.modelUsed,
                workerId,
                duration: agentResult.elapsedSec,
              },
            }));
            setSelectedTaskId(st.task_id);

            setRealTaskStates((prev) => ({
              ...prev,
              [st.task_id]: {
                ...prev[st.task_id],
                status: 'COMPLETED',
                liveStep: `Done (${agentResult.trace.length} steps)`,
                trace: agentResult.trace,
              },
            }));

            pushEvent({
              time: finishedAt,
              type: 'FINISH',
              workerId,
              taskId: st.task_id,
              name: taskDef.name || st.task_id,
              roleBadge: agentResult.roleBadge,
              model: agentResult.modelUsed,
            });

            resolvers[st.task_id]?.();
          }
        })
      );
    } catch (err) {
      if (err.name !== 'AbortError') {
        setRealError(err.message || 'Agent execution failed.');
      }
    } finally {
      setRealRunning(false);
    }
  };

  // Unified live task states
  const liveTaskStates = useMemo(() => {
    if (execMode === 'real' && Object.keys(realTaskStates).length > 0) {
      return realTaskStates;
    }

    const states = {};
    tasks.forEach((t) => {
      const st = scheduleMap[t.task_id];
      if (!st) {
        states[t.task_id] = { status: 'BLOCKED', progress: 0, workerId: null };
        return;
      }
      if (simTime >= st.finish_time - 1e-6 && makespan > 0) {
        states[t.task_id] = { status: 'COMPLETED', progress: 100, workerId: st.worker_id, st };
      } else if (simTime >= st.start_time - 1e-6 && simTime < st.finish_time - 1e-6) {
        const pct = st.duration > 0 ? Math.min(100, Math.max(0, ((simTime - st.start_time) / st.duration) * 100)) : 100;
        states[t.task_id] = { status: 'RUNNING', progress: pct, workerId: st.worker_id, st };
      } else {
        const allDepsDone = (t.dependencies || []).every((depId) => {
          const depSt = scheduleMap[depId];
          return depSt && simTime >= depSt.finish_time - 1e-6;
        });
        states[t.task_id] = { status: allDepsDone ? 'READY' : 'BLOCKED', progress: 0, workerId: st.worker_id, st };
      }
    });
    return states;
  }, [execMode, realTaskStates, tasks, scheduleMap, simTime, makespan]);

  // Unified live worker agent cards
  const workerAgents = useMemo(() => {
    const list = [];
    for (let i = 1; i <= numWorkers; i++) {
      const wid = `W${i}`;
      const assigned = scheduledTasks
        .filter((st) => st.worker_id === wid)
        .sort((a, b) => a.start_time - b.start_time);

      if (execMode === 'real' && Object.keys(realTaskStates).length > 0) {
        const runningEntry = assigned.find((st) => realTaskStates[st.task_id]?.status === 'RUNNING');
        const completedCount = assigned.filter((st) => realTaskStates[st.task_id]?.status === 'COMPLETED').length;
        const allDone = assigned.length > 0 && completedCount === assigned.length;
        const liveState = runningEntry ? realTaskStates[runningEntry.task_id] : null;
        const roleInfo = runningEntry ? resolveAgentProfile(tasks.find((t) => t.task_id === runningEntry.task_id) || runningEntry) : null;

        list.push({
          workerId: wid,
          state: runningEntry ? 'ACTIVE' : allDone ? 'FINISHED' : 'IDLE',
          currentTask: runningEntry || null,
          roleBadge: roleInfo?.badge || null,
          liveStep: liveState?.liveStep || '',
          progress: runningEntry ? 65 : 0,
          completedCount,
          totalAssigned: assigned.length,
        });
      } else {
        const running = assigned.find((st) => simTime >= st.start_time - 1e-6 && simTime < st.finish_time - 1e-6);
        const completedCount = assigned.filter((st) => simTime >= st.finish_time - 1e-6).length;
        const allDone = makespan > 0 && simTime >= makespan - 1e-6;
        const progress = running && running.duration > 0 ? Math.min(100, ((simTime - running.start_time) / running.duration) * 100) : 0;
        const roleInfo = running ? resolveAgentProfile(tasks.find((t) => t.task_id === running.task_id) || running) : null;

        list.push({
          workerId: wid,
          state: running ? 'ACTIVE' : allDone ? 'FINISHED' : 'IDLE',
          currentTask: running || null,
          roleBadge: roleInfo?.badge || null,
          liveStep: running ? `${progress.toFixed(0)}% complete` : '',
          progress,
          completedCount,
          totalAssigned: assigned.length,
        });
      }
    }
    return list;
  }, [execMode, realTaskStates, numWorkers, scheduledTasks, tasks, simTime, makespan]);

  const activeLlmCount =
    execMode === 'real' ? realActiveLlm : workerAgents.filter((w) => w.currentTask?.uses_llm).length;

  const visibleEvents = useMemo(() => {
    if (execMode === 'real') return realEvents;
    const events = [];
    scheduledTasks.forEach((st) => {
      events.push({ time: st.start_time, type: 'START', workerId: st.worker_id, taskId: st.task_id, name: st.name || st.task_id });
      events.push({ time: st.finish_time, type: 'FINISH', workerId: st.worker_id, taskId: st.task_id, name: st.name || st.task_id });
    });
    events.sort((a, b) => (Math.abs(a.time - b.time) > 1e-6 ? a.time - b.time : a.type === 'FINISH' ? -1 : 1));
    return events.filter((ev) => ev.time <= simTime + 1e-6);
  }, [execMode, realEvents, scheduledTasks, simTime]);

  // DAG layout
  const { nodePositions, edgeList, svgWidth, svgHeight } = useMemo(() => {
    if (!tasks.length) return { nodePositions: {}, edgeList: [], svgWidth: 700, svgHeight: 300 };
    const ranks = {};
    tasks.forEach((t) => { ranks[t.task_id] = 0; });
    let changed = true;
    let iter = 0;
    while (changed && iter < tasks.length + 2) {
      changed = false;
      iter++;
      tasks.forEach((t) => {
        (t.dependencies || []).forEach((dep) => {
          if (ranks[dep] !== undefined && ranks[dep] + 1 > ranks[t.task_id]) {
            ranks[t.task_id] = ranks[dep] + 1;
            changed = true;
          }
        });
      });
    }
    const buckets = {};
    tasks.forEach((t) => {
      const r = ranks[t.task_id] || 0;
      if (!buckets[r]) buckets[r] = [];
      buckets[r].push(t);
    });
    const layerCount = Object.keys(buckets).length;
    const maxBucket = Math.max(1, ...Object.values(buckets).map((b) => b.length));
    const layerWidth = 215;
    const nodeH = 74;
    const gapY = 26;
    const totalH = Math.max(275, maxBucket * (nodeH + gapY) + 60);
    const totalW = Math.max(660, layerCount * layerWidth + 80);

    const positions = {};
    Object.entries(buckets).forEach(([rStr, bTasks]) => {
      const r = parseInt(rStr, 10);
      const x = 40 + r * layerWidth;
      const colH = bTasks.length * nodeH + (bTasks.length - 1) * gapY;
      const startY = Math.max(30, (totalH - colH) / 2);
      bTasks.forEach((t, idx) => {
        positions[t.task_id] = { x, y: startY + idx * (nodeH + gapY), task: t };
      });
    });

    const edges = [];
    tasks.forEach((t) => {
      (t.dependencies || []).forEach((dep) => {
        if (positions[dep] && positions[t.task_id]) {
          edges.push({ from: dep, to: t.task_id, fromPos: positions[dep], toPos: positions[t.task_id] });
        }
      });
    });
    return { nodePositions: positions, edgeList: edges, svgWidth: totalW, svgHeight: totalH };
  }, [tasks]);

  // Dispatch Mission: Optional AI Planner -> C++17 Scheduler -> Live ReAct Agents
  const handleDispatchGoal = async (e) => {
    e.preventDefault();
    setRealError(null);
    let targetWf;

    if (execMode === 'real' && useAiPlanner) {
      if (MODEL_PROVIDERS[provider]?.requiresKey && !effectiveApiKey) {
        setRealError(`No ${MODEL_PROVIDERS[provider].label} key found. Add it to DAA-CP/.env or switch to Local Ollama.`);
        return;
      }
      try {
        setPlanningStatus(`Planner Agent (${modelName}) decomposing mission into a DAG...`);
        const planned = await planWorkflowWithAI({
          provider,
          model: modelName,
          apiKey: effectiveApiKey,
          ollamaUrl,
          goal: goalInput,
          numWorkers: Math.max(3, workflow?.number_of_workers || 3),
          kLlmSlots: workflow?.k_llm_slots || 2,
        });
        targetWf = planned.workflow;
      } catch (err) {
        setPlanningStatus('');
        setRealError(`AI Planner fell back to template (${err.message})`);
        targetWf = buildFallbackWorkflow(goalInput, workflow?.number_of_workers || 3, workflow?.k_llm_slots || 2);
      } finally {
        setPlanningStatus('');
      }
    } else {
      targetWf = buildFallbackWorkflow(goalInput, workflow?.number_of_workers || 3, workflow?.k_llm_slots || 2);
    }

    await setWorkflow(targetWf);
    const sch = await onRunSchedule(selectedAlgo, selectedPolicy, 'parallel', targetWf);
    if (execMode === 'real' && sch) {
      await executeRealWorkflow(targetWf, sch, goalInput);
    } else {
      setSimTime(0);
      setIsPlaying(true);
    }
  };

  const handleLoadShowcase = async (mission) => {
    setGoalInput(mission.prompt);
    setRealError(null);
    setRealOutputs({});
    setRealEvents([]);
    setRealTaskStates({});
    await setWorkflow(mission.workflow);
    await onRunSchedule(selectedAlgo, selectedPolicy, 'parallel', mission.workflow);
  };

  const handleRunCurrent = async () => {
    const sch = await onRunSchedule(selectedAlgo, selectedPolicy, 'parallel');
    if (execMode === 'real' && sch) {
      await executeRealWorkflow(workflow, sch, goalInput || workflow?.name);
    } else {
      setSimTime(0);
      setIsPlaying(true);
    }
  };

  const completedTasksCount = Object.values(liveTaskStates).filter((s) => s.status === 'COMPLETED').length;
  const overallProgress =
    execMode === 'real' && tasks.length > 0
      ? (completedTasksCount / tasks.length) * 100
      : makespan > 0
      ? Math.min(100, (simTime / makespan) * 100)
      : 0;

  const inspectedOutput = selectedTaskId ? realOutputs[selectedTaskId] : null;
  const inspectedLiveState = selectedTaskId ? realTaskStates[selectedTaskId] : null;
  const activeTrace = inspectedOutput?.trace || inspectedLiveState?.trace || [];

  return (
    <div className="animate-fade-in" style={{ display: 'flex', flexDirection: 'column', gap: '1.25rem' }}>
      {/* 1. Mission Dispatch & Real Multi-Agent Config */}
      <div
        className="card"
        style={{
          background: 'linear-gradient(135deg, rgba(24, 34, 62, 0.92) 0%, rgba(13, 18, 30, 0.98) 100%)',
          borderColor: 'rgba(99, 102, 241, 0.4)',
        }}
      >
        <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'flex-start', flexWrap: 'wrap', gap: '1rem', marginBottom: '0.9rem' }}>
          <div>
            <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', marginBottom: '0.35rem', flexWrap: 'wrap' }}>
              <span className="live-pill">
                <span className="live-pill-dot" />
                {execMode === 'real' ? 'AUTONOMOUS REACT AGENTS + C++17 SCHEDULER' : 'C++17 TIMELINE SIMULATION'}
              </span>
              <span className="badge badge-neutral">
                {activeSchedule?.algorithm || 'Ready'} {activeSchedule?.optimality_proven ? '• Proven Optimal' : ''}
              </span>
            </div>
            <h1 style={{ fontSize: '1.45rem', fontWeight: 800 }}>
              {workflow?.name || 'Live Multi-Agent Execution'}
            </h1>
            <p style={{ color: 'var(--text-secondary)', fontSize: '0.84rem', marginTop: '0.2rem' }}>
              Specialist agents (<strong>Researcher</strong>, <strong>Coder/Analyst</strong>, <strong>Synthesizer/Critic</strong>) execute live Wikipedia, OpenAlex/HN, and Sandboxed JS tools on workers scheduled by C++17.
            </p>
          </div>

          <div style={{ display: 'flex', gap: '0.45rem', flexWrap: 'wrap', alignItems: 'center' }}>
            <button className={`btn ${execMode === 'real' ? 'btn-primary' : 'btn-secondary'}`} onClick={() => setExecMode('real')}>
              <Cpu size={14} /> Real ReAct Agents
            </button>
            <button className={`btn ${execMode === 'sim' ? 'btn-primary' : 'btn-secondary'}`} onClick={() => setExecMode('sim')}>
              <Clock size={14} /> Timeline Sim
            </button>
          </div>
        </div>

        {/* Real Model Config Strip */}
        {execMode === 'real' && (
          <div
            style={{
              display: 'flex',
              gap: '0.65rem',
              flexWrap: 'wrap',
              alignItems: 'center',
              padding: '0.75rem',
              marginBottom: '0.85rem',
              borderRadius: '10px',
              background: 'rgba(8, 11, 17, 0.55)',
              border: '1px solid var(--border-subtle)',
            }}
          >
            <select
              className="form-select"
              value={provider}
              onChange={(e) => {
                const nextP = e.target.value;
                setProvider(nextP);
                setModelName(MODEL_PROVIDERS[nextP].defaultModel);
              }}
            >
              {Object.entries(MODEL_PROVIDERS).map(([key, info]) => (
                <option key={key} value={key}>{info.label}</option>
              ))}
            </select>

            <select className="form-select" value={modelName} onChange={(e) => setModelName(e.target.value)}>
              {(MODEL_PROVIDERS[provider]?.models || []).map((m) => (
                <option key={m} value={m}>{m}</option>
              ))}
            </select>

            {MODEL_PROVIDERS[provider]?.requiresKey ? (
              envApiKey && !showKeyOverride ? (
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flex: 1, minWidth: '210px' }}>
                  <span className="badge badge-optimal" style={{ padding: '0.35rem 0.65rem' }}>
                    <ShieldCheck size={14} /> Key loaded from .env
                  </span>
                  <button
                    type="button"
                    className="btn btn-secondary"
                    style={{ padding: '0.25rem 0.55rem', fontSize: '0.74rem' }}
                    onClick={() => setShowKeyOverride(true)}
                  >
                    Override
                  </button>
                </div>
              ) : (
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.4rem', flex: 1, minWidth: '220px' }}>
                  <KeyRound size={14} style={{ color: 'var(--amber)' }} />
                  <input
                    type="password"
                    className="form-input"
                    style={{ flex: 1 }}
                    placeholder={`Set in DAA-CP/.env or paste ${MODEL_PROVIDERS[provider].label} Key...`}
                    value={apiKey}
                    onChange={(e) => setApiKey(e.target.value)}
                  />
                  {envApiKey && (
                    <button
                      type="button"
                      className="btn btn-secondary"
                      style={{ padding: '0.25rem 0.55rem', fontSize: '0.74rem' }}
                      onClick={() => { setApiKey(''); setShowKeyOverride(false); }}
                    >
                      Use .env
                    </button>
                  )}
                </div>
              )
            ) : (
              <input
                type="text"
                className="form-input"
                style={{ minWidth: '210px' }}
                placeholder="Ollama URL (http://localhost:11434)"
                value={ollamaUrl}
                onChange={(e) => setOllamaUrl(e.target.value)}
              />
            )}

            <label style={{ display: 'flex', alignItems: 'center', gap: '0.35rem', fontSize: '0.78rem', color: 'var(--text-secondary)', cursor: 'pointer' }}>
              <input type="checkbox" checked={useAiPlanner} onChange={(e) => setUseAiPlanner(e.target.checked)} />
              <Wand2 size={13} style={{ color: 'var(--violet)' }} /> AI Auto-Plan DAG
            </label>
          </div>
        )}

        {/* Quick 1-Click Real Agent Showcases + Scheduler Controls */}
        <div style={{ display: 'flex', gap: '0.55rem', flexWrap: 'wrap', marginBottom: '0.75rem', alignItems: 'center' }}>
          {SHOWCASE_MISSIONS.map((m) => (
            <button
              key={m.label}
              type="button"
              className="btn btn-secondary"
              style={{ fontSize: '0.76rem', padding: '0.38rem 0.7rem', borderColor: 'rgba(6, 182, 212, 0.35)' }}
              onClick={() => handleLoadShowcase(m)}
              disabled={realRunning}
            >
              <Sparkles size={13} style={{ color: 'var(--cyan)' }} /> {m.label}
            </button>
          ))}

          <select
            className="form-select"
            value=""
            onChange={(e) => { if (e.target.value) onLoadSample(e.target.value); }}
            style={{ minWidth: '175px' }}
          >
            <option value="">Load Sample JSON...</option>
            {(sampleList || []).map((s) => (
              <option key={s.filename} value={s.filename}>{s.name || s.filename}</option>
            ))}
          </select>

          <select className="form-select" value={selectedAlgo} onChange={(e) => setSelectedAlgo(e.target.value)}>
            <option value="branch_and_bound">Branch & Bound (Exact)</option>
            <option value="greedy">Greedy Scheduler</option>
            <option value="backtrack">Exact Backtracking</option>
          </select>

          {selectedAlgo === 'greedy' && (
            <select className="form-select" value={selectedPolicy} onChange={(e) => setSelectedPolicy(e.target.value)}>
              <option value="CRITICAL_PATH">Critical Path</option>
              <option value="LPT">LPT</option>
              <option value="SPT">SPT</option>
              <option value="FIFO">FIFO</option>
              <option value="LIST">LIST</option>
            </select>
          )}

          <button className="btn btn-primary" onClick={handleRunCurrent} disabled={loading || realRunning || Boolean(planningStatus)}>
            <Zap size={15} /> {execMode === 'real' ? 'Run Current Workflow' : 'Simulate Current'}
          </button>

          {realRunning && (
            <button
              className="btn btn-secondary"
              onClick={() => abortRef.current?.abort()}
              style={{ borderColor: 'rgba(244, 63, 94, 0.5)', color: '#fb7185' }}
            >
              <Square size={14} /> Stop
            </button>
          )}
        </div>

        {/* Mission Prompt Input */}
        <form onSubmit={handleDispatchGoal} style={{ display: 'flex', gap: '0.65rem', flexWrap: 'wrap' }}>
          <input
            type="text"
            className="form-input"
            style={{ flex: 1, minWidth: '260px' }}
            placeholder='Enter any real mission (e.g. "Research Dijkstra algorithm on Wikipedia, benchmark it in JS, and audit complexity")'
            value={goalInput}
            onChange={(e) => setGoalInput(e.target.value)}
          />
          <button type="submit" className="btn btn-accent" disabled={loading || realRunning || Boolean(planningStatus)}>
            <Send size={15} /> {useAiPlanner && execMode === 'real' ? 'AI Plan + Schedule + Run' : 'Dispatch to Agents'}
          </button>
        </form>

        {planningStatus && (
          <div className="alert alert-info" style={{ marginTop: '0.75rem' }}>
            <span>{planningStatus}</span>
          </div>
        )}

        {realError && (
          <div className="alert alert-danger" style={{ marginTop: '0.75rem', display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
            <AlertTriangle size={16} />
            <span>{realError}</span>
          </div>
        )}
      </div>

      {/* 2. Status / Playback Bar */}
      <div className="card" style={{ padding: '0.85rem 1.25rem' }}>
        <div style={{ display: 'flex', alignItems: 'center', gap: '1rem', flexWrap: 'wrap', justifyContent: 'space-between' }}>
          {execMode === 'sim' ? (
            <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem', flex: 1, flexWrap: 'wrap' }}>
              <button
                className={`btn ${isPlaying ? 'btn-secondary' : 'btn-primary'}`}
                onClick={() => { if (simTime >= makespan - 1e-6) setSimTime(0); setIsPlaying((p) => !p); }}
                disabled={makespan <= 0}
              >
                {isPlaying ? <><Pause size={15} /> Pause</> : <><Play size={15} /> Simulate</>}
              </button>
              <button className="btn btn-secondary" onClick={() => { setIsPlaying(false); setSimTime(0); }}>
                <RotateCcw size={15} />
              </button>
              <div style={{ display: 'flex', alignItems: 'center', gap: '0.3rem' }}>
                <Gauge size={14} style={{ color: 'var(--text-muted)' }} />
                {[0.5, 1, 2, 4].map((spd) => (
                  <button
                    key={spd}
                    className={`btn ${speed === spd ? 'btn-primary' : 'btn-secondary'}`}
                    style={{ padding: '0.25rem 0.5rem', fontSize: '0.74rem' }}
                    onClick={() => setSpeed(spd)}
                  >
                    {spd}x
                  </button>
                ))}
              </div>
              <input
                type="range"
                min={0}
                max={makespan || 1}
                step={0.05}
                value={simTime}
                onChange={(e) => { setIsPlaying(false); setSimTime(parseFloat(e.target.value)); }}
                style={{ flex: 1, minWidth: '160px', accentColor: 'var(--primary)' }}
              />
              <span style={{ fontFamily: 'var(--font-mono)', fontSize: '0.84rem', color: 'var(--cyan)' }}>
                t = {simTime.toFixed(1)}s / {makespan.toFixed(1)}s
              </span>
            </div>
          ) : (
            <div style={{ display: 'flex', alignItems: 'center', gap: '1.25rem', flexWrap: 'wrap' }}>
              <span style={{ fontFamily: 'var(--font-mono)', fontSize: '0.86rem', color: 'var(--cyan)' }}>
                Wall Clock: <strong>{realElapsed.toFixed(1)}s</strong>
              </span>
              <span style={{ fontFamily: 'var(--font-mono)', fontSize: '0.84rem', color: 'var(--text-secondary)' }}>
                C++ Predicted Makespan: <strong>{makespan.toFixed(1)}s</strong>
              </span>
              <span style={{ fontSize: '0.82rem', color: 'var(--text-secondary)' }}>
                Model: <strong>{provider} / {modelName}</strong>
              </span>
            </div>
          )}

          <div style={{ display: 'flex', gap: '0.6rem', alignItems: 'center' }}>
            <span className="badge badge-optimal">{completedTasksCount} / {tasks.length} Done</span>
            {kLlmSlots !== null && (
              <span className="badge" style={{ background: 'rgba(139, 92, 246, 0.16)', color: '#c4b5fd', border: '1px solid rgba(139, 92, 246, 0.4)' }}>
                <Sparkles size={12} /> LLM Slots: {activeLlmCount} / {kLlmSlots}
              </span>
            )}
          </div>
        </div>

        <div style={{ marginTop: '0.7rem', height: '5px', background: 'rgba(255,255,255,0.06)', borderRadius: '999px', overflow: 'hidden' }}>
          <div
            style={{
              width: `${overallProgress}%`,
              height: '100%',
              background: 'linear-gradient(90deg, var(--primary), var(--cyan), var(--emerald))',
              transition: 'width 0.2s ease',
            }}
          />
        </div>
      </div>

      {/* 3. Live Worker Agent Cards */}
      <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(240px, 1fr))', gap: '1rem' }}>
        {workerAgents.map((agent) => {
          const isActive = agent.state === 'ACTIVE';
          const isFinished = agent.state === 'FINISHED';
          return (
            <div key={agent.workerId} className={`card agent-card ${isActive ? 'agent-card-active' : ''}`} style={{ padding: '1rem' }}>
              <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '0.6rem' }}>
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
                  <div
                    style={{
                      width: '32px',
                      height: '32px',
                      borderRadius: '8px',
                      display: 'flex',
                      alignItems: 'center',
                      justifyContent: 'center',
                      background: isActive ? 'rgba(6, 182, 212, 0.18)' : isFinished ? 'rgba(16, 185, 129, 0.15)' : 'rgba(100, 116, 139, 0.15)',
                      color: isActive ? 'var(--cyan)' : isFinished ? 'var(--emerald)' : 'var(--text-muted)',
                    }}
                  >
                    <Bot size={18} />
                  </div>
                  <div>
                    <div style={{ fontWeight: 700, fontSize: '0.95rem' }}>Worker {agent.workerId}</div>
                    <div style={{ fontSize: '0.72rem', color: 'var(--text-muted)' }}>
                      {agent.completedCount}/{agent.totalAssigned} tasks
                    </div>
                  </div>
                </div>
                <span className={`badge ${isActive ? 'badge-info' : isFinished ? 'badge-optimal' : 'badge-neutral'}`}>
                  {isActive && <span className="pulse-dot" />}
                  {agent.state}
                </span>
              </div>

              {agent.currentTask ? (
                <div
                  style={{ background: 'rgba(15, 23, 42, 0.75)', border: '1px solid rgba(6, 182, 212, 0.25)', borderRadius: '8px', padding: '0.6rem 0.75rem', cursor: 'pointer' }}
                  onClick={() => setSelectedTaskId(agent.currentTask.task_id)}
                >
                  <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: '0.4rem' }}>
                    <span style={{ fontSize: '0.82rem', fontWeight: 600, color: 'var(--text-primary)' }}>
                      {agent.currentTask.task_id}: {agent.currentTask.name}
                    </span>
                    {agent.roleBadge && (
                      <span style={{ fontSize: '0.64rem', color: '#c4b5fd', background: 'rgba(139,92,246,0.2)', padding: '1px 6px', borderRadius: '4px', whiteSpace: 'nowrap' }}>
                        {agent.roleBadge}
                      </span>
                    )}
                  </div>
                  <div style={{ fontSize: '0.72rem', color: 'var(--cyan)', marginTop: '0.3rem', fontFamily: 'var(--font-mono)' }}>
                    {agent.liveStep || `Running on ${modelName}...`}
                  </div>
                </div>
              ) : (
                <div style={{ background: 'rgba(15, 23, 42, 0.4)', border: '1px dashed rgba(255,255,255,0.08)', borderRadius: '8px', padding: '0.7rem', fontSize: '0.78rem', color: 'var(--text-muted)', textAlign: 'center' }}>
                  {isFinished ? 'All assigned tasks completed' : 'Waiting on dependencies / ready queue...'}
                </div>
              )}
            </div>
          );
        })}
      </div>

      {/* 4. DAG + ReAct Trace Inspector (Left) & Live Feed (Right) */}
      <div style={{ display: 'grid', gridTemplateColumns: 'minmax(0, 2.2fr) minmax(300px, 1fr)', gap: '1.25rem' }}>
        <div style={{ display: 'flex', flexDirection: 'column', gap: '1.25rem' }}>
          <div className="card">
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '0.75rem', flexWrap: 'wrap', gap: '0.5rem' }}>
              <h3 style={{ fontSize: '1rem', fontWeight: 700, display: 'flex', alignItems: 'center', gap: '0.45rem' }}>
                <Activity size={16} style={{ color: 'var(--primary)' }} /> Live DAG Pipeline (Click any node to inspect ReAct trace & tools)
              </h3>
              <div style={{ display: 'flex', gap: '0.75rem', fontSize: '0.72rem' }}>
                <span style={{ color: '#94a3b8' }}>● Blocked</span>
                <span style={{ color: '#f59e0b' }}>● Ready</span>
                <span style={{ color: '#06b6d4' }}>● Running</span>
                <span style={{ color: '#10b981' }}>● Completed</span>
              </div>
            </div>

            <div style={{ overflowX: 'auto', background: 'rgba(8, 11, 17, 0.65)', borderRadius: '10px', border: '1px solid var(--border-subtle)', padding: '0.5rem' }}>
              <svg width={svgWidth} height={svgHeight} style={{ display: 'block', minWidth: '100%' }}>
                <defs>
                  <marker id="live-arrow" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto"><path d="M0,0 L8,4 L0,8 Z" fill="#475569" /></marker>
                  <marker id="live-arrow-active" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto"><path d="M0,0 L8,4 L0,8 Z" fill="#06b6d4" /></marker>
                  <marker id="live-arrow-done" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto"><path d="M0,0 L8,4 L0,8 Z" fill="#10b981" /></marker>
                </defs>

                {edgeList.map((edge) => {
                  const x1 = edge.fromPos.x + 166;
                  const y1 = edge.fromPos.y + 37;
                  const x2 = edge.toPos.x;
                  const y2 = edge.toPos.y + 37;
                  const cx1 = x1 + (x2 - x1) * 0.45;
                  const cx2 = x2 - (x2 - x1) * 0.45;
                  const fromState = liveTaskStates[edge.from]?.status;
                  const toState = liveTaskStates[edge.to]?.status;
                  const isFlowing = fromState === 'COMPLETED' && (toState === 'RUNNING' || toState === 'READY');
                  const isDone = fromState === 'COMPLETED' && toState === 'COMPLETED';
                  return (
                    <path
                      key={`${edge.from}->${edge.to}`}
                      d={`M ${x1} ${y1} C ${cx1} ${y1}, ${cx2} ${y2}, ${x2} ${y2}`}
                      fill="none"
                      stroke={isDone ? '#10b981' : isFlowing ? '#06b6d4' : '#334155'}
                      strokeWidth={isFlowing || isDone ? 2.4 : 1.5}
                      strokeDasharray={isFlowing ? '6 4' : undefined}
                      className={isFlowing ? 'edge-flow-anim' : ''}
                      markerEnd={isDone ? 'url(#live-arrow-done)' : isFlowing ? 'url(#live-arrow-active)' : 'url(#live-arrow)'}
                    />
                  );
                })}

                {Object.values(nodePositions).map(({ x, y, task }) => {
                  const stInfo = liveTaskStates[task.task_id] || { status: 'BLOCKED' };
                  const status = stInfo.status;
                  const roleProfile = resolveAgentProfile(task);
                  const isSelected = selectedTaskId === task.task_id;
                  const strokeColor = isSelected
                    ? '#c084fc'
                    : status === 'COMPLETED'
                    ? '#10b981'
                    : status === 'RUNNING'
                    ? '#06b6d4'
                    : status === 'READY'
                    ? '#f59e0b'
                    : '#334155';
                  const fillColor = status === 'COMPLETED' ? 'rgba(16, 185, 129, 0.14)' : status === 'RUNNING' ? 'rgba(6, 182, 212, 0.18)' : status === 'READY' ? 'rgba(245, 158, 11, 0.12)' : 'rgba(15, 23, 42, 0.9)';

                  return (
                    <g
                      key={task.task_id}
                      transform={`translate(${x}, ${y})`}
                      style={{ cursor: 'pointer' }}
                      onClick={() => setSelectedTaskId(task.task_id)}
                    >
                      <rect width="166" height="74" rx="10" fill={fillColor} stroke={strokeColor} strokeWidth={status === 'RUNNING' || isSelected ? 2.5 : 1.5} />
                      <text x="10" y="20" fill="#f8fafc" fontSize="11.5" fontWeight="700" fontFamily="var(--font-mono)">
                        {task.task_id} {stInfo.workerId ? `(${stInfo.workerId})` : ''}
                      </text>
                      <text x="10" y="37" fill="#e2e8f0" fontSize="11" fontWeight="600">
                        {(task.name || task.task_id).slice(0, 21)}
                      </text>
                      <text x="10" y="53" fill="#a78bfa" fontSize="9.5" fontWeight="700" fontFamily="var(--font-mono)">
                        {roleProfile.badge}
                      </text>
                      <text x="10" y="66" fill={strokeColor} fontSize="9.5" fontWeight="600" fontFamily="var(--font-mono)">
                        {status}
                      </text>
                    </g>
                  );
                })}
              </svg>
            </div>
          </div>

          {/* Full ReAct Trace & Final Output Inspector */}
          {selectedTaskId && (inspectedOutput || activeTrace.length > 0) && (
            <div className="card" style={{ borderColor: 'rgba(16, 185, 129, 0.35)' }}>
              <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '0.75rem', flexWrap: 'wrap', gap: '0.5rem' }}>
                <h3 style={{ fontSize: '1rem', fontWeight: 700, display: 'flex', alignItems: 'center', gap: '0.45rem' }}>
                  <MessageSquareText size={16} style={{ color: 'var(--emerald)' }} />
                  ReAct Trace & Output: {selectedTaskId} {inspectedOutput ? `(${inspectedOutput.roleName} • ${inspectedOutput.workerId})` : ''}
                </h3>
                {inspectedOutput && (
                  <span className="badge badge-neutral">
                    {inspectedOutput.modelUsed} • {inspectedOutput.duration.toFixed(2)}s
                  </span>
                )}
              </div>

              {/* Step-by-Step ReAct Trace */}
              {activeTrace.length > 0 && (
                <div style={{ display: 'flex', flexDirection: 'column', gap: '0.6rem', marginBottom: inspectedOutput ? '0.9rem' : 0 }}>
                  {activeTrace.map((tr, idx) => (
                    <div
                      key={idx}
                      style={{
                        padding: '0.65rem 0.8rem',
                        borderRadius: '8px',
                        background: 'rgba(15, 23, 42, 0.72)',
                        border: '1px solid var(--border-subtle)',
                        fontSize: '0.8rem',
                      }}
                    >
                      <div style={{ display: 'flex', alignItems: 'center', gap: '0.45rem', color: '#c4b5fd', fontWeight: 700, marginBottom: '0.25rem' }}>
                        <Brain size={14} /> Step {tr.step} Thought:
                      </div>
                      <div style={{ color: 'var(--text-secondary)', marginBottom: tr.action !== 'final' ? '0.45rem' : 0 }}>
                        {tr.thought || 'Evaluating next step...'}
                      </div>

                      {tr.action !== 'final' && (
                        <>
                          <div style={{ display: 'flex', alignItems: 'center', gap: '0.4rem', color: 'var(--cyan)', fontWeight: 700, marginTop: '0.35rem' }}>
                            <Wrench size={13} /> Tool Call: <code>{tr.action}</code>
                          </div>
                          <pre style={{ margin: '0.25rem 0 0.45rem', padding: '0.45rem', borderRadius: '6px', background: 'rgba(8, 11, 17, 0.85)', color: '#e2e8f0', fontSize: '0.75rem', whiteSpace: 'pre-wrap', overflowX: 'auto' }}>
                            {tr.actionInput}
                          </pre>
                          <div style={{ display: 'flex', alignItems: 'center', gap: '0.4rem', color: 'var(--emerald)', fontWeight: 700 }}>
                            <Eye size={13} /> Real Tool Observation:
                          </div>
                          <pre style={{ margin: '0.25rem 0 0', padding: '0.45rem', borderRadius: '6px', background: 'rgba(8, 11, 17, 0.85)', color: '#cbd5e1', fontSize: '0.75rem', whiteSpace: 'pre-wrap', maxHeight: '170px', overflowY: 'auto' }}>
                            {tr.observation}
                          </pre>
                        </>
                      )}
                    </div>
                  ))}
                </div>
              )}

              {inspectedOutput && (
                <div>
                  <div style={{ fontSize: '0.78rem', fontWeight: 700, color: 'var(--emerald)', marginBottom: '0.35rem' }}>
                    Final Hand-Off Output (Passed to Downstream Tasks):
                  </div>
                  <pre
                    style={{
                      whiteSpace: 'pre-wrap',
                      fontFamily: 'var(--font-sans)',
                      fontSize: '0.84rem',
                      lineHeight: 1.55,
                      color: 'var(--text-primary)',
                      background: 'rgba(8, 11, 17, 0.75)',
                      padding: '0.85rem',
                      borderRadius: '8px',
                      border: '1px solid rgba(16, 185, 129, 0.28)',
                      maxHeight: '260px',
                      overflowY: 'auto',
                    }}
                  >
                    {inspectedOutput.text}
                  </pre>
                </div>
              )}
            </div>
          )}
        </div>

        {/* Right Panel: Live Execution & Tool Call Feed */}
        <div className="card" style={{ display: 'flex', flexDirection: 'column', maxHeight: '650px' }}>
          <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '0.75rem' }}>
            <h3 style={{ fontSize: '1rem', fontWeight: 700, display: 'flex', alignItems: 'center', gap: '0.45rem' }}>
              <Terminal size={16} style={{ color: 'var(--emerald)' }} /> Live Execution Feed
            </h3>
            <span style={{ fontSize: '0.72rem', fontFamily: 'var(--font-mono)', color: 'var(--text-muted)' }}>
              {visibleEvents.length} events
            </span>
          </div>

          <div style={{ flex: 1, overflowY: 'auto', display: 'flex', flexDirection: 'column', gap: '0.45rem', paddingRight: '0.25rem' }}>
            {visibleEvents.length === 0 ? (
              <div style={{ color: 'var(--text-muted)', fontSize: '0.82rem', padding: '1.5rem 0.5rem', textAlign: 'center' }}>
                Click a showcase mission above or type your own mission and click <strong>AI Plan + Schedule + Run</strong>.
              </div>
            ) : (
              visibleEvents.map((ev, idx) => {
                const borderColor =
                  ev.type === 'FINISH'
                    ? 'rgba(16, 185, 129, 0.25)'
                    : ev.type === 'TOOL'
                    ? 'rgba(139, 92, 246, 0.35)'
                    : 'rgba(6, 182, 212, 0.25)';
                const bg =
                  ev.type === 'FINISH'
                    ? 'rgba(16, 185, 129, 0.08)'
                    : ev.type === 'TOOL'
                    ? 'rgba(139, 92, 246, 0.1)'
                    : 'rgba(6, 182, 212, 0.08)';
                const accent =
                  ev.type === 'FINISH' ? 'var(--emerald)' : ev.type === 'TOOL' ? '#c4b5fd' : 'var(--cyan)';

                return (
                  <div
                    key={`${ev.time}-${ev.taskId}-${ev.type}-${idx}`}
                    onClick={() => setSelectedTaskId(ev.taskId)}
                    style={{ padding: '0.5rem 0.65rem', borderRadius: '8px', cursor: 'pointer', background: bg, border: `1px solid ${borderColor}`, fontSize: '0.78rem' }}
                  >
                    <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '0.15rem' }}>
                      <span style={{ fontFamily: 'var(--font-mono)', fontWeight: 700, color: accent }}>
                        [{ev.time.toFixed(2)}s] {ev.workerId}
                      </span>
                      <span style={{ fontSize: '0.67rem', color: 'var(--text-muted)' }}>
                        {ev.type === 'TOOL' ? 'TOOL CALL' : ev.type === 'FINISH' ? 'COMPLETED' : 'STARTED'}
                      </span>
                    </div>
                    <div style={{ color: 'var(--text-primary)' }}>
                      <strong>{ev.taskId}</strong>: {ev.name}
                      {ev.detail && <div style={{ color: 'var(--text-secondary)', fontSize: '0.72rem', marginTop: '0.15rem', fontFamily: 'var(--font-mono)' }}>{ev.detail}</div>}
                    </div>
                  </div>
                );
              })
            )}
            <div ref={logEndRef} />
          </div>
        </div>
      </div>
    </div>
  );
}
