import {deviceLayouts, validLayout} from './device-layout.mjs';
import {isIPv4} from 'node:net';
import {requireThat as need} from '../core/protocol.mjs';

export const firmwareResults = ['request', 'running', 'network_failed', 'rejected', 'busy', 'low_power', 'no_job', 'selected', 'storage_failed'];

/** Fixed-width authenticated request and receipt. The token identifies one attempt across reconnects. */
export function encodeFirmwareRecord(id, op, input) {
  need(/^[a-f0-9]{32}$/.test(input.job) && !/^0+$/.test(input.job), 'firmware_job');
  const data = Buffer.alloc(80);
  data.writeUInt32LE(id);
  data[4] = op === 'firmware-start' ? 6 : 7;
  data.write(input.job, 8, 'hex');
  if (op === 'firmware-start') {
    need((input.layout === undefined || validLayout(input)) && isIPv4(input.address) && Number.isInteger(input.port) && input.port > 0 && input.port <= 65535 &&
      Number.isInteger(input.bytes) && input.bytes >= 8192 && input.bytes <= (validLayout(input) ? input.slotBytes : deviceLayouts.legacy.slotBytes) && input.bytes % 4096 === 0 &&
      /^[a-f0-9]{64}$/.test(input.sha256) && !/^0+$/.test(input.sha256), 'firmware_offer');
    data.set(input.address.split('.').map(Number), 24);
    data.writeUInt16LE(input.port, 28);
    data.writeUInt32LE(input.bytes, 32);
    data.write(input.sha256, 36, 'hex');
  } else need(op === 'firmware-info', 'firmware_operation');
  return data;
}

export function decodeFirmwareReceipt(data, id, op, input) {
  const expected = encodeFirmwareRecord(id, 'firmware-info', input);
  expected[4] = op === 'firmware-start' ? 6 : 7;
  expected[5] = data[5];
  need(data[5] > 0 && data[5] < firmwareResults.length && expected.equals(data), 'firmware_receipt');
  return {status: firmwareResults[data[5]]};
}
