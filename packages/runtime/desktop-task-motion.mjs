import {setTimeout as delay} from 'node:timers/promises';
import {createTaskMotion} from '../core/task-motion.mjs';
import {isPetSessionId} from '../source-pet/session-state.mjs';
import {openPetTaskSource} from './local-task-sources.mjs';

/** One abortable reader. Pin the current authenticated connection across each HTTP read. */
export function startDesktopTaskMotion({source, sessionId}, {lan, wait = delay} = {}) {
  return startTaskSource(openPetTaskSource(source), sessionId, {lan, wait});
}

/** Poll one local reader and optionally project it into the current device connection. */
export function startTaskSource(reader, sessionId, {lan, wait = delay, extended = false, disabled = [], actions = {}, onSample = () => {}} = {}) {
  if (!isPetSessionId(sessionId)) throw new Error('device_task_motion_session');
  const lifetime = new AbortController();
  const signal = lifetime.signal;
  const observe = createTaskMotion(sessionId, {extended, disabled});
  let latest, readMuted, reading = false;
  function setTriggers(next) {
    if (reading) {
      // A sample already in flight can disable more phases, but cannot replay a newly enabled one.
      readMuted ??= new Set(disabled);
      for (const phase of next) readMuted.add(phase);
    }
    disabled = next;
    observe.setTriggers(readMuted ?? disabled);
  }
  function playback() {
    if (!latest || signal.aborted) return null;
    const current = latest.target === lan?.actionTarget() && latest.target.currentPlayback();
    if (current?.sequence === latest.sequence) {
      const {action, phase, firstFrameMs} = current;
      return {action, phase, ...(firstFrameMs !== undefined ? {firstFrameMs} : {})};
    }
    latest = undefined;
    return null;
  }
  const done = (async () => {
    while (!signal.aborted) {
      const target = lan?.actionTarget();
      if (latest && latest.target !== target) latest = undefined;
      const readActions = actions;
      reading = true;
      let sample;
      try { sample = await reader.read({signal: AbortSignal.any([signal, AbortSignal.timeout(2000)])}); }
      catch { /* A failed observation invalidates the current transition history. */ }
      if (signal.aborted) break;
      onSample(sample);
      const current = target === lan?.actionTarget() ? target : undefined;
      const confirmed = current?.confirmedActions?.() ?? [];
      const eligible = Object.fromEntries(Object.entries(readActions).filter(([phase, id]) =>
        actions[phase] === id && confirmed.includes(id)));
      const action = observe(sample, current, eligible);
      if (action !== undefined) {
        const sent = target.play(0, action, 1500);
        const request = sent && target.currentPlayback?.();
        latest = request ? {target, sequence: request.sequence} : undefined;
      }
      reading = false;
      if (readMuted) {
        readMuted = undefined;
        observe.setTriggers(disabled);
      }
      try { await wait(1000, undefined, {signal, ref: false}); }
      catch (error) { if (!signal.aborted) throw error; }
    }
  })().finally(() => reader.close?.());
  return Object.freeze({done, playback, setTriggers, setActions(next) {
    if (actions.result !== next.result) observe.cancelPendingResult();
    actions = next;
  }, close() { lifetime.abort(); return done; }});
}
