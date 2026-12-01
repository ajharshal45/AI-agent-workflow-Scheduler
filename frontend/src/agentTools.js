/**
 * agentTools.js - Real External & Sandboxed Tools for Autonomous Agents
 *
 * Tools available to scheduled agents:
 * 1. wiki_search: Real live Wikipedia API search + summary extraction (CORS-enabled)
 * 2. tech_search: Real live OpenAlex research papers + HackerNews search (CORS-enabled)
 * 3. run_js: Real isolated Web Worker JavaScript execution sandbox with stdout capture
 */

export const AGENT_TOOL_DESCRIPTIONS = {
  wiki_search: 'Searches Wikipedia live and returns real article titles, URLs, and summaries. Input: short search query string.',
  tech_search: 'Searches OpenAlex academic papers & HackerNews discussions live. Input: short technical query string.',
  run_js: 'Executes real JavaScript code in an isolated sandbox and returns console.log output + return value. Input: valid JS code.',
};

/**
 * Tool 1: Live Wikipedia Search & Summary Fetch
 */
export async function wikiSearch(query, signal) {
  const q = String(query || '').trim();
  if (!q) return 'Error: Empty search query.';

  const searchUrl = `https://en.wikipedia.org/w/api.php?action=query&list=search&srsearch=${encodeURIComponent(
    q
  )}&srlimit=3&format=json&origin=*`;

  const res = await fetch(searchUrl, { signal });
  if (!res.ok) throw new Error(`Wikipedia search HTTP ${res.status}`);
  const data = await res.json();
  const hits = data?.query?.search || [];

  if (hits.length === 0) {
    return `No Wikipedia articles found for "${q}".`;
  }

  // Fetch clean REST summary for top 2 hits
  const summaries = await Promise.all(
    hits.slice(0, 2).map(async (hit) => {
      try {
        const title = hit.title;
        const sumUrl = `https://en.wikipedia.org/api/rest_v1/page/summary/${encodeURIComponent(title)}`;
        const sumRes = await fetch(sumUrl, { signal });
        if (!sumRes.ok) {
          return `Title: ${title}\nSnippet: ${hit.snippet.replace(/<[^>]+>/g, '')}`;
        }
        const sumData = await sumRes.json();
        return [
          `Title: ${sumData.title}`,
          `URL: ${sumData.content_urls?.desktop?.page || `https://en.wikipedia.org/wiki/${encodeURIComponent(title)}`}`,
          `Extract: ${sumData.extract || hit.snippet.replace(/<[^>]+>/g, '')}`,
        ].join('\n');
      } catch {
        return `Title: ${hit.title}\nSnippet: ${hit.snippet.replace(/<[^>]+>/g, '')}`;
      }
    })
  );

  return summaries.join('\n\n---\n\n');
}

/**
 * Tool 2: Live Technical & Research Search (OpenAlex + HackerNews Algolia)
 */
export async function techSearch(query, signal) {
  const q = String(query || '').trim();
  if (!q) return 'Error: Empty search query.';

  const [alexResult, hnResult] = await Promise.allSettled([
    fetch(`https://api.openalex.org/works?search=${encodeURIComponent(q)}&per-page=3`, { signal }).then((r) =>
      r.ok ? r.json() : Promise.reject(new Error(`OpenAlex ${r.status}`))
    ),
    fetch(`https://hn.algolia.com/api/v1/search?query=${encodeURIComponent(q)}&hitsPerPage=3`, { signal }).then((r) =>
      r.ok ? r.json() : Promise.reject(new Error(`HN ${r.status}`))
    ),
  ]);

  const sections = [];

  if (alexResult.status === 'fulfilled') {
    const works = alexResult.value?.results || [];
    if (works.length > 0) {
      sections.push(
        'ACADEMIC PAPERS (OpenAlex):\n' +
          works
            .map(
              (w, i) =>
                `${i + 1}. "${w.title}" (${w.publication_year || 'N/A'}, cited_by: ${w.cited_by_count ?? 0}) - ${
                  w.doi || w.id
                }`
            )
            .join('\n')
      );
    }
  }

  if (hnResult.status === 'fulfilled') {
    const hits = hnResult.value?.hits || [];
    if (hits.length > 0) {
      sections.push(
        'TECH DISCUSSIONS (HackerNews):\n' +
          hits
            .map(
              (h, i) =>
                `${i + 1}. ${h.title || h.story_title || 'Untitled'} (${h.points ?? 0} pts) - ${
                  h.url || `https://news.ycombinator.com/item?id=${h.objectID}`
                }`
            )
            .join('\n')
      );
    }
  }

  return sections.length > 0 ? sections.join('\n\n') : `No live paper or discussion hits found for "${q}".`;
}

/**
 * Tool 3: Sandboxed JavaScript Execution inside an isolated Web Worker
 * Has zero access to DOM, window, sessionStorage, or .env keys.
 */
export async function runSandboxedJS(code, timeoutMs = 2500) {
  const source = String(code || '').trim();
  if (!source) return 'Error: Empty code block.';

  const workerScript = `
    self.onmessage = function(e) {
      const logs = [];
      const fakeConsole = {
        log: (...args) => logs.push(args.map(a => typeof a === 'object' ? JSON.stringify(a) : String(a)).join(' ')),
        warn: (...args) => logs.push('[warn] ' + args.map(String).join(' ')),
        error: (...args) => logs.push('[error] ' + args.map(String).join(' '))
      };
      try {
        const fn = new Function('console', 'Math', 'JSON', '"use strict";\\n' + e.data);
        const result = fn(fakeConsole, Math, JSON);
        self.postMessage({ ok: true, logs, result: result === undefined ? null : result });
      } catch (err) {
        self.postMessage({ ok: false, logs, error: err && err.message ? err.message : String(err) });
      }
    };
  `;

  const blob = new Blob([workerScript], { type: 'application/javascript' });
  const blobUrl = URL.createObjectURL(blob);

  return new Promise((resolve) => {
    const worker = new Worker(blobUrl);
    const timer = setTimeout(() => {
      worker.terminate();
      URL.revokeObjectURL(blobUrl);
      resolve('Execution Error: Code timed out after 2500ms.');
    }, timeoutMs);

    worker.onmessage = (e) => {
      clearTimeout(timer);
      worker.terminate();
      URL.revokeObjectURL(blobUrl);
      const { ok, logs, result, error } = e.data || {};
      const outParts = [];
      if (logs && logs.length > 0) outParts.push(`STDOUT:\n${logs.join('\n')}`);
      if (ok) {
        if (result !== null && result !== undefined) {
          outParts.push(`RETURN VALUE: ${typeof result === 'object' ? JSON.stringify(result, null, 2) : String(result)}`);
        }
        resolve(outParts.length > 0 ? outParts.join('\n\n') : 'Executed cleanly with no output.');
      } else {
        outParts.push(`RUNTIME ERROR: ${error}`);
        resolve(outParts.join('\n\n'));
      }
    };

    worker.onerror = (err) => {
      clearTimeout(timer);
      worker.terminate();
      URL.revokeObjectURL(blobUrl);
      resolve(`Worker Error: ${err.message || 'Execution failed'}`);
    };

    worker.postMessage(source);
  });
}

/**
 * Dispatches a named tool with graceful error handling.
 */
export async function executeAgentTool(toolName, toolInput, signal) {
  try {
    if (toolName === 'wiki_search') return await wikiSearch(toolInput, signal);
    if (toolName === 'tech_search') return await techSearch(toolInput, signal);
    if (toolName === 'run_js') return await runSandboxedJS(toolInput);
    return `Unknown tool "${toolName}". Available tools: wiki_search, tech_search, run_js.`;
  } catch (err) {
    if (err.name === 'AbortError') throw err;
    return `Tool "${toolName}" failed: ${err.message}`;
  }
}
