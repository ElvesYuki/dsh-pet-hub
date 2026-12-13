import assert from 'node:assert/strict';
import test from 'node:test';
import {startTaskSource} from '../packages/runtime/desktop-task-motion.mjs';
import {createTaskMotion, createTaskStateAggregate} from '../packages/core/task-motion.mjs';
import {parsePetState} from '../packages/source-pet/schema.mjs';
import {parsePetSessionState} from '../packages/source-pet/session-state.mjs';
import {createVpc1Owner} from '../packages/core/playback-owner.mjs';
import {decodeVpc1, VPC1_KIND as kind} from '../packages/core/playback-wire.mjs';

test('task source projects only the selected DSH session and preserves the old reader shape', () => {
  const leaf = {counter: 2, data: {state: 'thinking', task: 'private detail', sessionId: 'target'}};
  const payload = {sections: {workStatus: leaf}};
  assert.deepEqual(parsePetSessionState(payload), {counter: 2, state: 'thinking', sessionId: 'target'});
  assert.deepEqual(parsePetState(payload), {counter: 2, state: 'thinking'});
  for (const sessionId of [null, 'unknown', undefined, ' '.repeat(300)]) {
    leaf.data.sessionId = sessionId;
    assert.equal(parsePetSessionState(payload).sessionId, null);
  }
  leaf.data = null;
  assert.equal(parsePetSessionState(payload).state, null);
});

test('one scoped task maps semantic edges and one completion, with no source or connection replay', () => {
  const observe = createTaskMotion('target');
  const a = {}, b = {};
  const rows = [
    [1, 'success', 'target', a], // Startup terminal has no observed activity.
    [2, 'working', 'foreign', a],
    [3, 'working', null, a],
    [4, 'thinking', 'target', a, 1],
    [5, 'thinking', 'target', a],
    [6, 'working', 'target', a, 2],
    [7, 'result', 'target', a],
    [8, 'waiting', 'target', a],
    [9, 'success', 'target', a, 3],
    [10, 'waiting', 'target', a],
    [11, 'success', 'target', a],
    [12, 'thinking', 'target', a, 1],
    [13, 'working', 'target', undefined],
    [14, 'success', 'target', b],
    [15, 'success', 'target', b],
    [16, 'thinking', 'target', b, 1],
    [17, 'working', 'foreign', b],
    [18, 'success', 'target', b],
    [19, 'working', 'target', b, 2],
    [1, 'success', 'target', b], // Source restart cannot complete prior work.
    [1, 'thinking', 'target', b], // Conflicting sample of the same revision.
    [2, 'working', 'target', b], // New baseline after the conflict.
    [3, 'result', 'target', b],
    [4, 'success', 'target', b],
    [5, 'thinking', 'target', b, 1],
  ];
  for (const [counter, state, sessionId, target, action] of rows)
    assert.equal(observe({counter, state, sessionId}, target), action, `${counter}/${state}`);
  assert.equal(observe(undefined, b), undefined);
  assert.equal(observe({counter: 6, state: 'success', sessionId: 'target'}, b), undefined);
});

test('aggregate motion keeps working across member changes and only a fresh group phase can play after reconnect', () => {
  const aggregate = createTaskStateAggregate('group'), observe = createTaskMotion('group', {extended: true});
  const first = {}, replacement = {};
  assert.equal(observe(aggregate([]), first), undefined);
  assert.equal(observe(aggregate(['thinking']), first), 1);
  const working = aggregate(['working', 'waiting']);
  assert.equal(observe(working, first), 2);
  assert.deepEqual(aggregate(['success', 'working']), working);
  assert.equal(observe(aggregate(['success', 'working']), first), undefined);
  assert.equal(observe(aggregate(['working']), replacement), undefined);
  assert.equal(observe(aggregate(['working', 'thinking']), replacement), undefined);
  assert.equal(observe(aggregate(['waiting', 'result']), replacement), 41);
  assert.equal(observe(aggregate(['success', 'error']), replacement), undefined);
  assert.equal(observe(aggregate(['working']), replacement), 2);
});

test('DSH batch outcomes use only a continuous connection through discovery and settle once', () => {
  let now = 0;
  const aggregate = createTaskStateAggregate('group', {terminalBatches: true, now: () => now});
  const observe = createTaskMotion('group', {extended: true});
  const a = {}, b = {};
  const phase = (states, target, drained = false) => observe(aggregate(states, drained), target);
  assert.equal(phase(['success'], a, true), undefined); // No active batch.
  assert.equal(phase(['working', 'thinking'], a), 2);
  assert.equal(phase(['working', 'error'], a), undefined);
  assert.equal(phase(['success'], a), undefined); // Wait for fresh discovery.
  assert.equal(phase([], a, true), 42); // Earlier failure wins over later success.
  assert.equal(phase([], a, true), undefined);
  now = 5000;
  assert.equal(aggregate([], true).state, null);

  assert.equal(phase(['working'], a), 2);
  assert.equal(phase(['working'], b), undefined); // Reconnect inside the same batch.
  assert.equal(phase(['waiting'], b), 41);
  assert.equal(phase(['success'], b, true), undefined);
  assert.equal(phase(['working'], b), 2);
  observe(undefined, b);
  aggregate.reset();
  assert.equal(phase(['working'], b), undefined); // New source baseline after error.
  assert.equal(phase(['success'], b, true), undefined);
  assert.equal(phase(['thinking'], b), 1);
  assert.equal(phase(['success'], b, true), 3);
  observe.setTriggers(['success']);
  assert.equal(phase(['working'], b), 2);
  assert.equal(phase(['success'], b, true), undefined);
  observe.setTriggers([]);
  assert.equal(phase([], b, true), undefined); // Enabling does not replay a settled batch.
});

test('current-connection Play never queues offline or replays on reconnect, including Presented', () => {
  let now = 0;
  const requests = [];
  const options = {externalHeartbeat: true, send: bytes => requests.push(decodeVpc1(bytes)), terminate() {}};
  const owner = createVpc1Owner({now: () => now});
  assert.equal(owner.playCurrent(0, 3, 1500), false);
  const first = owner.attach(1, options);
  assert.deepEqual(requests, []);
  assert.equal(owner.playCurrent(0, 3, 1500), true);
  const [ticket] = requests;
  assert.equal(first.receive({...ticket, kind: kind.accepted, value: 0}), true);
  assert.equal(owner.snapshot().firstFrame, null);
  assert.equal(first.receive({...ticket, kind: kind.presented, value: 1}), true);
  assert.equal(owner.snapshot().firstFrame.action, 3);
  now += 10;
  const second = owner.attach(2, options);
  assert.equal(requests.length, 1);
  assert.equal(first.receive({...ticket, kind: kind.presented, value: 2}), false);
  assert.equal(owner.snapshot().firstFrame, null);
  assert.equal(owner.snapshot().action.phase, 'presented');
  assert.equal(owner.playCurrent(0, 2, 1500), true);
  const current = requests.at(-1);
  assert.equal(second.receive({...current, kind: kind.accepted, value: 0}), true);
  assert.equal(second.receive({...current, kind: kind.missing, value: 0}), true);
  assert.equal(owner.snapshot().lastReceipt.phase, 'missing');
  assert.equal(owner.snapshot().firstFrame, null);
});

test('task feedback follows the newest ticket and uses send-to-Presented time', () => {
  let at = 10;
  const packets = [];
  const owner = createVpc1Owner({now: () => at});
  const options = {externalHeartbeat: true, send: bytes => packets.push(decodeVpc1(bytes)), terminate() {}};
  const link = owner.attach(1, options);
  owner.playCurrent(0, 1, 1500);
  at = 20;
  owner.playCurrent(0, 2, 1500);
  const [old, work] = packets;
  link.receive({...old, kind: kind.accepted, value: 0});
  link.receive({...old, kind: kind.presented, value: 1});
  assert.deepEqual(owner.currentPlayback(), {action: 2, sequence: 2, phase: 'sent'});
  at = 39;
  link.receive({...work, kind: kind.accepted, value: 0});
  assert.equal(owner.currentPlayback().phase, 'accepted');
  assert.equal(owner.currentPlayback().firstFrameMs, undefined);
  at = 444;
  link.receive({...work, kind: kind.presented, value: 2});
  assert.deepEqual(owner.currentPlayback(), {action: 2, sequence: 2, phase: 'presented', firstFrameMs: 424});
  owner.attach(1, {...options, newBoot: true});
  assert.equal(owner.currentPlayback(), null);
  owner.playCurrent(0, 3, 100);
  at += 100;
  assert.deepEqual(owner.currentPlayback(), {action: 3, sequence: 1, phase: 'expired'});
});

test('a different native turn cannot inherit the previous turn’s celebration', () => {
  const observe = createTaskMotion('target'), connection = {};
  const sample = (counter, turnId, state) => observe({counter, sessionId: 'target', turnId, state}, connection);
  assert.equal(sample(1, 'first', null), undefined);
  assert.equal(sample(2, 'first', 'thinking'), 1);
  assert.equal(sample(3, 'second', 'success'), undefined);
  assert.equal(sample(4, 'third', 'thinking'), 1);
  assert.equal(sample(5, 'third', 'success'), 3);
  assert.equal(sample(6, 'third', 'success'), undefined);
});

test('DSH waiting, sustained result and failure play only for the current observed turn', () => {
  let now = 0;
  const observe = createTaskMotion('target', {extended: true, now: () => now}), connection = {};
  const sample = (counter, state, turnId = 'first', target = connection) =>
    observe({counter, sessionId: 'target', turnId, state}, target);
  assert.equal(sample(1, null), undefined);
  assert.equal(sample(2, 'thinking'), 1);
  assert.equal(sample(3, 'waiting'), 41);
  assert.equal(sample(3, 'waiting'), undefined);
  assert.equal(sample(4, 'working'), 2);
  assert.equal(sample(5, 'waiting'), 41);
  assert.equal(sample(6, 'working'), 2);
  assert.equal(sample(7, 'result'), undefined);
  now = 999;
  assert.equal(sample(7, 'result'), undefined);
  now = 1000;
  assert.equal(sample(7, 'result'), 43);
  assert.equal(sample(8, 'result'), undefined);
  assert.equal(sample(9, 'error'), 42);
  assert.equal(sample(10, 'error'), undefined);
  assert.equal(sample(11, 'working'), 2);
  assert.equal(sample(12, 'error'), undefined);
  assert.equal(sample(13, 'thinking', 'next'), 1);
  assert.equal(sample(14, 'result', 'next'), 2);
  now = 1500;
  assert.equal(sample(15, 'success', 'next'), 3);

  assert.equal(sample(16, 'result', 'third'), 2);
  assert.equal(observe(undefined, connection), undefined);
  now = 5000;
  assert.equal(sample(17, 'result', 'third'), undefined);
  assert.equal(sample(17, 'result', 'third'), undefined);
  assert.equal(sample(18, 'working', 'third'), undefined);
  assert.equal(sample(19, 'result', 'third'), undefined);
  const reconnected = {};
  now = 8000;
  assert.equal(sample(19, 'result', 'third', reconnected), undefined);
  assert.equal(sample(19, 'result', 'third', reconnected), undefined);
  assert.equal(sample(20, 'error', 'unobserved', reconnected), undefined);
});

test('muted task phases keep terminal eligibility and do not replay on re-enable', () => {
  let now = 0;
  const policy = createTaskMotion('one', {extended: true, now: () => now, disabled: ['thinking', 'working']});
  const device = {};
  const sample = (counter, state) => policy({sessionId: 'one', counter, state, turnId: 'turn'}, device);
  sample(0, null);
  assert.equal(sample(1, 'thinking'), undefined);
  assert.equal(sample(2, 'working'), undefined);
  policy.setTriggers([]);
  assert.equal(sample(2, 'working'), undefined);
  assert.equal(sample(3, 'working'), undefined);
  assert.equal(sample(4, 'result'), 2); // Same wire action, newly eligible phase.
  policy.setTriggers(['result']);
  policy.setTriggers([]);
  now = 2000;
  assert.equal(sample(4, 'result'), undefined);
  policy.setTriggers(['working', 'result', 'thinking']);
  assert.equal(sample(5, 'working'), undefined);
  assert.equal(sample(6, 'success'), 3);
  assert.equal(sample(7, 'success'), undefined);
});

test('enabling during a pending source read cannot send that old transition', async () => {
  let pending, resume, counter = 0;
  const sent = [], target = {play(role, action) { sent.push(action); return true; }};
  const motion = startTaskSource({read() {
    pending = Promise.withResolvers();
    return pending.promise;
  }}, 'one', {lan: {actionTarget: () => target}, disabled: ['working'], wait() {
    resume = Promise.withResolvers();
    return resume.promise;
  }});
  async function sample(state) {
    pending.resolve({sessionId: 'one', turnId: 'turn', state, counter: ++counter});
    await new Promise(resolve => setImmediate(resolve));
  }
  async function next() {
    resume.resolve();
    await new Promise(resolve => setImmediate(resolve));
  }
  try {
    await sample(null);
    await next();
    motion.setTriggers([]);
    await sample('working');
    await next();
    await sample('working');
    assert.deepEqual(sent, []);
    await next();
    await sample('success');
    assert.deepEqual(sent, [3]);
  } finally {
    const closed = motion.close();
    resume?.resolve();
    pending?.resolve(null);
    await closed;
  }
});

test('animation overrides preserve edges, terminal eligibility and the sustained DSH result threshold', () => {
  let now = 0;
  const observe = createTaskMotion('one', {extended: true, now: () => now}), target = {};
  const sample = (counter, state, actions) => observe({counter, state, sessionId: 'one', turnId: 'turn'}, target, actions);
  sample(0, null);
  const mapping = {working: 1, result: 41, success: 2};
  assert.equal(sample(1, 'thinking', mapping), 1);
  assert.equal(sample(2, 'working', mapping), undefined);
  assert.equal(sample(3, 'working', {}), undefined);
  assert.equal(sample(4, 'result', mapping), 2);
  now = 999;
  assert.equal(sample(4, 'result', mapping), undefined);
  now++;
  assert.equal(sample(4, 'result', mapping), 41);
  assert.equal(sample(5, 'success', mapping), 2);
  assert.equal(sample(6, 'success', mapping), undefined);
});

test('a custom action uses current connection proof on each new edge and falls back after reconnect', async () => {
  const samples = [null, 'thinking', 'working', 'working', null, 'working', null, 'working'];
  let index = 0, target, authorized = [], actions = [];
  const makeTarget = () => ({confirmedActions: () => authorized, play(role, id) { actions.push(id); }});
  target = makeTarget();
  const motion = startTaskSource({async read() { return {sessionId: 'one', counter: index, state: samples[index]}; }}, 'one', {
    actions: {working: 41}, lan: {actionTarget: () => target}, async wait() {
      index++;
      if (index === 2) authorized = [41];
      if (index === 3) motion.setActions({working: 1});
      if (index === 4) { authorized = []; target = makeTarget(); }
      if (index === 7) authorized = [1];
      if (index === samples.length) void motion.close();
    },
  });
  await motion.done;
  assert.deepEqual(actions, [1, 41, 2, 1]);
});
