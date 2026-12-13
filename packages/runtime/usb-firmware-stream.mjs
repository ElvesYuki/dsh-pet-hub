import {randomBytes} from 'node:crypto';
import {setTimeout as delay} from 'node:timers/promises';
import {firmwareResults} from './firmware-wire.mjs';
import {serialLines} from './serial-lines.mjs';

const ticket = () => randomBytes(16).toString('hex');

async function* replies(tty, signal) {
  for (;;) {
    signal.throwIfAborted();
    for (const line of await tty.read() ?? []) yield line;
    await delay(3, undefined, {signal});
  }
}

/** Query a single job without writing flash. A stale or missing reply cannot unlock a retry. */
export async function queryUsbFirmware(io, job, signal) {
  const tty = serialLines(io, '@FW ' + job + ' ');
  await tty.write('FW INFO ' + job + '\n', signal);
  for await (const line of replies(tty, signal)) {
    const match = /^STATE ([1-8])$/.exec(line);
    if (match) return firmwareResults[Number(match[1])];
  }
}

/** Check support before reserving a write. All bytes then travel over the verified descriptor. */
export async function streamUsbFirmware(io, data, release, beforeWrite, progress, signal) {
  const job = ticket(), tty = serialLines(io, '@FW ' + job + ' ');
  const probe = AbortSignal.any([signal, AbortSignal.timeout(2500)]);
  await tty.write('FW CAP ' + job + '\n', probe);
  for await (const line of replies(tty, probe)) if (line === 'CAP 1') break;
  signal.throwIfAborted();
  beforeWrite(job);
  await tty.write(`FW BEGIN ${job} ${data.length} ${release.sha256}\n`, signal);
  let offset = 0, running = false;
  for await (const line of replies(tty, signal)) {
    const state = /^STATE ([1-8])$/.exec(line);
    if (state) {
      const status = firmwareResults[Number(state[1])];
      if (status === 'running' && !running) { running = true; progress(); continue; }
      if (status === 'selected' && offset !== data.length) throw Error('firmware_receipt');
      return {job, status};
    }
    if (!running || offset >= data.length || line !== 'NEXT ' + offset) throw Error('firmware_offset');
    const chunk = data.subarray(offset, offset + 144);
    await tty.write(`FW DATA ${job} ${offset} ${chunk.toString('hex')}\n`, signal);
    offset += chunk.length;
  }
}
