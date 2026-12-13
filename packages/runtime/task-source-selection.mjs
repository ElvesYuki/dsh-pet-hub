import {randomUUID} from 'node:crypto';
import {closeSync, constants, fstatSync, openSync, readSync, renameSync, unlinkSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {privatePath} from './paths.mjs';
import {taskActionIds} from '../core/task-motion.mjs';
import {startTaskSource} from './desktop-task-motion.mjs';
import {isPetSessionId} from '../source-pet/session-state.mjs';

const sources = new Set(['off', 'dsh', 'codex', 'pet']);
const aggregateSession = 'task-source-aggregate';
const validChoice = ({source, sessionId, scope = 'single'}) => sources.has(source) &&
  (scope === 'single' ? (source === 'off' ? sessionId === '' : isPetSessionId(sessionId)) :
    scope === 'all' && (source === 'dsh' || source === 'codex') && sessionId === '');
const errorWith = code => Object.assign(Error(code), {code});

const phases = {
  dsh: ['thinking', 'working', 'waiting', 'result', 'success', 'error'],
  codex: ['thinking', 'working', 'result', 'success'],
  pet: ['thinking', 'working', 'result', 'success'],
};
const validList = (list, allowed) => Array.isArray(list) && list.length <= allowed.length &&
  new Set(list).size === list.length && list.every(item => allowed.includes(item));
const isRecord = value => value !== null && typeof value === 'object' && !Array.isArray(value);
const validActions = (value, allowed) => isRecord(value) && Object.entries(value)
  .every(([phase, action]) => allowed.includes(phase) && taskActionIds.includes(action));
const isRevision = value => typeof value === 'string' && /^[0-9a-f-]{36}$/.test(value);

function readPrivate(file) {
  let fd;
  try { fd = openSync(file, constants.O_RDONLY | constants.O_NOFOLLOW | constants.O_NONBLOCK); }
  catch (error) { if (error.code === 'ENOENT') return undefined; throw error; }
  try {
    const stat = fstatSync(fd);
    if (!stat.isFile() || stat.uid !== process.getuid() || stat.nlink !== 1 || (stat.mode & 0o777) !== 0o600 ||
        stat.size < 1 || stat.size > 2048) throw Error('task_source_storage');
    const buffer = Buffer.alloc(2049);
    let bytes = 0;
    while (bytes < buffer.length) {
      const length = readSync(fd, buffer, bytes, buffer.length - bytes, null);
      if (!length) break;
      bytes += length;
    }
    if (bytes !== stat.size) throw Error('task_source_storage');
    return JSON.parse(buffer.toString('utf8', 0, bytes));
  } finally { closeSync(fd); }
}

function replacePrivate(file, value) {
  const temp = file + '.' + value.revision;
  const fd = openSync(temp, 'wx', 0o600);
  try {
    try { writeFileSync(fd, JSON.stringify(value)); } finally { closeSync(fd); }
    renameSync(temp, file);
  } catch (error) { unlinkSync(temp); throw error; }
}

/** A host owns one board and the persisted choice. Endpoint parameters stay outside the UI. */
export function openTaskSelection({directory, defaults, readers, aggregateReaders = {}, aggregateAvailable = () => true, codexHook = false,
  lan, start = startTaskSource}) {
  privatePath(directory, 'directory');
  const file = join(directory, 'task-source.json'), lock = file + '.lock';
  const triggerFile = join(directory, 'task-triggers.json');
  const actionFile = join(directory, 'task-actions.json');
  let mappings = loadActions();
  const instance = randomUUID();
  let selection = load(), preferences = loadTriggers(), motion, generation = 0, closed = false, ready = Promise.resolve();
  let state = null, status = 'off';

  function load() {
    const value = readPrivate(file);
    if (value === undefined) return {...defaults, scope: 'single', revision: 'initial'};
    const single = value?.schema === 1 && Object.keys(value).length === 4 && !Object.hasOwn(value, 'scope');
    const all = value?.schema === 2 && Object.keys(value).length === 5 && value.scope === 'all';
    if ((!single && !all) || !Object.hasOwn(value, 'source') || !Object.hasOwn(value, 'sessionId') ||
        !isRevision(value.revision) || !validChoice(value)) throw Error('task_source_storage');
    return {source: value.source, sessionId: value.sessionId, scope: all ? 'all' : 'single', revision: value.revision};
  }

  function loadTriggers() {
    const value = readPrivate(triggerFile);
    if (value === undefined) return {schema: 1, revision: 'initial', disabled: {}};
    if (value?.schema !== 1 || Object.keys(value).length !== 3 || !isRevision(value.revision) ||
        !value.disabled || typeof value.disabled !== 'object' || Array.isArray(value.disabled) ||
        !Object.entries(value.disabled).every(([key, list]) => Object.hasOwn(phases, key) && validList(list, phases[key])))
      throw Error('task_source_storage');
    return value;
  }

  function loadActions() {
    const value = readPrivate(actionFile);
    if (value === undefined) return {schema: 1, revision: 'initial', sources: {}};
    if (value?.schema !== 1 || Object.keys(value).length !== 3 || !isRevision(value.revision) || !isRecord(value.sources) ||
        !Object.entries(value.sources).every(([source, map]) => Object.hasOwn(phases, source) && validActions(map, phases[source])))
      throw Error('task_source_storage');
    return value;
  }

  function setActions(input) {
    if (!isRecord(input) || Object.keys(input).length !== 4 ||
        !['instance', 'revision', 'actionRevision', 'mapping'].every(key => Object.hasOwn(input, key)))
      throw errorWith('task_source_invalid');
    if (closed || input.instance !== instance || input.revision !== selection.revision ||
        input.actionRevision !== mappings.revision) throw errorWith('task_source_conflict');
    const source = selection.source, visible = visiblePhases();
    if (source === 'off' || !validActions(input.mapping, visible)) throw errorWith('task_source_invalid');
    return underLock(() => {
      if (loadActions().revision !== mappings.revision) throw errorWith('task_source_conflict');
      const previous = mappings.sources[source] ?? {};
      const confirmed = lan?.actionTarget()?.confirmedActions?.() ?? [];
      if (Object.entries(input.mapping).some(([phase, id]) => previous[phase] !== id && !confirmed.includes(id)))
        throw errorWith('task_source_conflict');
      if (visible.every(phase => previous[phase] === input.mapping[phase])) return view();
      const mapping = {...Object.fromEntries(Object.entries(previous).filter(([phase]) => !visible.includes(phase))), ...input.mapping};
      const next = {schema: 1, revision: randomUUID(), sources: {...mappings.sources, [source]: mapping}};
      replacePrivate(actionFile, next);
      mappings = next;
      motion?.setActions(mapping);
      return view();
    });
  }

  function visiblePhases() {
    const {source, scope} = selection;
    return (phases[source] ?? []).filter(phase => !((phase === 'success' || phase === 'error') &&
      source !== 'dsh' && (scope === 'all' || (source === 'codex' && codexHook))));
  }

  function underLock(update) {
    privatePath(directory, 'directory');
    let lease;
    try { lease = openSync(lock, 'wx', 0o600); }
    catch (error) { if (error.code === 'EEXIST') throw errorWith('task_source_conflict'); throw error; }
    try {
      if (load().revision !== selection.revision) throw errorWith('task_source_conflict');
      return update();
    } finally { closeSync(lease); unlinkSync(lock); }
  }

  function setTriggers(input) {
    const available = visiblePhases();
    if (!input || Object.keys(input).length !== 4 ||
        !['instance', 'revision', 'triggerRevision', 'disabled'].every(key => Object.hasOwn(input, key)))
      throw errorWith('task_source_invalid');
    if (closed || input.instance !== instance || input.revision !== selection.revision ||
        input.triggerRevision !== preferences.revision) throw errorWith('task_source_conflict');
    if (selection.source === 'off' || !validList(input.disabled, available)) throw errorWith('task_source_invalid');
    return underLock(() => {
      if (loadTriggers().revision !== preferences.revision) throw errorWith('task_source_conflict');
      const source = selection.source, previous = preferences.disabled[source] ?? [];
      const disabled = phases[source].filter(phase => available.includes(phase) ? input.disabled.includes(phase) : previous.includes(phase));
      if (previous.length === disabled.length && previous.every(phase => disabled.includes(phase))) return view();
      const next = {schema: 1, revision: randomUUID(), disabled: {...preferences.disabled, [source]: disabled}};
      replacePrivate(triggerFile, next);
      preferences = next;
      motion?.setTriggers(disabled);
      return view();
    });
  }

  let previewTarget, previewSequence, previewTicket;
  function readyForPreview(target) {
    return !closed && (status === 'off' || (status === 'ready' && !state)) && target?.canPreview?.();
  }
  function preview(input) {
    if (!isRecord(input) || Object.keys(input).length !== 4 || !taskActionIds.includes(input.action))
      throw errorWith('task_source_invalid');
    const target = lan?.actionTarget();
    if (input.instance !== instance || input.revision !== selection.revision || !previewTicket ||
        input.ticket !== previewTicket || target !== previewTarget || !readyForPreview(target))
      throw errorWith('task_source_conflict');
    previewTicket = undefined;
    if (!target.play(0, input.action, 1500)) throw errorWith('task_source_conflict');
    previewSequence = target.currentPlayback()?.sequence;
    return view();
  }

  function view() {
    const playback = motion?.playback?.();
    const availablePhases = visiblePhases();
    const triggers = {revision: preferences.revision, available: availablePhases,
      disabled: availablePhases.filter(phase => preferences.disabled[selection.source]?.includes(phase))};
    const actions = {revision: mappings.revision, confirmed: lan?.actionTarget()?.confirmedActions?.() ?? [],
      mapping: Object.fromEntries(Object.entries(mappings.sources[selection.source] ?? {}).filter(([phase]) => availablePhases.includes(phase)))};
    const target = lan?.actionTarget();
    if (previewTarget !== target) {
      previewTarget = target;
      previewSequence = previewTicket = undefined;
    }
    const manual = previewSequence === undefined ? null : target?.currentPlayback?.();
    if (readyForPreview(target)) previewTicket ??= randomUUID();
    else previewTicket = undefined;
    const hint = target?.canPreview ? {preview: {
      ticket: previewTicket ?? null,
      receipt: manual && manual.sequence === previewSequence ? {phase:manual.phase, action:manual.action,
        ...(manual.firstFrameMs === undefined ? {} : {firstFrameMs:manual.firstFrameMs})} : null,
    }} : {};
    return {instance, ...selection, ...hint, status, state, triggers, actions, ...(playback ? {playback} : {}), available: ['off', ...Object.keys(readers)],
      aggregateSources: Object.keys(aggregateReaders).filter(aggregateAvailable)};
  }

  function switchReader() {
    previewTicket = previewSequence = undefined;
    const round = ++generation;
    const {source, sessionId, scope} = selection;
    const id = scope === 'all' ? aggregateSession : sessionId;
    const previous = motion?.close();
    motion = undefined;
    state = null;
    status = source === 'off' ? 'off' : 'pending';
    ready = Promise.allSettled([ready, previous]).then(() => {
      if (closed || round !== generation || source === 'off') return;
      try {
        const reader = (scope === 'all' ? aggregateReaders : readers)[source]?.(id);
        if (!reader) throw Error('task_source_not_configured');
        motion = start(reader, id, {lan, extended: source === 'dsh', actions: mappings.sources[source] ?? {}, disabled: preferences.disabled[source] ?? [], onSample(sample) {
          if (closed || round !== generation) return;
          status = sample ? 'ready' : 'unavailable';
          state = sample?.sessionId === id ? sample.state : null;
        }});
        void motion.done.catch(() => {
          if (!closed && round === generation) { status = 'unavailable'; state = null; }
        });
      } catch { status = 'unavailable'; }
    });
  }

  function select(input) {
    const fields = ['instance', 'revision', 'source', 'sessionId'];
    if (input && Object.hasOwn(input, 'scope')) fields.push('scope');
    if (!input || Object.keys(input).length !== fields.length || !fields.every(key => Object.hasOwn(input, key)) ||
        !validChoice(input) || (input.source !== 'off' &&
          (input.scope === 'all' ? !Object.hasOwn(aggregateReaders, input.source) || !aggregateAvailable(input.source) :
            !Object.hasOwn(readers, input.source))))
      throw errorWith('task_source_invalid');
    if (closed || input.instance !== instance || input.revision !== selection.revision) throw errorWith('task_source_conflict');
    const {source, sessionId, scope = 'single'} = input;
    if (selection.source === source && selection.sessionId === sessionId && selection.scope === scope) return view();

    return underLock(() => {
      const next = {source, sessionId, scope, revision: randomUUID()};
      const saved = {schema: scope === 'all' ? 2 : 1, source, sessionId, revision: next.revision};
      if (scope === 'all') saved.scope = scope;
      replacePrivate(file, saved);
      selection = next;
      switchReader();
      return view();
    });
  }

  switchReader();
  let closing;
  return {view, preview, select, setTriggers, setActions, close() {
    if (!closing) {
      closed = true;
      closing = Promise.allSettled([ready, motion?.close()]);
    }
    return closing;
  }};
}
