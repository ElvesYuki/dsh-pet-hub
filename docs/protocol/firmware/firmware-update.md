# 1.75C-EN OTA 与 VP8 候选维护接口

## 分区布局兼容性

原布局使用双 2 MiB。显式 `--storage-v2` 构建使用[双 3 MiB 和独立素材分区](../../context/plans/round-storage-migration.md)。两者沿用相同帧格式，新布局设备按 3 MiB 校验应用长度。Hub 0.0.20 的发布包和下载请求上限仍为 2 MiB。现有版本与槽位字段没有独立布局标志，不能只按镜像大小判断兼容性。普通 OTA 不迁移分区表，也不更新音乐或模型，禁止跨布局选包。

## 自动选择升级通道

0.1.48 开发候选沿用 VPL1 认证握手，HELLO 能力 28 对应模式 5。原能力 4／12 对应模式 3／4。模式 5 的请求和回执共用设置帧种类 20／21、方向密钥和会话序号。操作 6 发起下载，7 查同一任务。载荷固定 80 字节。

| 字节偏移 | 含义 |
| --- | --- |
| 0–7 | 非零递增请求号 u32 LE，操作 u8，状态 u8，两个保留零字节 |
| 8–23 | 非零随机 128 位任务号，回执原样返回 |
| 24–35 | 仅下载请求含 IPv4 网络字节、端口 u16 LE、两个零字节、镜像长度 u32 LE |
| 36–79 | 仅下载请求含完整镜像 SHA-256 原始 32 字节，尾部 12 字节为零 |

查询与回执的 24–79 字节全零。状态编码依次为 0 请求、1 运行、2 网络传输失败、3 拒绝、4 忙、5 供电不足、6 查无此任务、7 已选槽、8 写入或维护失败。供电准入使用板端最近的 USB 供电或电池至少 20% 读数。下载复用当前同网段连接，单次 GET 固定路径 `/firmware.bin`，端侧按声明长度核对 SHA 和镜像签名。任务终态在本次板端启动内可跨 TCP 会话读取。

同一绑定的独占 USB 使用 ASCII 加 LF。先发 `FW CAP <job>` 取得 `@FW <job> CAP 1`，再发 `FW BEGIN <job> <bytes> <sha256>`。设备返回 `@FW <job> STATE <code>`，运行后按 `@FW <job> NEXT <offset>` 请求下一块。主机回复 `FW DATA <job> <offset> <hex>`，每块 144 字节，末块按剩余长度。偏移为十进制，任务号及摘要为小写十六进制。每块板端等待至多 8 秒。只读的 `FW INFO <job>` 也返回对应 STATE。新协议在设备选槽后自行重启。只有已绑定设备在另一槽报告目标版本且维护结束，Hub 才确认升级成功。[选路和结果恢复](../../context/plans/automatic-firmware-update.md)

## 早期 USB 引导协议

`0.1.32` 候选起，版本、槽位、忙碌和重启前选槽查询迁至 [USB Status v2](device-status.md#usb-串口)。下文中 `STATUS2` 和 `BATTERY1` 适用于较早镜像。OTA、素材和重启命令沿用原格式。

独立 `VP8_OTA` 构建。设备侧只有 USB 命令接收器。收到显式请求后，主动访问同网段 HTTP 端点。串口为 ASCII 命令加 LF，回执以 `@VP8_OTA ` 开头。一次最多一个维护任务。此接口供隔离宿主联调，现有 Hub 插件的 `STATUS1`／`UPDATE1` 仍对应旧单槽测试版。

```text
STATUS2
OTA2 <ipv4> <port> <bytes> <sha256-hex> <ssid-hex> <password-hex-or-dash>
MEDIA2 <ipv4> <port> <role> <action> <asset-version> <frames> <bytes> <sha256-hex> <ssid-hex> <password-hex-or-dash>
PLAY2 <role> <action>
WAVE
CANCEL2
REBOOT2
```

- `OTA2` 请求 `GET /firmware.bin`，两个 2 MiB 槽位交替。收到 `SELECTED` 表示已通过签名和目标项目校验，并设置下一次启动槽。通过 `REBOOT2` 或人工复位开始首启验证。启动后以 `CONFIRMED` 和 `STATUS2` 的版本及槽位核对结果。候选仅信任正在运行的初装签名镜像所携带的发布公钥。
- `STATUS2` 返回 `STATUS busy=<0|1> selected=<0|1> slot=<ota_0|ota_1> version=<version>`。槽位为当前运行槽，启动目标由设备计算。`selected=1` 表示下一启动槽已选定并等待重启。该查询只报告服务忙碌状态和应用信息。
- `BATTERY1` 在显式电池查询候选中返回 AXP2101 只读快照。消息和状态独立于 `STATUS2`。[USB 电池查询](../../reports/2026-11-18-vp8-desktop-battery.md)
- `WAVE` 触发当前固件预热的缓存动作 4，播完回到待机 0。桌面 Hub 的显式挥手测试模式先用 `STATUS2` 识别当前固件与可用状态，再由独占串口发送一次。板端无带请求 ID 的回执。历史 `0.1.4` 通过同一 USB 会话内 `@VP8_DAILY REQUEST source=usb`、`@VP8_FIRST 4-400`、动作 4 EOF 与 241 帧统计、`@VP8_FIRST 0-400` 确认一次手动播放和返回。缺少完整回执时结果保持未知。[近期 TCP 首帧验收](../../reports/2026-11-20-vp8-dsh-task-motion-live.md)
- `MEDIA2` 请求 `GET /asset.ivf`，接受 400×400 VP8 profile 1／IVF、24 fps 源速率、2–1450 帧，单内容对象上限 520,192 B。校验该身份后从 Flash 读回核对，再提交目录。返回 `MEDIA_SAVED` 或 `MEDIA_EXISTING`。同一角色与动作仅接受更高素材版本或全身份一致的重试。
- HTTP 需返回 200 和唯一、精确的 `Content-Length`。拒绝分块、非 identity 的内容编码和跨网段端点。Wi‑Fi 凭证仅在本次 USB 维护任务使用。
- `CANCEL2` 在写入切换状态前生效。若固件升级回执丢失，使用 `STATUS2` 查看实际版本和是否已选中下一槽。素材任务只有收到 `MEDIA_SAVED` 或 `MEDIA_EXISTING` 才显示已保存。素材回执丢失时结果为未知，可由用户用同一身份再发起一次，设备会查验已存对象。若已选中下一槽，后续维护请求需等重启完成。

首次迁移由独立受控 USB 窗口处理。证据和首刷备份步骤见候选报告。

独立 `VP8_BOOT_PAIRING` 构建的首绑扩展见[VP8 BOOT 持久回执](device-enrollment.md)。当前驻留 `0.1.4` 未启用此扩展。

## 通用资源维护

仅适用于 [24 MiB 通用资源布局](../../context/plans/round-resources.md) 的 `--resources` 构建。新项目标识为 `round_pet_175c_resources`。维护窗口与 `MEDIA2` 相同，动画沿用原命令，禁止在角色字段传入静态资源标签。以下 USB 命令采用 ASCII 和 LF，版本由命令名中的 1 标识。旧版无此命令。不得将凭据写入日志。

```text
RESOURCE1 <ipv4> <port> <type> <id> <version> <bytes> <sha256-hex> <ssid-hex> <password-hex-or-dash>
```

类型按十进制 1–7 依次代表 music、sound、image、icon、font、theme、data。编号 0–65534，版本为正 u32，长度 1–520192 B。拒绝未知类型。资源身份由类型与编号组成，内容版本须递增，同版同摘要且读回有效可幂等重试。设备从同网段请求 `GET /resource.bin`，复用原协议的 HTTP 约束、取消和 `MEDIA_SAVED`／`MEDIA_EXISTING` 回执。回执仅表示持久化，音乐在下次启动加载。播放器仅使用 music 0 和 1，校验 67 B IMA 块和索引 0–88。其他静态内容按不透明字节校验和存储，使用者仍需验证格式。此接口尚未接入 Hub 页面。

每份目录 65536 B，头为 `RPRESRT2`（8 B）、代数和数量（各 u32 LE）、16 B 零。其后 512 条 56 B 记录，空记录补零，再接前 28704 B 的 SHA-256。保留原双目录末端提交标记。记录为六个 u32 LE 加 32 B 摘要，依次为命名空间、编号、版本、相对分区偏移、长度、帧数。动画使用原角色号和帧数，静态命名空间为 65536 加类型，帧数为零。静态对象首扇区前 64 B 为 `RPRESOB1`、编号、长度、类型、版本（各 u32 LE）、载荷 SHA-256 和 8 B 零。下一扇区开始存放原始载荷。不同布局的目录魔数不兼容。
