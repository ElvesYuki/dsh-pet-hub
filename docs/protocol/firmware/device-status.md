# round-pet Status v2

本协议定义 USB 与 VPL1 共用的状态字节。整数使用小端，公共载荷长度为 6–68 B。与 USB 请求 ID、TCP 会话号、Ping 序号无关。

`0.1.33` 主动上报候选沿用本文的公共载荷和显式 STATUS3。周期 USB 更新和 TCP 封装见[主动状态协议](status-subscription.md)。

| 偏移 | 字段 | 约束 |
| --- | --- | --- |
| 0 | 状态版本 u8 | 2 |
| 1 | 当前启动槽 u8 | 0 对应 `ota_0`，1 对应 `ota_1` |
| 2 | 字段存在位 u8 | bit 0 电池、bit 1 触摸、bit 2 IMU，其他位为零 |
| 3 | 固件版本长度 u8 | 1–31 |
| 4 | 维护状态 u8 | bit 0 `busy`，有维护任务执行中。bit 1 `selected`，下次启动槽已选定，等待重启。其他位为零。 |
| 5 | 固件版本字符串 | ASCII `[0-9A-Za-z][0-9A-Za-z._+-]{0,30}`，无 NUL |
| 随后 | 电池 8 B，可选 | present、usbPower、percent、flow、phase、保留 0、mV u16。present 和 usbPower 为 0/1。percent 为 0–100，255 缺省。flow 为 0 standby、1 charging、2 discharging、3 unknown。phase 为 0 trickle、1 precharge、2 cc、3 cv、4 full、5 idle、6 unknown。mV 为 1–8191，0 缺省。present 为 0 时 percent/flow/phase 为 255，mV 为 0。 |
| 随后 | 触摸 6 B，可选 | state u8（0 unknown、1 up、2 down）、保留 u8 为 0、x/y u16（0–465，缺省为两个 65535）。超过 250 ms 的状态为 unknown，可继续报告最近触点。 |
| 随后 | IMU 18 B，可选 | x/y/z 加速度 i16，单位 mg，±4000。x/y/z 角速度 i32，单位 mdps，±256000。超过 160 ms 的采样省略。 |

电池采样超过 2 秒省略。维护期间也返回固件版本、当前启动槽和维护标志，可省略不可用的传感器数据。设备基于现有快照编码。查询不触发传感器采样或 Flash 读取。

## USB 串口

```text
STATUS3 <id>\n
@VP8_STATUS3 id=<id> data=<base64>\n
```

`id` 恰好为 8 个小写十六进制字符。Base64 使用标准字母表及规范 `=` 填充，无空格。解码后即为上表载荷，最大 Base64 长 92 字符。忽略畸形请求。Hub 匹配当前串口请求 ID，可接收 LF 和 CRLF，丢弃旧请求回包。设备页每轮只发一次查询。版本检查、配网设置会话、素材管理、挥手测试、升级及升级后版本／槽复核使用同一解码器。新固件迁出 `STATUS2`、`BATTERY1`、`SENSORS1` 三个状态查询。USB 绑定、配网、天气及维护命令沿用原格式。

## VPL1

DeviceHello 的能力字节置 bit 1（`0x02`），表示支持 Status v2。HubAuth 选择状态版本 `2`，或 `0` 表示仅控制。现有 `VPC1 Play` 和 24 B `Ping/Pong` 沿用原字节。

外层类型 18 的认证明文为 `session u32 || ping sequence u32 || Status v2`，长度 14–76 B。加 VPL1 计数和 MAC 后，VPL1 头部声明数据长度 50–112 B，8 B 头另计。外层先认证并校验当前会话、Ping 及消息计数，再解码共用载荷。3／6／9 秒状态规则、15 秒控制租约和 `Play → Accepted → Presented` 保持原义。

[共享测试向量](../vectors/device-status.json) · [VPL1 认证](tcp-session.md)

## 睡眠播放进度（0.3.2）

仅在启用睡眠的构建中，通过已核对身份的独占 USB 串口发送 ASCII `SLEEP1 INFO` 加 LF。维护任务只读回复一行，无订阅、重启或设置写入。版本在命令名中，旧固件无该命令。此诊断独立于 STATUS3 和 VPL1，不更改公共状态载荷。

```text
@VP8_SLEEP1 stage=<stage> polls=<polls> decoded=<decoded> displayed=<displayed> failures=<failures>
```

各值为十进制无符号 32 位数。stage 为当前睡眠播放阶段，0 表示不在三个播放调用内，5、6、7 表示入睡、低亮、醒来。polls、decoded、displayed 为低亮阶段自启动以来的输入轮询尝试、解码入队、送屏完成累计次数。failures 统计三个阶段返回失败的播放次数。计数按 2 的 32 次方回绕，字段独立采样。比较同一次启动内多次查询的变化，不要求同一行帧数相等。送屏完成不能证明面板发光。

## 低亮帧诊断（0.3.3 候选）

沿用上节已核对身份的独占 USB 和只读约束。SLEEP1 格式不变。0.3.3 低亮循环取消队列，decoded 在解码结果可供转换时累计。新增 ASCII `SLEEP2 INFO` 加 LF，旧版本没有此查询。维护任务回复一行，不要求 Hub 订阅或解析。

```text
@VP8_SLEEP2 step=<step> elapsed_ms=<elapsed_ms> timeouts=<timeouts> last=<last>
```

字段是十进制无符号整数。step 的 0–7 依次为未监测、初始化、输入、解码、转换、节拍及亮度、送屏、正常退出清理。elapsed_ms 从本帧开始轮询时计时，初始化单独计时，阶段变化不重置期限。按 28 位毫秒差值取样，未监测或差值超过半周期时返回 0。timeouts 为本次启动以来维护任务对低亮循环发出取消请求的次数，按 32 位回绕。last 为上一次请求时的阶段，无记录时为 0。计数与阶段分别读取。超时仅请求协作退出，实际返回失败见 SLEEP1。查询示例向量（模拟值）如下。

```text
SLEEP2 INFO
@VP8_SLEEP2 step=6 elapsed_ms=2190 timeouts=1 last=6
```

## 0.3.12 睡眠过渡诊断

SLEEP1 的 polls、decoded 和 displayed 仍仅累计低亮循环。SLEEP2 的单帧超时保护覆盖入睡、低亮和唤醒三个播放调用。维护任务与播放任务均可发现超时，同一超时只计一次。底层调用持续阻塞时不能保证立即退出。

在相同的已核实 USB 连接上发送只读命令 `SLEEP3 INFO` 加 LF。回复格式如下。

```text
@VP8_SLEEP3 enter_frames=<enter_frames> wake_frames=<wake_frames> wake_returns=<wake_returns>
```

依次为入睡送屏帧数、唤醒送屏帧数、唤醒播放调用返回次数。均为自启动以来的十进制无符号 32 位累计值，可回绕，独立采样。返回次数包括被其他任务抢占或失败，须结合 SLEEP1 的阶段和失败计数、SLEEP2 的超时计数判断。送屏完成不代表屏幕实际发光。

## 0.3.13 候选版睡眠帧率诊断

沿用 SLEEP1 的只读 USB 约束。命令为 `SLEEP4 ENTER`、`SLEEP4 LOOP` 或 `SLEEP4 WAKE` 加 LF。三条分别读取阶段 5、6、7 最近一次有送屏且完成统计的片段，初始为零。查询不清零。旧版本不支持。示例格式如下。

```text
@VP8_SLEEP4 stage=7 frames=0 span_us=0 ramp_gaps=0 ramp_us=0 p50=0 p95=0 max=0 over2=0 poll_max=0 decode_avg=0 convert_avg=0 present_avg=0 cancel=0
```

各字段为十进制整数，时间均为微秒。frames 是样本帧数，span_us 是首末帧送屏完成的时间差。至少两帧且跨度为正时，送屏帧率为 (frames−1)×1000000/span_us。ramp_gaps 与 ramp_us 为播放调用前 400 ms 内结束的帧间隔数与总时长。剩余间隔含跨界间隔。p50、p95、max 为全段间隔统计，over2 统计超过两个 24 fps 帧周期的次数。poll_max 为帧内及帧间的最大输入轮询间隔。decode_avg 含压缩包复制，convert_avg 为色彩转换，present_avg 含合成与送屏等待。cancel 为 1 表示播放被中断。低亮循环按每轮和退出时的尾段更新，低亮慢帧增加一次输入轮询，SLEEP1 的 polls 可大于 decoded。没有新样本或播放失败时可能仍读到旧统计，须对照 SLEEP1–3 的计数增量。首帧延迟仍看 WAKE_TIMING。

## 0.3.16 候选版长帧诊断

保留 SLEEP4。相同只读维护入口通过 \`SLEEP5 ENTER\`、\`SLEEP5 LOOP\`、\`SLEEP5 WAKE\` 加 LF 读取最近片段。每条响应以 \`@VP8_SLEEP5\` 开头，随后是空格分隔的十进制键值对。stage、frames 与 SLEEP4 含义一致。frame 是最长间隔结束帧，poll_frame 是观察到最大轮询间隔时下一帧序号，均从 1 开始，0 表示缺样。若取消发生在送屏前，poll_frame 可比 frames 大一。

gap、decode、convert、prepare、present、wait、input 单位为微秒。依次表示最长间隔、该帧解码工作、颜色转换、显示配置与亮度准备、合成送屏、等待 DMA 完成信号和送屏期间补查输入的耗时。wait、input 包含在 present 内，解码可与前一帧重叠，不可直接相加。cancel_input 为退出时挂起的 Input 枚举值，0 表示无挂起输入。该诊断值按对应版本 touch_gesture.h 解释。峰值不代表触摸到首帧延迟。
