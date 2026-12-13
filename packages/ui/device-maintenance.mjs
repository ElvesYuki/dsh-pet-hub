/** The live observation is advisory. Only the updater can authorize a write. */
export function releaseHint(live, update) {
  const target = update?.ota?.targetVersion;
  if (!live?.version || !target) return '';
  if (live.version === target) return '设备与本地升级包版本相同。';
  const parts = v => /^(\d+)\.(\d+)\.(\d+)(?:-|$)/.exec(v)?.slice(1).map(Number);
  const current = parts(live.version), next = parts(target);
  if (current && next) {
    const changed = current.findIndex((n,i) => n !== next[i]);
    if (changed >= 0 && current[changed] > next[changed]) return '本地升级包较旧，请更新发布清单。';
  }
  if (!update.ota.layout) return '旧发布包未声明存储布局，升级已锁定。';
  if (!live.layout) return '设备未报告存储布局，升级已锁定。';
  if (update.ota.layout !== live.layout) return '存储布局不匹配，禁止跨布局升级。';
  if (update.device && (update.device.version !== live.version || update.device.slot !== live.slot))
    return '设备已变化，请重新读取版本。';
  return '';
}

/** Desktop Connection supplies all observations and authorizes each operation. */
export function makeDeviceMaintenance(React, transport) {
  const {createElement: h, useState, useEffect, useRef} = React;
  const button = (label, disabled, action) => h('button', {type: 'button', className: 'pet-device-btn', disabled, onClick: action}, label);
  return function DeviceMaintenance({binding, live, blocked, readBlocked}) {
    const [release, setRelease] = useState(null), [clock, setClock] = useState(null);
    const [message, setMessage] = useState(''), [busy, setBusy] = useState(false);
    const [host, setHost] = useState(''), [offset, setOffset] = useState('');
    const current = useRef(null);
    useEffect(() => {
      const controller = new AbortController(), session = {signal: controller.signal, busy: false, epoch: 0};
      current.current = session;
      setClock(null); setMessage(''); setBusy(false); setRelease(null);
      let timer;
      async function poll() {
        const epoch = session.epoch;
        try {
          const next = await transport.firmware(null, session.signal);
          if (session.epoch === epoch && !session.signal.aborted) setRelease(old => old?.instanceId === next.instanceId &&
            old?.update?.revision > next.update?.revision ? old : next);
        } catch { if (session.epoch === epoch && !session.signal.aborted) setRelease(null); }
        if (!session.signal.aborted) timer = setTimeout(poll, 1500);
      }
      if (binding.firmwareAvailable) void poll();
      return () => { controller.abort(); clearTimeout(timer); };
    }, [binding.instanceId, binding.firmwareAvailable, binding.lanSettings]);

    async function command(kind, operation) {
      const session = current.current;
      const isFirmwareQuery = kind === 'firmware' && operation === 'query';
      const refresh = kind === 'firmware' && operation === 'refresh';
      if (!session || session.signal.aborted || session.busy || (!refresh && (isFirmwareQuery ? readBlocked : blocked))) return;
      session.busy = true; setBusy(true); setMessage('');
      try {
        if (kind === 'firmware') {
          session.epoch++;
          const next = await transport.firmware(refresh ? {operation} : {instanceId: release.instanceId, revision: release.update.revision, operation}, session.signal);
          if (!session.signal.aborted) {
            session.epoch++;
            setRelease(old => old?.instanceId === next.instanceId &&
              old?.update?.revision > next.update?.revision ? old : next);
            if (refresh && next.update) setMessage('已重新验证本地升级包，请重新读取设备版本。');
          }
        } else {
          const fresh = await transport.binding(session.signal);
          if (fresh.instanceId !== binding.instanceId || fresh.busy || !fresh.lanSettings) throw Error();
          const result = await transport.clock({operation, revision: fresh.revision, instanceId: fresh.instanceId,
            ...(operation === 'set' ? {timeHost: host.trim(), utcMinutes: Number(offset)} : {})}, session.signal);
          if (session.signal.aborted) return;
          const ok = result.status === (operation === 'info' ? 'ok' : 'saved');
          setClock(ok ? result : null);
          if (ok) {
            setHost(result.configured ? result.timeHost : '');
            setOffset(result.configured ? String(result.utcMinutes) : '');
          }
          setMessage(ok ? (operation === 'info' ? '已读取设备时钟设置。' : '设备已保存时钟设置。') :
            result.status === 'invalid' ? '请核对 NTP 主机和 UTC 偏移。' : '未确认时钟设置，请重新读取。');
        }
      } catch {
        if (!session.signal.aborted) {
          setMessage(refresh ? '暂时无法刷新，请先核对正在进行的升级。' : '请求未确认，请重新读取设备状态。');
          if (kind === 'clock') setClock(null);
        }
      } finally { session.busy = false; if (!session.signal.aborted) setBusy(false); }
    }

    const update = release?.update;
    const hint = releaseHint(live, update);
    const active = ['preparing', 'updating', 'reconnecting', 'querying'].includes(update?.phase);
    const disabled = blocked || busy || active;
    const firmwareLabel = {preparing: '正在核对升级文件', updating: '设备正在写入备用槽', reconnecting: '等待设备重连并核对版本',
      upgraded: '已核对升级后的设备与启动槽', unknown: '结果待核对。恢复网络或接上 USB 后，点击「读取版本」。', failed: '设备或发布文件未通过检查',
      querying: '正在读取绑定设备', blocked: '设备正在维护或版本不匹配'};
    return h('div', {className: 'pet-device-settings'},
      binding.firmwareAvailable || live ? h('section', {className: 'pet-device-panel', 'aria-label': '固件升级'},
        h('h4', {className: 'pet-device-section-title'}, '固件升级'),
        live ? h('div', null, h('p',null,'设备版本 · ' + live.version),
          live.layout ? h('p',{className:'pet-device-message'}, ({legacy:'原始布局',split:'分离存储',shared:'通用资源'})[live.layout] +
            ' · 单槽 ' + live.slotBytes / 1048576 + ' MiB') : null) : null,
        update ? h('div', null, h('p', null, '本地升级包 · ' + update.ota.targetVersion),
          !live && update.device ? h('p', null, '上次读取 ' + update.device.version) : null,
          update.ota.transport ? h('p', null, '升级通道 · ' + ({network: '局域网', usb: 'USB 数据线', usb_wifi: 'USB 发起，Wi-Fi 下载'}[update.ota.transport])) : null,
          hint ? h('p',{className:'pet-device-message'}, hint) : null,
          h('p', {role: 'status'}, ({object_rejected:'升级镜像与发布清单或目标设备不匹配。', layout_mismatch:'未确认相同的存储布局。', firmware_ineligible:'此版本不在升级清单。', low_power: '请接入 USB 电源，或将电量充至 20% 以上。',
            connect_usb: '局域网通道不可用，请接上已绑定圆屏的 USB 数据线。',
            rejected: '设备拒绝了升级镜像。', storage_failed: '设备写入备用槽失败。',
            device_busy: '设备正在维护，请稍后读取版本。', legacy_network_required: '此版本首次升级需要 USB 和已配置的局域网发布地址。'}[update.error]) ?? firmwareLabel[update.phase] ?? ({available: hint ? '' : '此设备可以升级。', current: hint ? '' : '设备与本地升级包版本相同。', layout_mismatch:hint ? '' : '存储布局未核对。', ineligible: '此版本不在升级清单',
            reconcile_required: '上一次升级待核对'}[update.upgradeAvailability] ?? (hint ? '' : '读取设备版本后，才能判断此包是否适用。'))),
          button('读取版本', readBlocked || busy || active, () => command('firmware', 'query')),
          button('升级固件', disabled || Boolean(hint) || update.upgradeAvailability !== 'available', () => command('firmware', 'upgrade'))) :
          h('p', null, release?.error === 'object_rejected' ? '升级镜像与发布清单或目标设备不匹配。' :
            release || !binding.firmwareAvailable ? '暂无可用的已验证发布包。' : '正在读取发布信息。'),
        binding.firmwareAvailable ? button('刷新升级包', busy || active || update?.upgradeAvailability === 'reconcile_required',
          () => command('firmware','refresh')) : null) : null,
      binding.lanSettings ? h('section', {className: 'pet-device-panel', 'aria-label': '网络时钟'},
        h('h4', {className: 'pet-device-section-title'}, '网络时钟'),
        h('label', {className: 'pet-device-input-label'}, 'NTP 主机', h('input', {className: 'pet-device-input', value: host, maxLength: 63,
          onChange: e => setHost(e.target.value)})),
        h('label', {className: 'pet-device-input-label'}, 'UTC 偏移（分钟）', h('input', {className: 'pet-device-input', type: 'number',
          value: offset, min: -720, max: 840, onChange: e => setOffset(e.target.value)})),
        button('读取时钟设置', disabled, () => command('clock', 'info')),
        button('保存时钟设置', disabled || !clock || !host.trim() || !offset || !Number.isInteger(Number(offset)) ||
          Number(offset) < -720 || Number(offset) > 840, () => command('clock', 'set'))) : null,
      message ? h('p', {role: 'status'}, message) : null);
  };
}
