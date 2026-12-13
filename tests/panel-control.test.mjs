import test from 'node:test';
import assert from 'node:assert/strict';
import {createHash, generateKeyPairSync, sign} from 'node:crypto';
import {mkdtempSync, rmSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {loadTrustedRelease} from '../packages/runtime/firmware-release.mjs';
import {releaseDescriptor} from '../packages/runtime/device-update.mjs';
import {encodeFirmwareRecord} from '../packages/runtime/firmware-wire.mjs';
import {deviceLayouts, layoutMatches} from '../packages/runtime/device-layout.mjs';
import {decodeManagedStatus} from '../packages/runtime/device-status-wire.mjs';
import {decodeUsbStatusBody} from '../packages/runtime/usb-status-wire.mjs';
import {exchangeUsbSound} from '../packages/runtime/usb-sound.mjs';
import {openTaskSelection} from '../packages/runtime/task-source-selection.mjs';
import {encodePanel, decodePanel, validatePanel, createPanelExchange, supportsPanel, decodeResourceBody} from '../packages/runtime/panel-control.mjs';
import {releaseHint} from '../packages/ui/device-maintenance.mjs';
import {renderDesktopDevice} from '../packages/ui/device-settings-view.mjs';

function directory(t) {
  const dir = mkdtempSync(join(tmpdir(),'panel-control-'));
  t.after(()=>rmSync(dir,{force:true,recursive:true}));
  return dir;
}
const shared = {layout:'shared',slotBytes:3145728,format:3};
const split = {...shared, layout:'split',format:2};
const legacy = {layout:'legacy',slotBytes:2097152,format:1};
const hash = b => createHash('sha256').update(b).digest('hex');

test('signed manifests and offers enforce three layout tuples, image project and aligned boundaries',async t=>{
  const dir=directory(t), pair=generateKeyPairSync('ed25519');
  const source={manifest:join(dir,'manifest'),signature:join(dir,'signature'),image:join(dir,'image'),
    trustKey:join(dir,'public'),trustKeySha256:hash(pair.publicKey.export({type:'spki',format:'der'}))};
  writeFileSync(source.trustKey,pair.publicKey.export({type:'spki',format:'pem'}));
  for (const tuple of [shared, split, legacy]) {
    const image = Buffer.alloc(tuple.slotBytes);
    image[0]=0xe9; image.writeUInt32LE(0xabcd5432,32); image.write('0.4.1',48);
    image.write(deviceLayouts[tuple.layout].project,80);
    image[image.length-4096]=0xe7; image[image.length-4095]=2;
    const data={schema:2,product:'round-pet-175c-en-vp8',version:'0.4.1',fromVersions:['0.4.0'],...tuple,bytes:image.length};
    async function load(patch={}) {
      const manifest=Buffer.from(JSON.stringify({...data,sha256:hash(image),...patch}));
      writeFileSync(source.image,image); writeFileSync(source.manifest,manifest);
      writeFileSync(source.signature,sign(null,manifest,pair.privateKey));
      return loadTrustedRelease(source);
    }
    const release=await load();
    assert.equal(release.layout,tuple.layout);
    for (const other of [shared,split,legacy,{}]) assert.equal(layoutMatches(other,release),other===tuple);
    const offer={...release,job:'a'.repeat(32),address:'127.0.0.1',port:1};
    assert.equal(encodeFirmwareRecord(1,'firmware-start',offer).readUInt32LE(32),image.length);
    for(const bytes of [image.length+4096,image.length-1]) {
      assert.throws(()=>releaseDescriptor({...release,bytes}));
      assert.throws(()=>encodeFirmwareRecord(1,'firmware-start',{...offer,bytes}));
    }
    assert.equal(await load({format:0}),undefined);
    image[80] ^= 1;
    assert.equal(await load(),undefined);
    await assert.rejects(loadTrustedRelease(source,{reportImageErrors:true}),/firmware_image_target/);
  }
  assert.equal(layoutMatches({}, {requireLayout:true}),false);
  assert.match(releaseHint({version:'0.3.30-battery-usb-pair-test'},{ota:{targetVersion:'0.1.63-battery-usb-pair-test'}}),/较旧/);
});

test('layout status USB decoding and capability rejection',()=>{
  const b=Buffer.concat([Buffer.from([3,0,0,5,0,3,3,3,255]),Buffer.from('0.4.1')]);
  const device=decodeManagedStatus(b);
  assert.deepEqual(decodeUsbStatusBody(b.toString('base64')),device);
  for(const i of [0,1,4,5,6,7]) {
    const invalid=Buffer.from(b);invalid[i]=9;
    assert.throws(()=>decodeManagedStatus(invalid));
  }
  assert.ok(supportsPanel(device,{group:'resources',operation:'remove'}));
  for(const patch of [{busy:true},{selected:true},{features:64},{features:0}])
    assert.equal(supportsPanel({...device,...patch},{group:'resources',operation:'remove'}),false);
});

const selector={instanceId:'fixture', revision:'1'};
test('display, audio, wake, sleep and toy edits match all persisted fields and reject extra bytes',()=>{
  for(const [group,value] of Object.entries({sound:{volume:7},display:{day:100,night:20,automatic:1,start:88,end:28,warmth:50,shift:0,dark:2},
    sleep:{minutes:30},wake:{touch:1,lift:0},toys:{aquarium:3,spinner:2}})) {
    const input={...selector,group,value,operation:'set',generation:6};
    validatePanel(input);
    const wire=encodePanel(4,input);
    wire[5]=2;wire[8]=7;
    assert.deepEqual(decodePanel(wire,4,input),{status:'saved',generation:7,value});
    for(const i of [0,4,5,6,7,12,79]) {
      const bad=Buffer.from(wire);bad[i]^=1;
      assert.throws(()=>decodePanel(bad,4,input));
    }
    assert.throws(()=>validatePanel({...input,extra:true}));
    assert.throws(()=>validatePanel({...input,value:{...value,[Object.keys(value)[0]]:255}}));
  }
  const play={...selector,group:'music',operation:'play',generation:1};
  validatePanel(play);
  const data=encodePanel(1,play);data[5]=2;
  assert.throws(()=>decodePanel(data,1,play));
  data[13]=1;
  assert.equal(decodePanel(data,1,play).value.playing,1);
});

test('panel writes require a matching read in this connection, lost reply prevents replay',async()=>{
  const exchange=createPanelExchange(), signal=new AbortController().signal;
  const read={...selector,group:'sound',operation:'info'};
  const set={...read,operation:'set',value:{volume:5},generation:2};
  const target=Object.assign(async (_,input)=>input.operation==='info' ?
    {status:'ok',generation:2,value:{volume:1}} : {status:'saved',generation:3,value:set.value},{supports:()=>true});
  const run=(input,valid=true)=>exchange(target,input,signal,()=>valid);
  assert.equal((await run(set)).status,'state_changed');
  await run(read);
  assert.equal((await run(set,false)).status,'unknown');
  assert.equal((await run(set)).status,'state_changed');
  await run(read);
  assert.equal((await run(set)).status,'saved');
});

test('resource import is bounded and delete cannot remove a locked catalog entry',async()=>{
  const info={...selector,group:'resources',operation:'info',index:0};
  const install={...selector,group:'resources',operation:'install',previous:0,kind:3,number:4,version:1,generation:3};
  const meta=Buffer.from(JSON.stringify(install)), length=Buffer.alloc(2);
  length.writeUInt16BE(meta.length);
  const body=Buffer.concat([length,meta,Buffer.from('test')]);
  const request=decodeResourceBody(body);
  const encoded=encodePanel(9,{...request,port:1200});
  assert.equal(encoded.toString('hex',24,56),hash('test'));
  assert.throws(()=>decodeResourceBody(Buffer.concat([body,Buffer.alloc(520192)])));
  const record=encodePanel(5,info);
  record[5]=1; record[8]=3; record[14]=1; record[20]=3; record[21]=1;
  record[22]=4;record[24]=1;record[28]=4;record.fill(9,32,64);
  const target=Object.assign(async()=>decodePanel(record,5,info),{supports:()=>true});
  const exchange=createPanelExchange(),signal=new AbortController().signal;
  assert.equal((await exchange(target,info,signal,()=>true)).value.item.locked,1);
  assert.equal((await exchange(target,{...install,operation:'remove'},signal,()=>true)).status,'invalid');
});

test('USB mute checks the old level before mutation and reads it back',async()=>{
  const replies=['LEVEL 5','MUTED','LEVEL 0','LEVEL 0','LEVEL 5','QUEUED'];
  const writes=[];
  const session={exchangeDesktop(data,{match,beforeWrite}) {
    beforeWrite?.();writes.push(data.toString().trim());return match('@AUDIO '+replies.shift()+'\r\n');
  }};
  const send=operation=>exchangeUsbSound(session,{operation,volume:5},new AbortController().signal,()=>{});
  assert.deepEqual(await send('mute'),{status:'saved',value:{volume:0}});
  assert.equal((await send('mute')).status,'state_changed');
  assert.equal((await send('listen')).status,'queued');
  assert.deepEqual(writes,['SOUND LEVEL','SOUND OFF','SOUND LEVEL','SOUND LEVEL','SOUND LEVEL','SOUND PREVIEW']);
});

test('manual animation is one-shot and does not accept old session or sequence evidence',async t=>{
  let current, calls=0;
  const target={canPreview:()=>true, play(role,action,ttl){
    assert.deepEqual([role,action,ttl],[0,41,1500]);calls++;
    current={sequence:1,action,phase:'accepted'};return true;
  }, currentPlayback:()=>current};
  let link=target;
  const owner=openTaskSelection({directory:directory(t),defaults:{source:'off',sessionId:''},readers:{},lan:{actionTarget:()=>link}});
  t.after(()=>owner.close());
  const {instance,revision,preview}=owner.view();
  const cmd={instance,revision,ticket:preview.ticket,action:41};
  assert.throws(()=>owner.preview({...cmd,action:4}));
  assert.equal(owner.preview(cmd).preview.receipt.phase,'accepted');
  assert.throws(()=>owner.preview(cmd));
  current.phase='presented';current.firstFrameMs=90;
  assert.equal(owner.view().preview.receipt.firstFrameMs,90);
  current.sequence=2;
  assert.equal(owner.view().preview.receipt,null);
  const ticket=owner.view().preview.ticket;
  link={...target};
  assert.throws(()=>owner.preview({...cmd,ticket}));
  assert.equal(calls,1);
});

test('navigation preserves mounted controls and shows one category at a time',()=>{
  const h=(tag,props,...children)=>({tag,...props,children});
  const page=renderDesktopDevice(h,{card:{},controls:g=>g,chooseTab(){},motion:'actions',maintenance:'upgrade',tab:'资源'});
  const groups=page.children.filter(c=>c?.hidden!==undefined);
  assert.deepEqual(groups.map(c=>c.key),['联动','设备','娱乐','资源','系统']);
  assert.deepEqual(groups.filter(c=>!c.hidden).map(c=>c.children),[['resources']]);
});

test('shared draft vectors pin little endian offsets and resource digests',async()=>{
  const {readFileSync}=await import('node:fs');
  const vectors=JSON.parse(readFileSync(new URL('../docs/protocol/vectors/device-management.json',import.meta.url)));
  assert.deepEqual(decodeManagedStatus(Buffer.from(vectors.status,'hex')),decodeUsbStatusBody(vectors.usb));
  const input={group:'display',operation:'set',generation:3,value:{day:100,night:25,automatic:1,start:88,end:28,warmth:50,shift:0,dark:0}};
  assert.equal(encodePanel(9,input).toString('hex'),vectors.display);
  assert.equal(decodePanel(Buffer.from(vectors.saved,'hex'),9,input).generation,4);
  assert.equal(encodePanel(10,{group:'resources',operation:'info',index:0}).toString('hex'),vectors.catalog);
  assert.equal(encodePanel(11,{group:'resources',operation:'install',generation:5,kind:3,number:7,version:9,previous:8,
    port:1234,file:Buffer.from('test')}).toString('hex'),vectors.install);
});

test('resource pull serves exactly once on loopback and exits on unknown receipt',async()=>{
  const {publishObject}=await import('../packages/runtime/device-update.mjs');
  const {sendPanel}=await import('../packages/runtime/panel-control.mjs');
  let url;
  const file=Buffer.from('synthetic data');
  const target=Object.assign(async(op,input)=>{
    assert.equal(op,'panel');
    url='http://127.0.0.1:'+input.port+'/resource.bin';
    assert.equal((await fetch(url,{headers:{Range:'bytes=0-'}})).status,404);
    assert.deepEqual(Buffer.from(await (await fetch(url)).arrayBuffer()),file);
    assert.equal((await fetch(url)).status,404);
    return {status:'unknown'};
  }, {address:'192.168.1.2',peerAddress:'192.168.1.3'});
  const result=await sendPanel(target,{operation:'install',file},AbortSignal.timeout(5000),
    (bytes,config,path,signal)=>publishObject(bytes,{address:'127.0.0.1',peerAddress:'127.0.0.1'},path,signal));
  assert.equal(result.status,'unknown');
  await assert.rejects(fetch(url));
});

test('management routes recheck desktop admission and reject spoofed arguments',async t=>{
  const {registerEnrollmentRoutes}=await import('../apps/dsh-plugin/enrollment-routes.mjs');
  const routes=new Map(),calls=[];
  const ctx={connection:{fetch:{register(spec){routes.set(spec.path,spec.fetch);return ()=>routes.delete(spec.path);}}}};
  const command=input=>{calls.push(input);return {status:'ok'};};
  const close=registerEnrollmentRoutes(ctx,{transport:'desktop-rc3-connection',authorize:()=>true,
    owner:{status:assert.fail,command:assert.fail,close(){},sound:command,panel:command,firmwareStatus:assert.fail,firmwareCommand:command}});
  t.after(close);
  function post(route,body,headers={}) {
    const path='/api/pet-hub-enrollment/'+route;
    return routes.get(path)(new Request('http://dsh.internal'+path,{method:'POST',body:JSON.stringify(body),
      headers:{'Content-Type':'application/json','X-Pet-Hub':'1',...headers}}));
  }
  const input={instanceId:'11111111-1111-1111-1111-111111111111',revision:'1',operation:'info'};
  assert.equal((await post('sound',input)).status,200);
  assert.equal((await post('sound',{...input,volume:0})).status,400);
  assert.equal((await post('panel',{...input,group:'sleep'})).status,200);
  assert.equal((await post('sound',{...input,operation:'OFF'})).status,400);
  assert.equal((await post('sound',input,{origin:'https://example.com'})).status,403);
  assert.equal((await post('panel',{...input,group:'wake',operation:'set',value:{lift:1}})).status,400);
  assert.equal((await post('firmware',{operation:'refresh',path:'bogus'})).status,400);
  assert.equal((await post('firmware',{operation:'refresh'})).status,200);
  assert.equal(calls.length,3);
});

test('resource framing, music validation and cross-page create vs replace', async()=>{
  const {resourceFileError}=await import('../packages/ui/device-controls.mjs');
  assert.match(resourceFileError(1,68),/67/);
  assert.equal(resourceFileError(1,134),undefined);
  assert.equal(resourceFileError(3,68),undefined);
  for (const n of [0,1]) assert.throws(()=>decodeResourceBody(Buffer.alloc(n)),/invalid_message/);
  const exchange=createPanelExchange(), signal=new AbortController().signal;
  const info={group:'resources',operation:'info',index:0};
  const install={group:'resources',operation:'install',previous:0,generation:5,kind:2,number:4,version:4};
  let writes=0;
  const target=Object.assign(async(_,input)=>{
    if (input.operation==='info') return {status:'ok',generation:5,value:{count:2,
      item:{kind:2,number:4+input.index,version:2,locked:input.index}}};
    writes++;
    return {status:'saved'};
  },{supports:()=>true});
  const run=input=>exchange(target,input,signal,()=>true);
  await run(info);
  await run({...info,index:1});
  assert.equal((await run(install)).status,'duplicate_or_full');
  assert.equal((await run({...install,previous:2})).status,'state_changed');
  assert.equal((await run({...install,previous:2,number:5})).status,'invalid');
  assert.equal(writes,0);
  await run(info);
  const remove={group:'resources',operation:'remove',generation:5,kind:2,number:4,version:2};
  assert.equal((await run({...remove,version:1})).status,'invalid');
  assert.equal((await run(remove)).status,'saved');
  assert.equal((await run(remove)).status,'state_changed');
  assert.equal(writes,1);
});

test('explicit release refresh retries failure, serializes verification and fences active jobs',async()=>{
  const {manageDesktopRelease}=await import('../apps/dsh-plugin/enrollment-host.mjs');
  const {firmwareError}=await import('../packages/runtime/firmware-route.mjs');
  assert.equal(firmwareError(Error('device_object')),'object_rejected');
  assert.equal(firmwareError(Error('firmware_image_target')),'object_rejected');
  assert.equal(firmwareError(Error('other')),'io_or_unsupported');
  let loads=0, closed=0, locked=false;
  const gate=Promise.withResolvers();
  const manager=manageDesktopRelease(async()=>{
    const id=++loads;
    if (id===1) throw Error('missing');
    if (id===3) await gate.promise;
    if (id===4) throw Error('firmware_image_target');
    return {canRefresh:()=>!locked,status:()=>({instanceId:id}),command:assert.fail,close(){closed++}};
  });
  const command=operation=>manager.firmwareCommand({operation},{signal:new AbortController().signal});
  assert.equal((await manager.firmwareStatus()).update,null);
  assert.equal((await manager.firmwareStatus()).error,'release_unavailable');
  assert.equal(loads,1);
  assert.equal((await command('refresh')).instanceId,2);
  locked=true;
  await assert.rejects(command('refresh'));
  assert.equal(closed,0);
  locked=false;
  const pending=Promise.all([command('refresh'),command('refresh'),manager.firmwareStatus()]);
  await assert.rejects(command('upgrade'));
  gate.resolve();
  assert.deepEqual((await pending).map(r=>r.instanceId),[3,3,3]);
  assert.equal(closed,1);
  assert.equal((await command('refresh')).error,'object_rejected');
  await assert.rejects(command('upgrade'));
  assert.equal(closed,2);
  await manager.close();
  await assert.rejects(command('refresh'));
});
