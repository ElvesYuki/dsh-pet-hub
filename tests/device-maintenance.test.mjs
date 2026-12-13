import test from 'node:test';
import assert from 'node:assert/strict';
import {mkdtempSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {firmwareIntent} from '../packages/runtime/desktop-firmware.mjs';
import {releaseDescriptor} from '../packages/runtime/device-update.mjs';
import {decodeSettingReceipt, encodeDeviceSetting, validClock} from '../packages/runtime/device-settings-wire.mjs';

test('bound recovery survives owner restart, rejects another binding and checks slot and maintenance', t => {
  const root = mkdtempSync(join(tmpdir(), 'firmware-intent-'));
  t.after(() => rmSync(root, {recursive: true, force: true}));
  const source = '0.1.47-j-battery-usb-pair-test', version = '0.1.48-battery-usb-pair-test';
  const release = releaseDescriptor({version, fromVersions: [source], bytes: 8192, file: join(root, 'image'), sha256: 'a'.repeat(64)});
  let identity = 'one';
  const open = () => firmwareIntent(root, release, () => identity);
  const before = {slot: 'ota_1', version: source}, after = {slot: 'ota_0', version, selected: false, busy: false};
  open().begin(before);
  const owner = open();
  assert.ok(owner.pending());
  assert.throws(() => owner.begin(before), {code: 'EEXIST'});
  identity = 'two';
  assert.equal(owner.confirm(after), false);
  identity = 'one';
  for (const patch of [{slot: 'ota_1'}, {version: source}, {busy: true}, {selected: true}])
    assert.equal(owner.confirm({...after, ...patch}), false);
  assert.ok(owner.confirm(after));
  assert.equal(open().pending(), false);
});

test('settings receipts require matching opcode, id, persisted value and canonical padding', () => {
  const input = {timeHost: 'clock.example', utcMinutes: -120}, reply = {status: 'saved', configured: true, ...input};
  const wire = encodeDeviceSetting(7, 'clock-set', reply, 'saved');
  assert.deepEqual(decodeSettingReceipt(wire, 7, 'clock-set', input), reply);
  for (const change of [0, 4, 5, 6, 7, 8, 12, 16, 79]) {
    const bad = Buffer.from(wire); bad[change] ^= 1;
    assert.throws(() => decodeSettingReceipt(bad, 7, 'clock-set', input));
  }
  assert.equal(validClock('a..b', 0), false);
  assert.equal(validClock('test.example', 841), false);
  assert.throws(() => encodeDeviceSetting(1, 'weather-set', {latitudeE4: 900001, longitudeE4: 0}));
  const empty = encodeDeviceSetting(1, 'weather-clear', {configured: false}, 'cleared');
  assert.deepEqual(decodeSettingReceipt(empty, 1, 'weather-clear', {}), {status: 'cleared', configured: false});
});
