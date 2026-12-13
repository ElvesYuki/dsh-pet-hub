import {encodeFirmwareRecord} from './firmware-wire.mjs';
import {layoutFields, layoutMatches} from './device-layout.mjs';
import {randomBytes} from 'node:crypto';
import {setTimeout as delay} from 'node:timers/promises';
import {queryUsbFirmware} from './usb-firmware-stream.mjs';

export const firmwareError = error => ['device_object','firmware_image_target','firmware_offer'].includes(error.message)
  ? 'object_rejected' : 'io_or_unsupported';

const finalFailures = new Set(['network_failed', 'rejected', 'low_power', 'busy', 'storage_failed']);
const projection = device => ({version: device.version, slot: device.slot, selected: device.selected, busy: device.busy, ...layoutFields(device)});
export const firmwareFailure = status => ({phase: 'failed', error: status});

function writeBlock(device, release) {
  const {battery, busy, selected, version} = device;
  if (!layoutMatches(device, release)) return 'layout_mismatch';
  if (busy || selected) return 'device_busy';
  if (!release.fromVersions.includes(version)) return 'firmware_ineligible';
  if (!(battery?.usbPower || (battery?.present && battery.percent >= 20))) return 'low_power';
}

/** A fallback is a new write. Only a correlated terminal receipt or a local pre-send
 * failure can authorize it. A new boot with no job is deliberately inconclusive. */
export async function routeFirmware(operation, ctx) {
  const {config, jobState, set, setOta, signal, readImage, publish, openUsb, readUsb} = ctx;
  const {intent, firmware} = config;
  const observe = device => set({compatible: true, device: projection(device)});
  function confirmed(device) {
    observe(device);
    if (!intent.confirm(device)) return false;
    setOta({success: true});
    set({phase: 'upgraded', error: null});
    return true;
  }
  function terminal(record, device, status) {
    if (record.sourceVersion !== device.version || record.slot !== device.slot || device.busy || device.selected ||
        !finalFailures.has(status)) return false;
    intent.terminal(record.job);
    if (status === 'network_failed') jobState.source = projection(device);
    if (status !== 'network_failed' || operation === 'query') {
      setOta({success: false});
      set(firmwareFailure(status));
    }
    return true;
  }

  async function check(record, target, checkSignal) {
    let io;
    try {
      if (!target) io = await openUsb(config.usbIdentity, checkSignal);
      const device = target?.device ?? await readUsb(io, checkSignal);
      if (confirmed(device)) return 'confirmed';
      if (!record || device.busy || device.selected || device.version !== record.sourceVersion || device.slot !== record.slot) return;
      const status = target ? (await target.peer.send('firmware-info', record, checkSignal)).status :
        await queryUsbFirmware(io, record.job, checkSignal);
      if (terminal(record, device, status)) return status;
    } finally { await io?.close(); }
  }

  let published, attempted = false;
  try {
    const target = config.lan();
    if (operation === 'query') {
      if (!target) return false;
      observe(target.device);
      if (!intent.pending()) set({phase: 'ready'});
      else if (!await check(intent.attempt(), target, signal)) set({phase: 'unknown', error: 'boot_unconfirmed'});
      return true;
    }
    if (!target) return false;
    observe(target.device);
    const first = writeBlock(target.device, firmware);
    if (first) { setOta({success: false}); set(firmwareFailure(first)); return true; }
    const data = await readImage(firmware);
    signal.throwIfAborted();
    try {
      published = await publish(data, {...config, address: target.peer.address, peerAddress: target.peer.peerAddress}, firmware.route, signal);
    } catch (error) {
      signal.throwIfAborted();
      if (['EADDRNOTAVAIL', 'ENETDOWN', 'ENETUNREACH'].includes(error.code)) return false;
      throw error;
    }
    const fresh = config.lan();
    if (!fresh || fresh.peer !== target.peer) return false;
    const blocked = writeBlock(fresh.device, firmware);
    if (blocked) { set(firmwareFailure(blocked)); return true; }
    const job = randomBytes(16).toString('hex');
    const offer = {job, address: fresh.peer.address, port: published.port,
      bytes: firmware.bytes, ...layoutFields(firmware), sha256: firmware.sha256};
    // Validate the exact request before reserving a durable attempt or exposing HTTP.
    encodeFirmwareRecord(1, 'firmware-start', offer);
    intent.begin(fresh.device, {job, transport: 'network', boot: fresh.peer.boot});
    attempted = true;
    const record = intent.attempt();
    published.activate();
    setOta({transport: 'network'});
    set({phase: 'updating'});
    let receipt;
    try {
      receipt = await fresh.peer.send('firmware-start', offer, signal);
    } catch { signal.throwIfAborted(); }
    if (receipt?.status === 'local_busy') { intent.terminal(job); set(firmwareFailure('device_busy')); return true; }
    if (receipt?.status === 'not_sent') { intent.terminal(job); return false; }
    if (terminal(record, fresh.device, receipt?.status)) return receipt.status !== 'network_failed';
    set({phase: 'reconnecting'});
    for (;;) {
      await delay(500, undefined, {signal});
      try {
        const result = await check(record, config.lan(), AbortSignal.any([signal, AbortSignal.timeout(2000)]));
        if (result) return result !== 'network_failed';
      } catch { signal.throwIfAborted(); }
    }
  } catch (error) {
    set({phase: attempted || intent.pending() ? 'unknown' : 'failed', error: attempted || intent.pending() ? 'boot_unconfirmed' :
      firmwareError(error)});
    return true;
  } finally { await published?.close(); }
}
