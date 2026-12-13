const taskSourceLabels = {off: '关闭', dsh: 'DSH（本机）', codex: 'Codex（本机）', pet: 'DSH pet（兼容）'};
const taskStateLabels = {thinking: '思考', working: '工作中', result: '整理', waiting: '等待输入', success: '已完成', error: '出错'};

const motionNames = {1: '思考', 2: '工作', 3: '完成', 41: '等待输入', 42: '出错', 43: '整理'};
const playbackLabels = {sent: '已发送', accepted: '圆屏已受理', presented: '首帧已显示',
  missing: '圆屏缺少素材', expired: '已超期', superseded: '已被后续动作替换', cancelled: '已取消'};

function playbackText(receipt) {
  if (!receipt || !motionNames[receipt.action] || !playbackLabels[receipt.phase]) return null;
  const elapsed = receipt.phase === 'presented' && Number.isSafeInteger(receipt.firstFrameMs)
    ? `（${receipt.firstFrameMs} ms）` : '';
  return `最近联动 · ${motionNames[receipt.action]} · ${playbackLabels[receipt.phase]}${elapsed}`;
}

export function makeTaskSourceSettings(React, transport) {
  const {createElement: h, useEffect, useRef, useState} = React;

  function SourceForm({view, busy, save}) {
    const [source, setSource] = useState(view.source), [sessionId, setSession] = useState(view.sessionId);
    const [scope, setScope] = useState(view.scope ?? 'single');
    const available = view.available;
    const options = ['off', 'dsh', 'codex', ...(available.includes('pet') || view.source === 'pet' ? ['pet'] : [])];
    const off = source === 'off';
    const all = scope === 'all';
    const canAggregate = view.aggregateSources?.includes(source);
    const nextSession = off || all ? '' : sessionId.trim();
    const custom = view.triggers?.available.filter(phase => view.actions?.mapping[phase] !== undefined) ?? [];
    const pending = custom.filter(phase => !view.actions.confirmed.includes(view.actions.mapping[phase])).length;
    const summary = custom.length ? '已自定义 ' + custom.length + ' 项' + (pending ? ' · ' + pending + ' 项待确认' : '') : '全部默认';
    const savedChoice = source === view.source && nextSession === view.sessionId && scope === (view.scope ?? 'single');
    return h(React.Fragment, null, h('form', {className: 'pet-device-stack pet-device-choice', onSubmit: event => {
      event.preventDefault();
      void save({instance: view.instance, revision: view.revision, source, sessionId: nextSession, ...(all ? {scope} : {})});
    }},
    h('label', {className: 'pet-device-input-label'}, '状态来源',
      h('select', {value: source, disabled: busy, className: 'pet-device-input', onChange: event => {
        const next = event.target.value;
        setSource(next);
        setSession(next === view.source ? view.sessionId : '');
        setScope(next === view.source ? view.scope ?? 'single' : 'single');
      }}, ...options.map(value => h('option', {key: value, value, disabled: !available.includes(value)},
        taskSourceLabels[value] + (available.includes(value) ? '' : ' · 未配置'))))),
    !off && (canAggregate || all) ? h('label', {className: 'pet-device-input-label'}, '对话范围',
      h('select', {value: scope, disabled: busy, className: 'pet-device-input', onChange: event => setScope(event.target.value)},
        h('option', {value: 'single'}, '指定对话'),
        h('option', {value: 'all', disabled: !canAggregate}, '全部对话'))) : null,
    all && source === 'codex' ? h('p', {className: 'pet-device-message'}, '涵盖已授权项目内通过 Hook 上报状态的本地对话。') : null,
    off || all ? null : h('label', {className: 'pet-device-input-label'}, source === 'codex' ? 'Codex 会话 ID' : 'DSH 会话 ID',
      h('input', {className: 'pet-device-input', value: sessionId, disabled: busy, required: true, maxLength: 256,
        autoComplete: 'off', onChange: event => setSession(event.target.value)})),
    h('div', {className: 'pet-device-actions'}, h('button', {type: 'submit', className: 'pet-device-btn pet-device-btn-primary',
      disabled: busy || !available.includes(source) || (all && !canAggregate) || (!off && !all && !nextSession) ||
        savedChoice}, busy ? '保存中' : '保存来源'))),
    savedChoice && !off && view.triggers?.available.length ? h(TriggerForm, {
      key: view.triggers.revision, view, busy, save}) : null,
    savedChoice && !off && view.actions && view.triggers.available.length ?
      h('details', {className: 'pet-device-mapping'},
        h('summary', null, '联动动画', h('span', {className: 'pet-device-text-muted'}, summary)),
        h(ActionForm, {key: view.actions.revision, view, busy, save})) : null);
  }

  function ActionForm({view, busy, save}) {
    const {mapping, confirmed, revision} = view.actions;
    const [draft, setDraft] = useState(mapping);
    const phases = view.triggers.available;
    const changed = phases.some(phase => draft[phase] !== mapping[phase]);
    const stale = phases.some(phase => draft[phase] !== undefined && draft[phase] !== mapping[phase] && !confirmed.includes(draft[phase]));
    return h('form', {className: 'pet-device-stack', onSubmit: event => {
      event.preventDefault();
      if (changed && !stale) void save({instance: view.instance, revision: view.revision, actionRevision: revision, mapping: draft}, 'actions');
    }}, h('fieldset', {className: 'pet-device-fieldset', disabled: busy},
      h('legend', {className: 'pet-device-sr'}, '联动动画'),
      h('p', {className: 'pet-device-message'}, confirmed.length ? '可选动画已在本次连接显示过首帧。' : '等待圆屏确认动画，当前使用默认动作。'),
      h('div', {className: 'pet-device-action-grid'}, ...phases.map(phase => {
        const id = draft[phase], pending = id !== undefined && !confirmed.includes(id);
        return h('label', {key: phase, className: 'pet-device-input-label'}, taskStateLabels[phase],
          h('select', {className: 'pet-device-input', value: id ?? '', onChange: event => {
            const value = event.target.value;
            setDraft(previous => {
              const next = {...previous};
              if (value === '') delete next[phase];
              else next[phase] = Number(value);
              return next;
            });
          }}, h('option', {value: ''}, '默认动作'),
          pending ? h('option', {value: id, disabled: true}, motionNames[id] + ' · 待圆屏确认，暂用默认') : null,
          ...confirmed.map(action => h('option', {key: action, value: action}, motionNames[action]))));
      }))),
      h('div', {className: 'pet-device-actions'}, h('button', {type: 'submit',
        className: 'pet-device-btn', disabled: busy || !changed || stale}, '保存动画')));
  }

  function TriggerForm({view, busy, save}) {
    const {available, disabled, revision} = view.triggers;
    const [muted, setMuted] = useState(disabled);
    const changed = available.some(phase => muted.includes(phase) !== disabled.includes(phase));
    return h('form', {className: 'pet-device-stack pet-device-phases', onSubmit: event => {
      event.preventDefault();
      void save({instance: view.instance, revision: view.revision, triggerRevision: revision, disabled: muted}, 'triggers');
    }}, h('fieldset', {className: 'pet-device-fieldset', disabled: busy},
      h('legend', null, '触发时机'),
      view.source === 'dsh' && view.scope === 'all' ? h('p', {className: 'pet-device-message'},
        '所有活跃对话结束后，只提示一次完成或出错。') : null,
      h('div', {className: 'pet-device-triggers'}, ...available.map(phase =>
        h('label', {key: phase}, h('input', {type: 'checkbox', checked: !muted.includes(phase), onChange: event => {
          const enabled = event.target.checked;
          setMuted(list => enabled ? list.filter(item => item !== phase) : [...list, phase]);
        }}), taskStateLabels[phase])))),
      h('div', {className: 'pet-device-actions'}, h('button', {type: 'submit',
        className: 'pet-device-btn', disabled: busy || !changed}, '保存触发时机')));
  }

  return function TaskSourceSettings() {
    const [view, setView] = useState(null), [busy, setBusy] = useState(false), [error, setError] = useState(null);
    const active = useRef(null);
    useEffect(() => {
      const controller = new AbortController(), {signal} = controller;
      const session = {controller, busy: false, revision: 0};
      active.current = session;
      let timer;
      async function refresh() {
        if (!session.busy) {
          const revision = session.revision;
          try {
            const result = await transport.status(signal);
            if (!signal.aborted && revision === session.revision) {
              setView(result);
              if (result === null) return;
            }
          } catch {
            if (!signal.aborted && revision === session.revision)
              setView(last => last ? {...last, readFailed: true, playback: null} : last);
          }
        }
        if (!signal.aborted) timer = setTimeout(refresh, 1500);
      }
      void refresh();
      return () => { controller.abort(); clearTimeout(timer); active.current = null; };
    }, []);
    if (!view || !Array.isArray(view.available)) return null;

    async function save(input, operation = 'select') {
      const session = active.current;
      if (!session || session.busy) return;
      const {signal} = session.controller;
      session.busy = true;
      session.revision++;
      setBusy(true);
      setError(null);
      try {
        const next = await transport[operation](input, signal);
        if (!signal.aborted) setView(next);
      } catch (failure) {
        if (!signal.aborted) setError(operation === 'preview' ? '预览未确认，请检查连接及任务状态。' : failure.status === 409 ? '联动设置已变化，请核对后重试。' : '联动设置保存未确认，请重试。');
      } finally {
        session.busy = false;
        if (!signal.aborted) setBusy(false);
      }
    }
    const status = view.readFailed ? '联动状态读取失败，正在重试' : {off: '联动已关闭', pending: '正在读取本机状态', unavailable: '本机状态暂不可用',
      ready: taskStateLabels[view.state] ?? '当前空闲'}[view.status];
    const playback = view.readFailed || view.source === 'off' ? null : playbackText(view.playback) ?? '最近联动 · 暂无动作记录';
    return h('section', {'aria-label': '动画联动', className: 'pet-device-panel'},
      h('div', {className: 'pet-device-head'},
        h('h4', {className: 'pet-device-section-title'}, '动画联动'),
        h('span', {className: view.readFailed ? 'pet-device-alert' : 'pet-device-source', role: 'status'},
          view.source === 'off' ? status : taskSourceLabels[view.source] + ' · ' + status)),
      playback ? h('p', {className: 'pet-device-receipt'}, playback) : null,
      error ? h('p', {className: 'pet-device-alert', role: 'alert'}, error) : null,
      h(SourceForm, {key: view.instance + '/' + view.revision, view, busy, save}),
      h('details', {className: 'pet-device-mapping'},
        h('summary', null, '圆屏预览', h('span', {className:'pet-device-text-muted'},
          !view.preview ? '等待圆屏连接' : !view.preview.ticket ? '等待设备和任务空闲' : '可试播')),
        h('div', {className:'pet-device-action-grid'}, ...Object.entries(motionNames).map(([id, name]) =>
          h('button', {key:id, type:'button', className:'pet-device-btn', disabled:busy || view.readFailed || !view.preview?.ticket,
            onClick:() => void save({instance:view.instance, revision:view.revision,
              ticket:view.preview.ticket, action:Number(id)}, 'preview')}, name))),
        h('p', {className:'pet-device-message', role:'status'},
          playbackText(view.preview?.receipt)?.replace('最近联动', '手动预览') ?? '点击会在圆屏播放一次，部分动作有提示音。')));
  };
}
