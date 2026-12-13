import {deviceLayouts, layoutMatches} from './device-layout.mjs';
import {randomBytes, randomUUID, createHash} from 'node:crypto';
import {constants, closeSync, fsyncSync, fstatSync, openSync, readSync, unlinkSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {keys, requireThat as need} from '../core/protocol.mjs';
import {encodePbp1Frame} from '../core/native400-pbp1-wire.mjs';
import {createBootProof, decodeBootReply, encodeBootRequest} from './device-enrollment-wire.mjs';
import {serialSession} from './device-enrollment-serial.mjs';
import {createDeviceUpdateOwner, prepareDeviceUpdate, readFirmwareObject} from './device-update.mjs';
import {loadTrustedRelease} from './firmware-release.mjs';
import {privatePath} from './paths.mjs';

function privateJson(path) {
  const fd = openSync(path, constants.O_RDONLY | constants.O_NOFOLLOW | constants.O_NONBLOCK);
  try {
    const stat = fstatSync(fd);
    need(stat.isFile() && stat.uid === process.getuid() && stat.nlink === 1 && (stat.mode & 0o777) === 0o600 &&
      stat.size > 0 && stat.size <= 2048, 'firmware_private_input');
    const bytes = Buffer.alloc(stat.size + 1);
    try {
      let size = 0;
      while (size < bytes.length) {
        const count = readSync(fd, bytes, size, bytes.length - size);
        if (!count) break;
        size += count;
      }
      need(size === stat.size, 'firmware_private_input');
      return JSON.parse(bytes.toString('utf8', 0, size));
    } finally { bytes.fill(0); }
  } finally { closeSync(fd); }
}

/** Reserve the update before the first write. A restarted owner can only clear
 * it with a verified boot or a correlated terminal failure. */
export function firmwareIntent(root, release, binding) {
  const path = join(root, 'firmware-pending.json');
  function read() {
    try {
      const record = privateJson(path);
      need(record?.schema === 1 && ['ota_0', 'ota_1'].includes(record.slot), 'firmware_pending_invalid');
      return record;
    }
    catch (error) { if (error.code === 'ENOENT') return null; throw error; }
  }
  function syncDirectory() {
    const dir = openSync(root, constants.O_RDONLY | constants.O_DIRECTORY);
    try { fsyncSync(dir); } finally { closeSync(dir); }
  }
  return {
    pending: () => read() !== null,
    attempt() {
      const record = read();
      return record?.job && ['network', 'usb'].includes(record.transport) && record.digest === release.sha256 &&
        record.binding === binding() ? record : null;
    },
    terminal(job) {
      const record = read();
      need(record && record.job === job && record.digest === release.sha256 && record.binding === binding(), 'firmware_pending_invalid');
      unlinkSync(path);
      syncDirectory();
    },
    begin(device, attempt) {
      const {slot, version} = device;
      need(layoutMatches(device, release), "firmware_layout");
      need(['ota_0', 'ota_1'].includes(slot) && release.fromVersions.includes(version), 'firmware_source');
      const verified = binding();
      const fd = openSync(path, 'wx', 0o600);
      try {
        writeFileSync(fd, JSON.stringify({schema: 1, slot, target: release.version, digest: release.sha256, binding: verified, ...(attempt ? {job: attempt.job, transport: attempt.transport, sourceVersion: version, boot: attempt.boot} : {})}));
        fsyncSync(fd);
      } finally { closeSync(fd); }
      syncDirectory();
    },
    confirm(device) {
      const record = read();
      if (!layoutMatches(device, release) || record?.schema !== 1 || record.binding !== binding() || record.digest !== release.sha256 ||
          record.target !== release.version || device.version !== release.version || device.busy !== false || device.selected !== false ||
          !['ota_0', 'ota_1'].includes(record.slot) || device.slot !== (record.slot === 'ota_0' ? 'ota_1' : 'ota_0')) return false;
      unlinkSync(path);
      syncDirectory();
      return true;
    },
  };
}

/** The release directory and trust pin are local operator inputs. No network
 * configuration, path or maintenance credential is accepted from the page. */
export async function openDesktopFirmware({root, peer, store, keychain, openTty, allowed, firmwareTarget}, {identifyUsb, listen, reconnectMs} = {}) {
  privatePath(root, 'directory');
  privatePath(join(root, 'tty-helper'), 'file');
  const folder = join(root, 'firmware-release');
  privatePath(folder, 'directory');
  const profile = privateJson(join(root, 'firmware-source.json'));
  keys(profile, Object.hasOwn(profile, 'address') ? ['schema', 'address', 'ssid', 'password', 'trustKeySha256'] : ['schema', 'trustKeySha256']);
  need(profile.schema === 1, 'firmware_private_input');
  const release = await loadTrustedRelease({manifest: join(folder, 'manifest.json'), signature: join(folder, 'manifest.sig'),
    trustKey: join(folder, 'public.pem'), trustKeySha256: profile.trustKeySha256, image: join(folder, 'firmware.bin')}, {reportImageErrors:true});
  need(release, 'firmware_release_unavailable');
  const image = await readFirmwareObject(release);
  const field = offset => image.subarray(offset, offset + 32).toString('latin1').split('\0')[0];
  need(image.readUInt32LE(32) === 0xabcd5432 && field(48) === release.version && field(80) === deviceLayouts[release.layout ?? 'legacy'].project, 'firmware_image_target');
  const instanceId = randomUUID();
  const bindingId = () => {
    const state = store.read();
    need(allowed() && state.record?.phase === 'bound', 'firmware_binding');
    return state.revision + '/' + state.record.target.binding;
  };
  let verified;
  const intent = firmwareIntent(root, release, () => {
    need(verified === bindingId(), 'firmware_binding');
    return verified;
  });
  const verifyTty = async (io, signal) => {
    const expected = bindingId();
    const {target, keyRef} = store.read().record;
    const serial = serialSession(io, 1500, async () => need(expected === bindingId(), 'firmware_binding'));
    const info = encodeBootRequest(encodePbp1Frame({kind: 'binding-info', body: Buffer.alloc(0)}, {allowBinding: true}));
    const probe = decodeBootReply(await serial.exchange(info, {signal}));
    const proof = createBootProof({mode: 'fence', probe, attempt: {attempt: randomUUID(), boot: probe.state.boot, target}});
    const receipt = proof.accept(await serial.exchange(proof.line, {signal}));
    need(receipt.evidence?.kind === 'verified_bound', 'firmware_binding');
    const key = await keychain.lookup(keyRef, {signal});
    need(key?.ref === keyRef && createHash('sha256').update(key.publicKey).digest('hex') === target.keySha256 &&
      expected === bindingId(), 'firmware_binding');
    signal.throwIfAborted();
    verified = expected;
  };
  const lan = () => {
    const peer = firmwareTarget?.();
    if (!peer) return null;
    const expected = bindingId();
    const device = peer.snapshot();
    if (!device || expected !== bindingId()) return null;
    verified = expected;
    return {peer, device};
  };
  const option = prepareDeviceUpdate({...profile, port: peer.port, usbIdentity: peer.usbIdentity, helper: join(root, 'tty-helper'),
    file: release.file, operatorToken: randomBytes(32).toString('hex'), protocol: 'media2', statusV2: true, release},
    {requireLayout: true, openTty, verifyTty, intent, lan, identifyUsb, listen, reconnectMs});
  const owner = createDeviceUpdateOwner(option, instanceId);
  return {canRefresh: owner.canRefresh, status: () => ({instanceId, update: owner.snapshot()}), command(input) {
    need(['query', 'upgrade'].includes(input.operation) && allowed(), 'firmware_command');
    return {instanceId, update: owner.command(input)};
  }, close: owner.close};
}
