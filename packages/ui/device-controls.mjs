export function resourceFileError(kind, size) {
  if (!size || size > 520192) return '文件需为 1 B 至 508 KiB。';
  if (kind === 1 && size % 67) return '音乐文件长度必须是 67 字节的整数倍。';
}

const categories = ['动画','音乐','音效','图片','图标','字体','主题','数据'];
const controlGroups = {
  sound: ['声音', 1], display: ['日夜显示', 2], sleep: ['自动息屏', 4], wake: ['唤醒方式', 8],
  music: ['音乐播放', 16], toys: ['鱼缸与陀螺', 32], resources: ['设备资源', 64],
};
const guidance = {
  display:'在圆屏的「设置 → 显示」调整日夜亮度、夜览和深色模式。',
  sleep:'在圆屏显示设置中选择低亮常显或定时息屏。',
  wake:'远程调整触摸和拿起唤醒需要固件提供相关设置。',
  music:'在圆屏「音乐」中切歌、播放或暂停。',
  toys:'进入鱼缸或陀螺后，长按画面并横滑选择主题。',
  resources:'需要圆屏报告资源目录和剩余空间。当前无法读取实时库存。',
};
const messages = {ok:'已读取', saved:'设备已确认', queued:'试听已排队', busy:'设备忙，请稍后再试。',
  duplicate_or_full:'资源已存在或目录已满。更新请先选中对应资源。',
  state_changed:'设备状态已变化，请重新读取。', storage_failed:'设备未能保存，请重新读取。',
  invalid:'参数无效或资源受保护。', unknown:'结果未确认，请重新读取，勿重复操作。',
  no_reply:'未收到回复，请检查 USB 连接。', unavailable:'设备不可用，请检查连接或固件支持。'};
const fileSize = bytes => bytes < 1024 ? bytes + ' B' : (bytes / 1024).toFixed(1) + ' KiB';
const formatTime = n => [Math.floor(n / 4), (n % 4) * 15].map(v => String(v).padStart(2,'0')).join(':');

/** Read before editing. New observations replace drafts only after explicit requests. */
export function makeDeviceControls(React, transport) {
  const {createElement:h, useState, useRef, useEffect} = React;
  const stack = 'pet-device-stack';
  return function DeviceControls({group, binding, features, blocked, tcp}) {
    const [reply, setReply] = useState(null), [busy, setBusy] = useState(false);
    const [draft, setDraft] = useState(null), [notice, setNotice] = useState('');
    const pending = useRef(null);
    useEffect(() => () => pending.current?.abort(), []);
    const [title, bit] = controlGroups[group], remote = tcp && Boolean(features & bit);
    const usb = group === 'sound' && !remote;
    const disabled = busy || blocked;
    const value = reply?.value;
    const read = (index = 0) => run('info', group === 'resources' ? {index} : {});
    async function run(operation, extra = {}, file) {
      if (pending.current || disabled || (!remote && !usb)) return;
      const controller = new AbortController();
      const {signal} = controller;
      pending.current = controller;
      setBusy(true);
      setNotice('');
      let next;
      try {
        const fresh = await transport.binding(signal);
        if (fresh.instanceId !== binding.instanceId || fresh.busy || fresh.phase !== 'bound') next = {status:'state_changed'};
        else {
          const input = {operation, instanceId:fresh.instanceId, revision:fresh.revision, ...extra};
          if (!usb) input.group = group;
          if (operation !== 'info') {
            if (usb) input.volume = value.volume;
            else input.generation = reply.generation;
          }
          next = await transport.command(usb ? 'sound' : 'panel', input, signal, file);
        }
      } catch { next = {status:operation === 'info' ? 'unavailable' : 'unknown'}; }
      finally { pending.current = null; }
      if (signal.aborted) return;
      setBusy(false);
      if (next.local || next.status === 'duplicate_or_full') return setNotice(messages[next.status]);
      setReply(next);
      setDraft(next.value ?? null);
      setNotice(messages[next.status] ?? messages.unavailable);
    }
    function button(label, fn, stop = false) {
      return h('button', {type:'button', className:'pet-device-btn', disabled:disabled || stop, onClick:fn}, label);
    }
    const row = (...children) => h('div', {className:'pet-device-actions'}, ...children);
    const text = message => h('p', {className:'pet-device-message'}, message);
    function field(key, label, choices, min = 1, max = 100, suffix = '%') {
      const props = {value:draft[key], disabled, className:'pet-device-input',
        onChange:e => setDraft({...draft, [key]:Number(e.target.value)})};
      return h('label', {className:'pet-device-input-label'}, choices ? label : label + ' · ' + draft[key] + suffix,
        choices ? h('select', props, ...choices.map((choice,i) => h('option', {key:i, value:choice.value ?? i}, choice.name ?? choice))) :
          h('input', {...props, type:'range', min, max}));
    }
    function editors() {
      const mode = ['关闭','开启','跟随夜间'], times = Array.from({length:96}, (_,i) => formatTime(i));
      if (group === 'sound') return field('volume','音量',null,0,7,' 档');
      if (group === 'sleep') return field('minutes','无操作时', [0,30,60,120].map(n => ({value:n,name:n ? n + ' 分钟后息屏' : '低亮常显'})));
      if (group === 'wake') return row(field('touch','触摸',mode.slice(0,2)), field('lift','拿起',mode.slice(0,2)));
      if (group === 'toys') return row(field('aquarium','鱼缸',['主题一','主题二','主题三','主题四']),
        field('spinner','陀螺',['主题一','主题二','主题三']));
      return h('div', {className:'pet-device-fields'},
        field('day','日间亮度'), field('night','夜间亮度'), field('automatic','自动切换',mode.slice(0,2)),
        field('start','夜间开始',times), field('end','夜间结束',times), field('shift','夜览',mode),
        field('warmth','暖色强度',null,0), field('dark','深色',mode));
    }
    function resources() {
      const {item, count, free, index} = value, write = Boolean(features & 128);
      const mutable = write && item && item.kind && !item.locked;
      return h('div', {className:stack},
        text('目录 ' + count + ' / 512 · 可用 ' + fileSize(free)),
        h('progress',{max:512,value:count,'aria-label':'目录占用',style:{width:'100%'}}),
        count > 1 ? h('form',{className:'pet-device-actions', onSubmit:event=>{
          event.preventDefault();
          void read(Number(new FormData(event.currentTarget).get('page'))-1);
        }}, h('label',{className:'pet-device-input-label'},'目录序号',h('input',{name:'page',type:'number',
          className:'pet-device-input',key:index,min:1,max:count,defaultValue:index+1,required:true,disabled})),
          h('button',{className:'pet-device-btn',type:'submit',disabled},'跳转')) : null,
        item ? h('div', {className:stack},
          h('strong', null, categories[item.kind] + ' #' + item.number + ' · 版本 ' + item.version + ' · ' +
            fileSize(item.bytes) + (item.locked ? ' · 受保护' : '')),
          h('details', null, h('summary', null, 'SHA-256'), h('code', {style:{overflowWrap:'anywhere'}}, item.sha256)),
          row(button('上一项', () => read(index-1), !index), (index+1) + ' / ' + count,
            button('下一项', () => read(index+1), index+1 >= count)),
          mutable ? h('details', {key:reply.generation + '/' + index},
            h('summary', null, '移除此项'), button('确认移除 ' + categories[item.kind] + ' #' + item.number,
              () => run('remove',{kind:item.kind, number:item.number, version:item.version}))) : null) : null,
        mutable && item.version < 4294967295 ? upload(item) : null,
        write ? (count < 512 ? upload() : text('目录已满，仍可更新未受保护的资源。')) : text('设备只开放了目录读取。'));
    }
    function upload(selected) {
      const label = selected ? '更新选中项' : '新增资源';
      const previous = selected?.version ?? 0;
      return h('details',{key:label+'/'+reply.generation+'/'+value.index},
        h('summary',null,label),
        h('form', {className:stack, onSubmit:event => {
          event.preventDefault();
          const data = new FormData(event.currentTarget);
          const file = data.get('asset');
          const kind = selected?.kind ?? Number(data.get('kind'));
          const number = selected?.number ?? Number(data.get('number'));
          const version = Number(data.get('version'));
          const error = resourceFileError(kind, file.size);
          if (error) return setNotice(error);
          if (!selected && value.item?.kind === kind && value.item.number === number)
            return setNotice('编号已存在，请使用「更新选中项」或更换编号。');
          if (version <= previous) return setNotice('新版本必须高于当前版本。');
          void run('install', {kind,number,version,previous}, file);
        }},
        text(selected ? categories[selected.kind] + ' #' + selected.number + ' · 当前版本 ' + previous :
          '只新增，不覆盖同编号资源。更新前请选中原条目。'),
        text('仅导入已获授权的设备文件，最大 508 KiB。音乐须为 67 字节对齐的 IMA 块。'),
        h('div',{className:'pet-device-fields'},
          selected ? null : h('label',{className:'pet-device-input-label'},'类型',h('select',{name:'kind',className:'pet-device-input',disabled},
            ...categories.slice(1).map((name,i) => h('option',{key:name,value:i+1},name)))),
          selected ? null : h('label',{className:'pet-device-input-label'},'编号',
            h('input',{className:'pet-device-input',name:'number',disabled,type:'number',min:0,max:65534,required:true})),
          h('label',{className:'pet-device-input-label'},'新版本',
            h('input',{className:'pet-device-input',name:'version',disabled,type:'number',min:previous+1,max:4294967295,required:true}))),
        h('input',{type:'file', name:'asset', style:{maxWidth:'100%'}, disabled, required:true}),
        h('button',{type:'submit', className:'pet-device-btn',disabled},label)));
    }
    function controls() {
      if (!value || !draft) return null;
      if (group === 'resources') return resources();
      if (group === 'music') return row('曲目 ' + (value.track+1) + (value.playing ? ' · 播放中' : ' · 已暂停'),
        button('上一首',()=>run('previous')), button(value.playing ? '暂停' : '播放',()=>run(value.playing ? 'pause' : 'play')),
        button('下一首',()=>run('next')));
      if (usb) return row('音量 ' + value.volume + ' / 7', button(value.volume ? '静音' : '恢复声音',
        () => run(value.volume ? 'mute' : 'enable')), button('试听',()=>run('listen'), !value.volume));
      const conflict = group === 'display' && draft.start === draft.end;
      const changed = Object.keys(value).some(key => draft[key] !== value[key]);
      return h('div',{className:stack}, editors(), conflict ? text('开始和结束时间不能相同。') : null,
        row(button('保存'+title,()=>run('set',{value:draft}), conflict || !changed),
          group === 'sound' ? button('试听',()=>run('listen'), changed || !value.volume) : null));
    }
    return h('section',{className:'pet-device-panel','aria-label':title},
      h('div',{className:'pet-device-head'},h('h4',{className:'pet-device-section-title'},title),
        remote || usb ? button(busy ? '处理中…' : usb ? '通过 USB 读取' : '读取'+title,()=>read()) : null),
      remote || usb ? h('div',{className:stack}, usb ? text('请连接 USB 数据线。音量档位可用圆屏实体键调节。') : null,
        controls(), notice ? h('p',{role:'status',className:'pet-device-message'}, notice) : null) :
        text((tcp ? '固件未开放远程控制。' : '需要圆屏通过 TCP 在线。') + guidance[group]));
  };
}
