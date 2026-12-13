import {createHash} from 'node:crypto';
import {bounded, keys, requireThat as need, uint64} from '../core/protocol.mjs';
import {isPrivateIPv4} from './private-ipv4.mjs';
import {publishObject} from './device-update.mjs';

const groups = ['sound', 'display', 'sleep', 'wake', 'music', 'toys', 'resources'];
const ops = ['info', 'set', 'listen', 'previous', 'play', 'pause', 'next', 'remove', 'install'];
const replies = ['request', 'ok', 'saved', 'busy', 'invalid', 'storage_failed', 'state_changed', 'queued'];
const maxFile = 512 * 1024 - 4096;
const fields = {
  sound: {volume: [0,7]},
  display: {day:[1,100], night:[1,100], automatic:[0,1], start:[0,95], end:[0,95], warmth:[0,100], shift:[0,2], dark:[0,2]},
  sleep: {minutes:[0,120]}, wake: {touch:[0,1], lift:[0,1]},
  music: {track:[0,1], playing:[0,1]}, toys: {aquarium:[0,3], spinner:[0,2]},
};
function values(group, value) {
  const schema = fields[group];
  keys(value, Object.keys(schema));
  const bytes = Object.entries(schema).map(([key, [min,max]]) => bounded(value[key], min, max));
  if (group === 'display') need(value.start !== value.end);
  if (group === 'sleep') need([0,30,60,120].includes(value.minutes));
  return bytes;
}

/** Strict desktop request. File bytes arrive separately through a bounded binary route. */
export function validatePanel(input, binary = false) {
  const {group, operation: op} = input;
  need(groups.includes(group) && ops.includes(op) && (op === 'install') === binary);
  need(typeof input.instanceId === 'string');
  const names = ['instanceId','revision','group','operation'];
  uint64(input.revision);
  if (op !== 'info') {
    names.push('generation');
    bounded(input.generation, 1, 0xffffffff);
  }
  if (group === 'resources') {
    if (op === 'info') {
      names.push('index');
      bounded(input.index, 0, 511);
    } else {
      need(op === 'install' || op === 'remove');
      names.push('kind','number','version');
      if (op === 'install') {
        names.push('previous');
        bounded(input.previous, 0, 0xffffffff);
      }
      bounded(input.kind, 1, 7);
      bounded(input.number, 0, 65534);
      bounded(input.version, 1, 0xffffffff);
    }
  } else if (op === 'set') {
    need(group !== 'music');
    names.push('value');
    values(group, input.value);
  } else need(op === 'info' || (group === 'sound' && op === 'listen') ||
    (group === 'music' && ['previous','play','pause','next'].includes(op)));
  keys(input, names);
}

export const resourceBodyLimit = maxFile + 1026;
export function decodeResourceBody(bytes) {
  need(Buffer.isBuffer(bytes) && bytes.length >= 2);
  const size = bytes.readUInt16BE();
  need(size > 0 && size <= 1024 && bytes.length > size + 2 && bytes.length - size - 2 <= maxFile);
  const input = JSON.parse(new TextDecoder('utf-8', {fatal:true}).decode(bytes.subarray(2, size + 2)));
  validatePanel(input, true);
  const file = bytes.subarray(size + 2);
  if (input.kind === 1) {
    need(file.length % 67 === 0);
    for (let i = 2; i < file.length; i += 67) need(file[i] <= 88);
  }
  return {...input, file};
}

export function supportsPanel(device, input) {
  const index = groups.indexOf(input.group);
  return index >= 0 && !device?.busy && !device?.selected && Boolean(device?.features & (1 << index)) &&
    (index !== 6 || input.operation === 'info' || Boolean(device.features & 128));
}

function header(id, input) {
  const buf = Buffer.alloc(80);
  buf.writeUInt32LE(bounded(id, 1, 0xffffffff));
  buf[4] = 8;
  buf[6] = groups.indexOf(input.group) + 1;
  buf[7] = ops.indexOf(input.operation) + 1;
  need(buf[6] && buf[7]);
  return buf;
}

export function encodePanel(id, input) {
  const b = header(id, input);
  b.writeUInt32LE(input.generation ?? 0, 8);
  if (input.group === 'resources') {
    if (input.operation === 'info') b.writeUInt16LE(input.index, 12);
    else {
      b[12] = input.kind;
      b.writeUInt16LE(input.number, 14);
      b.writeUInt32LE(input.version, 16);
      if (input.operation === 'install') {
        b.writeUInt32LE(input.file.length, 20);
        b.writeUInt32LE(input.previous ?? 0, 60);
        b.set(createHash('sha256').update(input.file).digest(), 24);
        b.writeUInt16LE(input.port, 56);
      }
    }
  } else if (input.operation === 'set') b.set(values(input.group, input.value), 12);
  return b;
}

export function decodePanel(b, id, input) {
  const expected = header(id, input), status = replies[b[5]];
  expected[5] = b[5];
  const result = {status};
  if (['busy','invalid','storage_failed','state_changed'].includes(status)) {
    need(expected.equals(b));
    return result;
  }
  const op = input.operation;
  need(status === (op === 'info' ? 'ok' : op === 'listen' ? 'queued' : 'saved'));
  result.generation = bounded(b.readUInt32LE(8), 1, 0xffffffff);
  expected.writeUInt32LE(result.generation, 8);
  if (input.group === 'resources') {
    if (op === 'info') {
      const count = bounded(b.readUInt16LE(14), 0, 512);
      const free = bounded(b.readUInt32LE(16), 0, 24 * 1048576 - 640 * 1024);
      need(b.readUInt16LE(12) === input.index && input.index < Math.max(1, count));
      expected.set(b.subarray(12,20), 12);
      result.value = {count, free, index: input.index};
      if (count) {
        const kind = bounded(b[20], 0, 7);
        const locked = bounded(b[21], 0, 1);
        need(kind || locked);
        const number = bounded(b.readUInt16LE(22), 0, 65534);
        const version = bounded(b.readUInt32LE(24), 1, 0xffffffff);
        const bytes = bounded(b.readUInt32LE(28), 1, 24 * 1048576);
        need(b.subarray(32,64).some(Boolean));
        result.value.item = {kind, locked, number, version, bytes, sha256:b.toString('hex',32,64)};
        expected.set(b.subarray(20,64),20);
      }
    } else {
      need(result.generation !== input.generation);
      expected.set(encodePanel(id,input).subarray(12,56),12);
      expected.writeUInt32LE(input.previous ?? 0, 60);
    }
  } else {
    result.value = Object.fromEntries(Object.keys(fields[input.group]).map((name,i) => [name,b[12+i]]));
    expected.set(values(input.group,result.value),12);
    if (op === 'set') need(values(input.group,input.value).every((v,i) => v === b[12+i]));
    if (op === 'play' || op === 'pause') need(result.value.playing === Number(op === 'play'));
  }
  need(expected.equals(b), 'panel_receipt');
  return result;
}

/** One ephemeral, peer-restricted pull from the authenticated connection. */
export async function sendPanel(target, input, signal, publish = publishObject) {
  if (input.operation !== 'install') return target('panel', input, signal);
  const {address, peerAddress} = target;
  need(isPrivateIPv4(address) && isPrivateIPv4(peerAddress));
  const publisher = await publish(input.file, {address, peerAddress}, '/resource.bin', signal);
  try {
    signal.throwIfAborted();
    publisher.activate();
    return await target('panel', {...input, port:publisher.port}, signal);
  } finally { await publisher.close(); }
}

/** Scope each observed revision to one authenticated target and one setting group. */
export function createPanelExchange() {
  const views = new WeakMap();
  return async function exchange(target, input, signal, valid) {
    const {group, operation} = input;
    if (!target || !target.supports?.(input)) return {status:'unavailable'};
    if (!views.has(target)) views.set(target, new Map());
    const observed = views.get(target);
    const old = observed.get(group);
    const identity = item => item.kind + "/" + item.number;
    if (operation !== 'info') {
      if (!old || old.generation !== input.generation) return {status:'state_changed'};
      if (group === 'resources') {
        const item = old.value.item;
        const same = item && item.number === input.number && item.kind === input.kind;
        if (operation === 'install') {
          if (input.previous === 0) {
            if (old.known.has(identity(input)) || old.value.count >= 512) return {status:'duplicate_or_full'};
          } else if (!same || item.version !== input.previous) return {status:'state_changed'};
        }
        if (operation === 'remove' ? !same || item.locked || item.version !== input.version :
          same && (item.locked || item.version >= input.version)) return {status:'invalid',local:true};
      }
    }
    observed.delete(group);
    const lost = {status:operation === 'info' ? 'unavailable' : 'unknown'};
    try {
      const result = await sendPanel(target, input, signal);
      if (!valid() || signal.aborted) return lost;
      if (group === 'resources' && result.value) {
        const known = old?.generation === result.generation ? old.known : new Set();
        if (result.value.item) known.add(identity(result.value.item));
        if (known.size > result.value.count) return lost;
        observed.set(group, {...result, known});
      } else if (result.value) observed.set(group, result);
      return result;
    } catch { return lost; }
  };
}
