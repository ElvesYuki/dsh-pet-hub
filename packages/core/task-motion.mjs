export const taskActionIds = Object.freeze([1, 2, 3, 41, 42, 43]);
const activeActions = new Map([['thinking', 1], ['working', 2], ['result', 2]]);
const aggregatePriority = new Map([['working', 4], ['waiting', 3], ['thinking', 2], ['result', 1]]);

/** Project conversation phases as one task scope. Batch outcomes require an explicit drain of the source. */
export function createTaskStateAggregate(sessionId, {terminalBatches = false, now = () => performance.now()} = {}) {
  let state = null, counter = 0, sequence = 0, batch, ended, visibleBatch;
  function sample(states, drained = false) {
    let next = null, rank = 0, outcome;
    for (const phase of states) {
      const priority = aggregatePriority.get(phase);
      if (priority > rank) { next = phase; rank = priority; }
      if (phase === 'error' || (phase === 'success' && !outcome)) outcome = phase;
    }
    let batchId;
    if (terminalBatches) {
      if (rank && !batch) {
        batch = {id: ++sequence};
        ended = undefined;
      }
      if (batch && outcome && (outcome === 'error' || !batch.outcome)) batch.outcome = outcome;
      if (batch && !rank && drained) {
        ended = batch.outcome && {...batch, at: now()};
        batch = undefined;
      }
      if (ended && now() - ended.at >= 5000) ended = undefined;
      next ??= ended?.outcome ?? null;
      batchId = (batch ?? ended)?.id;
    }
    if (next !== state || batchId !== visibleBatch) { state = next; visibleBatch = batchId; counter++; }
    return {sessionId, state, counter, ...(batchId === undefined ? {} : {batchId})};
  }
  sample.reset = () => { batch = undefined; ended = undefined; };
  return sample;
}

/** Derive motion only from observed transitions on a single connection and task scope. */
export function createTaskMotion(sessionId, {extended = false, now = () => performance.now(), disabled = []} = {}) {
  let muted = new Set(disabled), mutedAtEntry = false;
  let previous, connection, activeTask = false, resultSince, terminalTurn, batchTarget;
  let baselineAction;
  const actionFor = (state, actions) => {
    if (extended && state === 'waiting') return actions.waiting ?? 41;
    const base = activeActions.get(state);
    if (base === undefined || (extended && state === 'result')) return base;
    return actions[state] ?? base;
  };

  function sustainedResult(actions) {
    if (resultSince === undefined || now() - resultSince < 1000) return;
    resultSince = undefined;
    return actions.result === 2 ? undefined : actions.result ?? 43;
  }

  function observe(sample, target, actions = {}) {
    const priorAction = baselineAction;
    const priorPhaseWasMuted = mutedAtEntry;
    const baseline = previous;
    if (!baseline || !sample || sample.sessionId !== baseline.sessionId ||
        sample.turnId !== baseline.turnId || sample.state !== baseline.state || target !== connection)
      mutedAtEntry = muted.has(sample?.state);
    const action = actionFor(sample?.state, actions);
    if (!previous || sample?.state !== previous.state || sample?.turnId !== previous.turnId ||
        sample?.sessionId !== previous.sessionId || target !== connection) baselineAction = action;
    previous = sample;
    const continuous = target && target === connection;
    connection = target;
    if (!continuous || !sample || !baseline || sample.counter < baseline.counter) {
      activeTask = false;
      resultSince = undefined;
      batchTarget = undefined;
      return;
    }
    if (sample.counter === baseline.counter) {
      if (sample.sessionId !== baseline.sessionId || sample.state !== baseline.state ||
          sample.turnId !== baseline.turnId || sample.batchId !== baseline.batchId) {
        activeTask = false;
        previous = undefined;
        resultSince = undefined;
        batchTarget = undefined;
        return;
      }
      return sustainedResult(actions);
    }
    if (sample.batchId !== baseline.batchId) {
      batchTarget = sample.batchId !== undefined && aggregatePriority.has(sample.state) &&
        baseline.sessionId === sessionId && sample.sessionId === sessionId ? target : undefined;
    }
    if (sample.sessionId !== sessionId || sample.state === null) {
      activeTask = false;
      resultSince = undefined;
      if (sample.sessionId !== sessionId) batchTarget = undefined;
      return;
    }
    const sameTurn = sample.turnId === baseline.turnId;
    const sameScope = sameTurn && baseline.sessionId === sessionId;
    if (!sameTurn) activeTask = false;
    if (!sameScope || sample.state !== 'result') resultSince = undefined;
    if (extended && !mutedAtEntry && sample.state === 'result' && (!sameScope || baseline.state !== 'result')) resultSince = now();
    if (sample.state === 'success' || sample.state === 'error') {
      const terminal = sample.batchId ?? sample.turnId;
      const eligible = sample.batchId !== undefined ? batchTarget === target && sample.batchId === baseline.batchId :
        activeTask && sameScope && (extended || sample.state === 'success');
      activeTask = false;
      if (!eligible || (extended && terminal !== undefined && terminal === terminalTurn)) return;
      terminalTurn = terminal;
      return mutedAtEntry ? undefined : actions[sample.state] ?? (sample.state === 'success' ? 3 : 42);
    }
    if (action !== undefined) {
      if (!sameScope || (baseline.state !== sample.state && (action !== priorAction || priorPhaseWasMuted))) {
        activeTask = true;
        if (!mutedAtEntry) return action;
      }
    }
    return sustainedResult(actions);
  }
  observe.cancelPendingResult = () => { resultSince = undefined; };
  observe.setTriggers = disabled => {
    muted = new Set(disabled);
    if (muted.has('result')) resultSince = undefined;
  };
  return observe;
}
