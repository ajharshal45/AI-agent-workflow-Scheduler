/**
 * llmRunner.js - Autonomous Multi-Agent Planner & ReAct Execution Engine
 * Supports Google Gemini API, Local Ollama (no key), and OpenAI.
 */

import { AGENT_TOOL_DESCRIPTIONS, executeAgentTool } from './agentTools';

export const MODEL_PROVIDERS = {
  gemini: {
    label: 'Google Gemini API',
    defaultModel: 'gemini-2.5-flash',
    models: ['gemini-2.5-flash', 'gemini-2.5-pro', 'gemini-2.0-flash'],
    requiresKey: true,
  },
  ollama: {
    label: 'Local Ollama (No Key)',
    defaultModel: 'llama3.2',
    models: ['llama3.2', 'qwen2.5', 'mistral', 'gemma2'],
    requiresKey: false,
  },
  openai: {
    label: 'OpenAI / Compatible',
    defaultModel: 'gpt-4o-mini',
    models: ['gpt-4o-mini', 'gpt-4o', 'gpt-4.1-mini'],
    requiresKey: true,
  },
};

export const ENV_CONFIG = {
  geminiKey: (import.meta.env.VITE_GEMINI_API_KEY || '').trim(),
  openaiKey: (import.meta.env.VITE_OPENAI_API_KEY || '').trim(),
  ollamaUrl: (import.meta.env.VITE_OLLAMA_URL || 'http://localhost:11434').trim(),
  defaultProvider: MODEL_PROVIDERS[import.meta.env.VITE_DEFAULT_PROVIDER]
    ? import.meta.env.VITE_DEFAULT_PROVIDER
    : 'gemini',
  defaultModel: (import.meta.env.VITE_DEFAULT_MODEL || '').trim(),
};

export function getEnvKeyForProvider(provider) {
  if (provider === 'gemini') return ENV_CONFIG.geminiKey;
  if (provider === 'openai') return ENV_CONFIG.openaiKey;
  return '';
}

/**
 * Low-level unified chat completion across Gemini, Ollama, and OpenAI.
 */
async function callModelRaw({
  provider,
  model,
  apiKey,
  ollamaUrl = 'http://localhost:11434',
  systemPrompt,
  messages,
  maxTokens = 700,
  signal,
}) {
  const chosenModel = model || MODEL_PROVIDERS[provider]?.defaultModel || 'gemini-2.5-flash';

  if (provider === 'gemini') {
    if (!apiKey?.trim()) {
      throw new Error('Gemini API key is required. Add GEMINI_API_KEY in DAA-CP/.env or enter it above.');
    }
    const url = `https://generativelanguage.googleapis.com/v1beta/models/${encodeURIComponent(
      chosenModel
    )}:generateContent?key=${encodeURIComponent(apiKey.trim())}`;

    const contents = messages.map((m) => ({
      role: m.role === 'assistant' ? 'model' : 'user',
      parts: [{ text: m.content }],
    }));

    const body = {
      contents,
      generationConfig: { temperature: 0.35, maxOutputTokens: maxTokens },
    };
    if (systemPrompt) {
      body.systemInstruction = { parts: [{ text: systemPrompt }] };
    }

    const res = await fetch(url, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      signal,
      body: JSON.stringify(body),
    });

    const data = await res.json();
    if (!res.ok) {
      throw new Error(data?.error?.message || `Gemini HTTP ${res.status}`);
    }
    const text =
      data?.candidates?.[0]?.content?.parts?.map((p) => p.text).join('\n').trim() || '';
    return { text, modelUsed: chosenModel };
  }

  if (provider === 'openai') {
    if (!apiKey?.trim()) {
      throw new Error('OpenAI API key is required.');
    }
    const fullMsgs = systemPrompt
      ? [{ role: 'system', content: systemPrompt }, ...messages]
      : messages;
    const res = await fetch('https://api.openai.com/v1/chat/completions', {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
        Authorization: `Bearer ${apiKey.trim()}`,
      },
      signal,
      body: JSON.stringify({
        model: chosenModel,
        messages: fullMsgs,
        temperature: 0.35,
        max_tokens: maxTokens,
      }),
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data?.error?.message || `OpenAI HTTP ${res.status}`);
    }
    return {
      text: data?.choices?.[0]?.message?.content?.trim() || '',
      modelUsed: chosenModel,
    };
  }

  if (provider === 'ollama') {
    const cleanBase = (ollamaUrl || 'http://localhost:11434').replace(/\/+$/, '');
    const fullMsgs = systemPrompt
      ? [{ role: 'system', content: systemPrompt }, ...messages]
      : messages;
    const res = await fetch(`${cleanBase}/api/chat`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      signal,
      body: JSON.stringify({
        model: chosenModel,
        messages: fullMsgs,
        stream: false,
      }),
    });
    const data = await res.json();
    if (!res.ok) {
      throw new Error(data?.error || `Ollama HTTP ${res.status}`);
    }
    return {
      text: data?.message?.content?.trim() || '',
      modelUsed: chosenModel,
    };
  }

  throw new Error(`Unsupported provider: ${provider}`);
}

/**
 * Extracts a JSON object or array safely from an LLM response (even if wrapped in markdown fences).
 */
function extractJson(rawText) {
  const cleaned = String(rawText || '').trim();
  // Try fenced block first
  const fenceMatch = cleaned.match(/```(?:json)?\s*([\s\S]*?)```/i);
  const candidate = fenceMatch ? fenceMatch[1].trim() : cleaned;

  try {
    return JSON.parse(candidate);
  } catch {
    // Fallback: slice outermost { ... }
    const start = candidate.indexOf('{');
    const end = candidate.lastIndexOf('}');
    if (start !== -1 && end > start) {
      try {
        return JSON.parse(candidate.slice(start, end + 1));
      } catch {
        return null;
      }
    }
    return null;
  }
}

/**
 * Maps a task's type/name to a concrete Agent Role and its allowed tools.
 */
export function resolveAgentProfile(task) {
  const type = (task?.task_type || '').toLowerCase();
  const name = (task?.name || '').toLowerCase();

  if (type.includes('research') || type.includes('retrieval') || name.includes('wiki') || name.includes('search') || name.includes('gather') || name.includes('fetch')) {
    return {
      roleName: 'Researcher Agent',
      badge: 'RESEARCHER',
      tools: ['wiki_search', 'tech_search'],
      instruction:
        'You are a Live Research Agent. Always use wiki_search or tech_search first to gather real facts, URLs, and paper/article citations before writing your final answer.',
    };
  }

  if (
    type.includes('coder') ||
    type.includes('code') ||
    type.includes('analyst') ||
    type.includes('analysis') ||
    type.includes('math') ||
    type.includes('validation') ||
    name.includes('code') ||
    name.includes('benchmark') ||
    name.includes('calculat') ||
    name.includes('analy') ||
    name.includes('verify')
  ) {
    return {
      roleName: 'Coder & Analyst Agent',
      badge: 'CODER / ANALYST',
      tools: ['run_js', 'wiki_search'],
      instruction:
        'You are a Quantitative Coder & Analyst Agent. Use run_js to execute real JavaScript calculations, benchmarks, or data verification in the sandbox before giving your final answer.',
    };
  }

  if (type.includes('critic') || type.includes('review') || name.includes('review') || name.includes('audit') || name.includes('critic')) {
    return {
      roleName: 'Critic & Verifier Agent',
      badge: 'CRITIC',
      tools: ['run_js', 'wiki_search'],
      instruction:
        'You are a Critic & Verification Agent. Cross-check upstream findings, verify any numbers or claims using tools if needed, highlight any gaps, and deliver a verified final summary.',
    };
  }

  return {
    roleName: 'Synthesizer Agent',
    badge: 'SYNTHESIZER',
    tools: ['wiki_search', 'run_js'],
    instruction:
      'You are a Synthesizer & Writer Agent. Combine upstream tool findings and calculations into a clear, accurate deliverable. Use tools if any extra fact or calculation is missing.',
  };
}

/**
 * AI Planner Agent: Decomposes any user goal into a valid, acyclic multi-agent DAG workflow
 * ready to be validated and scheduled by the C++17 engine.
 */
export async function planWorkflowWithAI({
  provider,
  model,
  apiKey,
  ollamaUrl,
  goal,
  numWorkers = 3,
  kLlmSlots = 2,
  signal,
}) {
  const cleanGoal = (goal || '').trim() || 'Compare Merge Sort and Quick Sort empirically with live theory and benchmark code';

  const systemPrompt = [
    'You are an AI Workflow Planner for a parallel multi-agent DAG scheduler (P | prec | Cmax).',
    'Decompose the user mission into 5 to 6 parallelizable tasks across at least 3 distinct specialist roles:',
    '- "researcher" (uses live Wikipedia & OpenAlex/HN search)',
    '- "coder" (writes & runs real JavaScript benchmarks/calculations in a sandbox)',
    '- "writer" (synthesizes findings)',
    '- "critic" (verifies & audits final output)',
    'Output ONLY strict JSON matching this schema:',
    '{',
    '  "name": "Short Mission Title",',
    '  "tasks": [',
    '    { "task_id": "T1", "name": "Short task title", "duration": 4, "dependencies": [], "task_type": "researcher" }',
    '  ]',
    '}',
    'Rules:',
    '1. task_id MUST be T1, T2, ..., Tn in topological order.',
    '2. dependencies MUST only reference earlier task_ids (e.g. T3 may depend on ["T1","T2"], ensuring a valid DAG with parallel branches!).',
    '3. Include at least two root or parallel branches so multiple workers (W1, W2, W3) actually run concurrently.',
    '4. duration must be an integer between 2 and 8 (estimated seconds).',
  ].join('\n');

  const { text, modelUsed } = await callModelRaw({
    provider,
    model,
    apiKey,
    ollamaUrl,
    systemPrompt,
    messages: [{ role: 'user', content: `Mission: ${cleanGoal}` }],
    maxTokens: 700,
    signal,
  });

  const parsed = extractJson(text);
  const rawTasks = Array.isArray(parsed?.tasks) ? parsed.tasks : [];

  if (rawTasks.length < 3) {
    throw new Error('Planner could not generate a valid multi-task DAG. Try rephrasing or use a preset.');
  }

  // Sanitize into a guaranteed valid acyclic DAG for C++17
  const seenIds = new Set();
  const sanitizedTasks = rawTasks.slice(0, 8).map((t, idx) => {
    const id = `T${idx + 1}`;
    const validDeps = Array.isArray(t.dependencies)
      ? t.dependencies.filter((d) => typeof d === 'string' && seenIds.has(d))
      : [];
    seenIds.add(id);

    const allowedTypes = ['researcher', 'coder', 'analyst', 'writer', 'critic'];
    const rawType = String(t.task_type || '').toLowerCase();
    const taskType = allowedTypes.includes(rawType) ? rawType : idx === 0 ? 'researcher' : idx === rawTasks.length - 1 ? 'critic' : 'coder';

    return {
      task_id: id,
      name: String(t.name || `Stage ${id}`).slice(0, 60),
      duration: Math.max(2, Math.min(10, Math.round(Number(t.duration) || 4))),
      dependencies: validDeps,
      task_type: taskType,
      uses_llm: true,
    };
  });

  return {
    plannerModel: modelUsed,
    workflow: {
      workflow_id: `ai_planned_${Date.now().toString().slice(-4)}`,
      name: String(parsed?.name || `AI Mission: ${cleanGoal.slice(0, 40)}`),
      number_of_workers: Math.max(3, numWorkers),
      k_llm_slots: kLlmSlots,
      tasks: sanitizedTasks,
    },
  };
}

/**
 * Executes a single DAG task using a real multi-step ReAct loop:
 * Thought -> Real Tool Call -> Real Observation -> ... -> Final Answer
 */
export async function runReActAgent({
  provider,
  model,
  apiKey,
  ollamaUrl,
  missionGoal,
  task,
  workerId,
  predecessorOutputs,
  maxSteps = 3,
  onStep,
  signal,
}) {
  const t0 = performance.now();
  const profile = resolveAgentProfile(task);

  const upstreamEntries = Object.entries(predecessorOutputs || {});
  const upstreamBlock =
    upstreamEntries.length > 0
      ? upstreamEntries.map(([depId, text]) => `### Upstream Output from ${depId}:\n${text}`).join('\n\n')
      : 'None (root task).';

  const toolMenu = profile.tools
    .map((name) => `- "${name}": ${AGENT_TOOL_DESCRIPTIONS[name]}`)
    .join('\n');

  const systemPrompt = [
    profile.instruction,
    `You are operating as Worker ${workerId} on task ${task.task_id} ("${task.name}").`,
    `Available tools:\n${toolMenu}`,
    '',
    'Respond ONLY with a valid JSON object on every turn:',
    'To call a tool:',
    '{ "thought": "why I need this tool", "action": "<tool_name>", "action_input": "<query or valid JS code>" }',
    'To finish and hand off your output to downstream agents:',
    '{ "thought": "what I observed and verified", "action": "final", "final_answer": "concise structured markdown/bullets with real facts/numbers" }',
    'Rules: For run_js, ALWAYS use console.log(...) or return a value. Keep final_answer grounded in real observations.',
  ].join('\n');

  const messages = [
    {
      role: 'user',
      content: [
        `Overall Mission: ${missionGoal}`,
        `Assigned Task: ${task.task_id} - ${task.name} (Role: ${profile.roleName})`,
        '',
        upstreamBlock,
        '',
        `Begin Step 1/${maxSteps}. Decide whether to call a tool first or produce final output.`,
      ].join('\n'),
    },
  ];

  const trace = [];
  let modelUsed = model || MODEL_PROVIDERS[provider]?.defaultModel || 'gemini-2.5-flash';
  let finalAnswer = '';

  for (let step = 1; step <= maxSteps; step++) {
    if (signal?.aborted) throw new DOMException('Aborted', 'AbortError');

    const forceFinal = step === maxSteps;
    if (forceFinal && trace.length > 0) {
      messages.push({
        role: 'user',
        content: 'This is your final step. Output JSON with "action": "final" and synthesize your "final_answer" using the tool observations above.',
      });
    }

    const res = await callModelRaw({
      provider,
      model,
      apiKey,
      ollamaUrl,
      systemPrompt,
      messages,
      maxTokens: 750,
      signal,
    });
    modelUsed = res.modelUsed;

    const parsed = extractJson(res.text);

    // Fallback if model returned plain text instead of JSON
    if (!parsed || !parsed.action) {
      const entry = {
        step,
        thought: 'Direct model synthesis',
        action: 'final',
        actionInput: '',
        observation: '',
      };
      trace.push(entry);
      onStep?.(entry, [...trace]);
      finalAnswer = res.text || '(No output returned)';
      break;
    }

    const action = String(parsed.action).trim();
    const thought = String(parsed.thought || '').trim();

    if (action === 'final' || forceFinal) {
      finalAnswer = String(parsed.final_answer || parsed.answer || res.text).trim();
      const entry = { step, thought, action: 'final', actionInput: '', observation: '' };
      trace.push(entry);
      onStep?.(entry, [...trace]);
      break;
    }

    // Execute real tool!
    const actionInput =
      typeof parsed.action_input === 'string'
        ? parsed.action_input
        : JSON.stringify(parsed.action_input || '');

    const pendingEntry = {
      step,
      thought,
      action,
      actionInput,
      observation: 'Executing real tool...',
    };
    onStep?.(pendingEntry, [...trace, pendingEntry]);

    const observation = await executeAgentTool(action, actionInput, signal);

    const completedEntry = {
      step,
      thought,
      action,
      actionInput,
      observation,
    };
    trace.push(completedEntry);
    onStep?.(completedEntry, [...trace]);

    messages.push({ role: 'assistant', content: res.text });
    messages.push({
      role: 'user',
      content: `Tool "${action}" Observation:\n${observation.slice(0, 2800)}\n\nContinue to Step ${step + 1}/${maxSteps}.`,
    });
  }

  return {
    roleName: profile.roleName,
    roleBadge: profile.badge,
    finalAnswer: finalAnswer || trace[trace.length - 1]?.observation || 'Task completed.',
    trace,
    elapsedSec: (performance.now() - t0) / 1000,
    modelUsed,
  };
}
