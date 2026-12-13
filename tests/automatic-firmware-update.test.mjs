import test from 'node:test';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {mkdtempSync, rmSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {setTimeout as wait} from 'node:timers/promises';
import {firmwareIntent} from '../packages/runtime/desktop-firmware.mjs';
import {createDeviceUpdateOwner, prepareDeviceUpdate} from '../packages/runtime/device-update.mjs';
import {encodeFirmwareRecord, decodeFirmwareReceipt} from '../packages/runtime/firmware-wire.mjs';
import {streamUsbFirmware} from '../packages/runtime/usb-firmware-stream.mjs';

const identity = '1/12345678', source = '0.1.48', targetVersion = '0.1.49';
const from = {version: source, slot: 'ota_1', selected: false, busy: false, battery: {present: true, percent: 20}};
const after = {...from, version: targetVersion, slot: 'ota_0'};

function usbDevice(image) {
  let queued = '', offset = 0, ticket;
  return {
    writes: [], state: from, finished: false,
    async close() {},
    async read(buffer) {
      if (!queued) throw Object.assign(Error(), {code: 'EAGAIN'});
      const bytesRead = buffer.write(queued);
      queued = queued.slice(bytesRead);
      return {bytesRead};
    },
    async write(bytes, start, length) {
      const line = bytes.toString('ascii', start, start + length).trim();
      this.writes.push(line.split(' ').slice(0, 2).join(' '));
      if (line === 'STATUS2') {
        queued += '@VP8_OTA STATUS busy=0 selected=0 slot=' + this.state.slot + ' version=' + this.state.version + '\n';
      } else {
        const [, op, job, index, hex] = line.split(' ');
        const reply = text => { queued += '@FW ' + job + ' ' + text + '\n'; };
        if (op === 'CAP') reply('CAP 1');
        else if (op === 'BEGIN') {
          ticket = job;
          assert.equal(Number(index), image.length);
          assert.equal(hex, createHash('sha256').update(image).digest('hex'));
          reply('STATE 1'); reply('NEXT 0');
        } else {
          assert.equal(op, 'DATA'); assert.equal(job, ticket); assert.equal(Number(index), offset);
          const part = Buffer.from(hex, 'hex');
          assert.deepEqual(part, image.subarray(offset, offset + 144));
          offset += part.length;
          if (offset < image.length) reply('NEXT ' + (this.badOffset ? 0 : offset));
          else { this.finished = true; this.state = after; reply('STATE 7'); }
        }
      }
      return {bytesWritten: length};
    },
  };
}

function fixture(t, response) {
  const dir = mkdtempSync(join(tmpdir(), 'routed-update-')), file = join(dir, 'image');
  t.after(() => rmSync(dir, {recursive: true, force: true}));
  const image = Buffer.alloc(8192, 0x55);
  image[0] = 0xe9; image[4096] = 0xe7; image[4097] = 2;
  writeFileSync(file, image);
  const release = {version: targetVersion, fromVersions: [source], file, bytes: image.length,
    sha256: createHash('sha256').update(image).digest('hex')};
  const intent = firmwareIntent(dir, release, () => 'bound');
  const usb = usbDevice(image);
  const f = {device: from, starts: 0, infos: 0, opens: 0, usb, intent, release};
  const peer = {boot: '1', address: '127.0.0.1', peerAddress: '127.0.0.1', async send(op, offer) {
    if (op === 'firmware-info') { f.infos++; assert.equal(offer.job, f.job); return {status: f.info ?? 'no_job'}; }
    f.starts++;
    f.job = offer.job;
    assert.equal(intent.attempt().job, f.job);
    if (response === 'lost_then_boot') {
      const res = await fetch('http://127.0.0.1:' + offer.port + '/firmware.bin');
      assert.equal(res.status, 200);
      assert.deepEqual(Buffer.from(await res.arrayBuffer()), image);
      f.device = after;
      return {status: 'unknown'};
    }
    return {status: response};
  }};
  const option = prepareDeviceUpdate({port: '/dev/ttys001', helper: file, file, operatorToken: 'ab'.repeat(32),
    protocol: 'media2', release, usbIdentity: identity}, {intent, lan: () => f.offline ? null : ({peer, device: f.device}),
    openTty: async () => { f.opens++; return usb; }, identifyUsb: async () => identity,
    timeoutMs: 700, reconnectMs: 1200});
  const owner = createDeviceUpdateOwner(option, 'review');
  t.after(() => owner.close());
  f.run = async (operation, expected) => {
    owner.command({operation, instanceId: 'review', revision: owner.snapshot().revision});
    for (let n = 0; ['querying', 'preparing', 'updating', 'reconnecting'].includes(owner.snapshot().phase); n++) {
      assert.ok(n < 700, 'bounded operation');
      await wait(10);
    }
    assert.equal(owner.snapshot().phase, expected, JSON.stringify(owner.snapshot()));
    return owner.snapshot();
  };
  return f;
}

test('LAN loss after the GET confirms the new slot without opening USB', async t => {
  const f = fixture(t, 'lost_then_boot');
  await f.run('query', 'ready');
  const updated = await f.run('upgrade', 'upgraded');
  assert.equal(updated.ota.transport, 'network'); assert.equal(updated.ota.success, true);
  assert.equal(f.starts, 1); assert.equal(f.opens, 0); assert.equal(f.intent.pending(), false);
});

test('an offline bound device upgrades entirely over USB without a publisher', async t => {
  const f = fixture(t, 'unknown');
  f.offline = true;
  await f.run('query', 'ready');
  const updated = await f.run('upgrade', 'upgraded');
  assert.equal(updated.ota.transport, 'usb'); assert.ok(f.usb.finished);
  assert.equal(f.starts, 0); assert.equal(f.infos, 0); assert.equal(f.intent.pending(), false);
});

test('confirmed failed network job uses one USB stream and verifies the reboot', async t => {
  const f = fixture(t, 'unknown');
  f.info = 'network_failed';
  await f.run('query', 'ready');
  const updated = await f.run('upgrade', 'upgraded');
  assert.equal(updated.ota.transport, 'usb');
  assert.ok(f.usb.finished); assert.equal(f.infos, 1); assert.equal(f.starts, 1);
  assert.equal(f.usb.writes.filter(op => op === 'FW BEGIN').length, 1);
  assert.equal(f.intent.pending(), false);
});

test('unknown job after reconnect keeps the reservation until confirmed boot', async t => {
  const f = fixture(t, 'unknown');
  await f.run('query', 'ready');
  assert.equal((await f.run('upgrade', 'unknown')).upgradeAvailability, 'reconcile_required');
  await f.run('query', 'unknown');
  assert.ok(f.intent.pending()); assert.equal(f.opens, 0);
  f.device = after;
  await f.run('query', 'upgraded');
  assert.equal(f.starts, 1); assert.equal(f.intent.pending(), false);
});

test('device refusal and low battery never switch transports', async t => {
  const f = fixture(t, 'rejected');
  await f.run('query', 'ready');
  assert.equal((await f.run('upgrade', 'failed')).error, 'rejected');
  f.device = {...from, battery: {present: true, percent: 19}};
  assert.equal((await f.run('upgrade', 'failed')).error, 'low_power');
  assert.equal(f.starts, 1); assert.equal(f.opens, 0); assert.equal(f.intent.pending(), false);
});

test('USB rejects repeated offsets before selecting an image', async () => {
  const data = Buffer.alloc(8192), usb = usbDevice(data);
  usb.badOffset = true;
  await assert.rejects(streamUsbFirmware(usb, data, {sha256: createHash('sha256').update(data).digest('hex')},
    () => {}, () => {}, AbortSignal.timeout(2000)), /firmware_offset/);
  assert.equal(usb.finished, false);
});

test('firmware receipt matches job, operation, id and zero padding', () => {
  const input = {job: 'a0'.repeat(16)};
  const receipt = encodeFirmwareRecord(13, 'firmware-info', input); receipt[5] = 2;
  assert.deepEqual(decodeFirmwareReceipt(receipt, 13, 'firmware-info', input), {status: 'network_failed'});
  for (const index of [0, 4, 5, 7, 8, 24, 79]) {
    const other = Buffer.from(receipt); other[index] ^= 128;
    assert.throws(() => decodeFirmwareReceipt(other, 13, 'firmware-info', input));
  }
});
