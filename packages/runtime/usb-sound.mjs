/** Caller holds the verified BOOT descriptor. Never send an unchecked serial string. */
export async function exchangeUsbSound(session, input, signal, beforeWrite) {
  const exchange = (command, match, mutate = false) => session.exchangeDesktop(Buffer.from('SOUND ' + command + '\n'),
    {prefix:'@AUDIO ', signal, beforeWrite:mutate ? beforeWrite : undefined, allowTimeout:true,
      match:line => match(line.replace(/\r?\n$/, ''))});
  const read = () => exchange('LEVEL', line => {
    const level = /^@AUDIO LEVEL ([0-7])$/.exec(line);
    return level ? {status:'ok', value:{volume:Number(level[1])}} : line === '@AUDIO UNAVAILABLE' ? {status:'unavailable'} : null;
  });
  const current = await read();
  if (current?.status !== 'ok' || input.operation === 'info') return current ?? {status:'no_reply'};
  if (input.volume !== current.value.volume) return {status:'state_changed'};
  const cmd = {mute:'OFF', enable:'ON', listen:'PREVIEW'}[input.operation];
  if (!cmd || (cmd === 'PREVIEW' && !input.volume)) return {status:'invalid'};
  const reply = await exchange(cmd, line => /^@AUDIO (QUEUED|ENABLED|MUTED|UNAVAILABLE|BUSY)$/.exec(line)?.[1], true);
  if (reply === 'BUSY') return {status:'busy'};
  if (reply === 'UNAVAILABLE') return {status:'unavailable'};
  if (cmd === 'PREVIEW') return reply === 'QUEUED' ? {...current,status:'queued'} : {status:'unknown'};
  if (reply !== (cmd === 'ON' ? 'ENABLED' : 'MUTED')) return {status:'unknown'};
  const after = await read();
  return after?.status === 'ok' && (after.value.volume > 0) === (cmd === 'ON') ?
    {...after,status:'saved'} : {status:'unknown'};
}
