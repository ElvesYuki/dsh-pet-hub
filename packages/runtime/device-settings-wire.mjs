import {requireThat as need} from '../core/protocol.mjs';

const operations = ['weather-info', 'weather-set', 'weather-clear', 'clock-info', 'clock-set'];
const results = ['request', 'ok', 'saved', 'cleared', 'busy', 'invalid', 'storage_failed'];
const hostname = /^(?=.{1,63}$)[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?)*$/;
export function validClock(host, offset) {
  return typeof host === 'string' && hostname.test(host) && Number.isInteger(offset) && offset >= -720 && offset <= 840;
}

/** All fields are little endian. The two ends reject unused nonzero bytes. */
export function encodeDeviceSetting(id, op, input = {}, status = 'request') {
  const data = Buffer.alloc(80);
  const weather = op.startsWith('weather-'), configured = input.configured === true;
  need(Number.isInteger(id) && id > 0 && id <= 0xffffffff && operations.includes(op) && results.includes(status), 'device_setting');
  data.writeUInt32LE(id);
  data[4] = operations.indexOf(op) + 1;
  data[5] = results.indexOf(status);
  data[6] = Number(configured);
  if ((op.endsWith('-set') && status === 'request') || configured) {
    if (weather) {
      need(Number.isInteger(input.latitudeE4) && Math.abs(input.latitudeE4) <= 900000 &&
        Number.isInteger(input.longitudeE4) && Math.abs(input.longitudeE4) <= 1800000, 'device_setting');
      data.writeInt32LE(input.latitudeE4, 8);
      data.writeInt32LE(input.longitudeE4, 12);
    } else {
      need(validClock(input.timeHost, input.utcMinutes), 'device_setting');
      data.writeInt32LE(input.utcMinutes, 8);
      data.write(input.timeHost, 16, 63, 'ascii');
    }
  }
  return data;
}

export function decodeSettingReceipt(data, id, op, input) {
  const status = results[data[5]], configured = data[6] === 1;
  const expected = op.endsWith('-info') ? 'ok' : op.endsWith('-clear') ? 'cleared' : 'saved';
  need(status === expected || ['busy', 'invalid', 'storage_failed'].includes(status), 'device_setting_receipt');
  const result = {status};
  if (status === expected) {
    need(!(status === 'saved' && !configured || status === 'cleared' && configured), 'device_setting_receipt');
    result.configured = configured;
    if (configured && op.startsWith('weather')) Object.assign(result, {latitudeE4: data.readInt32LE(8), longitudeE4: data.readInt32LE(12)});
    if (configured && op.startsWith('clock')) Object.assign(result, {utcMinutes: data.readInt32LE(8), timeHost: data.subarray(16, data.indexOf(0, 16)).toString('latin1')});
    if (status === 'saved') need(Object.keys(result).filter(k => !['status', 'configured'].includes(k)).every(k => result[k] === input[k]), 'device_setting_mismatch');
  }
  need(encodeDeviceSetting(id, op, result, status).equals(data), 'device_setting_receipt');
  return result;
}
