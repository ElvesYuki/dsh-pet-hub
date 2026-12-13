import test from 'node:test';
import assert from 'node:assert/strict';
import {routeFirmware} from '../packages/runtime/firmware-route.mjs';
import {encodeFirmwareRecord} from '../packages/runtime/firmware-wire.mjs';

const shared = {layout:'shared', format:3, slotBytes:3145728};
for (const [name, layout, bytes, accepted] of [
  ['legacy ceiling', {}, 2097152, true],
  ['unreported layout above 2 MiB', {}, 2101248, false],
  ['shared above 2 MiB', shared, 2101248, true],
  ['shared ceiling', shared, 3145728, true],
  ['shared overflow', shared, 3149824, false],
  ['shared misalignment', shared, 2101249, false],
]) test('LAN OTA offer preflight '+name, async () => {
  const calls=[];
  const peer={address:'127.0.0.1',boot:'1',async send(op,offer) {
    calls.push('send');
    assert.equal(encodeFirmwareRecord(2,op,offer).readUInt32LE(32),bytes);
    return {status:'local_busy'};
  }};
  const device={...layout,version:'a',battery:{usbPower:true}};
  const intent={pending:()=>false,begin(){calls.push('begin');},attempt:()=>({}),terminal(){calls.push('terminal');}};
  let state;
  await routeFirmware('upgrade',{
    config:{firmware:{...layout,bytes,fromVersions:['a'],sha256:'ab'.repeat(32)},lan:()=>({device,peer}),intent},
    jobState:{},signal:new AbortController().signal,set:v=>{state=v;},setOta(){},readImage:async()=>Buffer.alloc(0),
    publish:async()=>({port:1234,activate(){calls.push('activate');},close(){calls.push('close');}}),
  });
  assert.deepEqual(calls,accepted?['begin','activate','send','terminal','close']:['close']);
  assert.equal(state.error,accepted?'device_busy':'object_rejected');
});
