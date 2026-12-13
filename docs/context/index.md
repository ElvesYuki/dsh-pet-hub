# 长期上下文索引

[圆屏固件模块化规划](plans/roadmap.md#圆屏固件模块化整理) · [六阶段待办](current-todos.md#圆屏固件模块化整理)

[陀螺优化路径、定版策略与跨页复用](plans/round-display-performance.md)

[圆屏管理端与原窗口验收](plans/desktop-controls.md)

[性能、音乐陪伴与指尖陀螺候选](plans/round-music-toys.md)

[圆屏产品路线图 0.3.16–0.5.0](plans/roadmap.md#圆屏产品路线图) · [圆屏交互调研与 DSH Pet 0.4.14 素材差异](../reports/2026-12-12-round-interaction-research.md)

[圆屏性能与可靠性](plans/round-performance.md) · [工作区基线与恢复](plans/workspace-baseline.md) · [圆屏双 3 MiB 分区、素材预算与上板回退](plans/round-storage-migration.md)

[圆屏 24 MiB 通用资源分区与混合资源复验](plans/round-resources.md)

DSH 全部对话 · [批次结算与终态回退](plans/dsh-aggregate-outcome.md) · [宿主服务晚就绪与状态恢复](plans/dsh-aggregate-startup.md)。

圆屏音频 · [0.3.11 关断对照](plans/round-pet-music.md#0311-局域网升级) · [0.3.10 音乐启停](plans/round-pet-music.md#0310-局域网升级) · [0.3.9 播放收尾优化](plans/round-pet-music.md#039-局域网升级) · [0.3.8 短音定位](plans/round-pet-music.md#038-局域网升级) · [0.3.7 原声播放器](plans/round-pet-music.md#037-局域网升级) · [0.3.6 同曲对照](plans/round-pet-music.md#036-局域网升级) · [0.3.5 音频升级](plans/round-pet-music.md#035-局域网升级) · [录音对照](plans/round-pet-voice.md)

圆屏睡眠 · [0.3.12 睡眠与唤醒](plans/round-pet-sleep.md#0312-局域网升级) · [0.3.11 唤醒停滞](plans/round-pet-sleep.md#0311-唤醒阶段停滞) · [0.3.4 局域网升级](plans/round-pet-sleep.md#034-局域网升级) · [日夜显示](plans/round-pet-sleep.md#034-日夜显示离线验证) · [0.3.2 低亮停滞现场](plans/round-pet-sleep.md#低亮停滞现场) · [0.3.3 局域网升级](plans/round-pet-sleep.md#033-局域网升级) · [0.3.4 像素位移](plans/round-pet-sleep.md#034-位移离线验证) · [分级降亮与关屏](plans/round-pet-sleep.md#034-屏幕保护离线验证)

圆屏音乐 · [独立播放器与手势候选](plans/round-music-screen.md) · [独立播放网易云音乐规划](plans/roadmap.md#圆屏独立播放网易云音乐) · [本地播放器、曲目与验证](plans/round-pet-music.md) · [音频链路收尾计划](plans/round-pet-music.md#音频链路收尾计划)。

圆屏鱼缸 · [缩放切换与捉水母动画](plans/round-pet-aquarium.md#鱼缸缩放切换与角色动画-specdiff) · [旧布局上板与回退](plans/round-pet-aquarium.md#缩放切换上板结果)。

圆屏本地唤醒 · [WakeNet、唤醒词与板型验收](plans/round-pet-local-wake.md)。

圆屏云端聊天 · [设备候选、模拟对端与云端接线](plans/round-pet-chat.md)。

圆屏语音 · [本地短录音、回听和真机验收](plans/round-pet-voice.md)。

设备页任务动画 · [首帧确认、动作选择与回退](plans/task-motion-actions.md)。

设备页触发时机 · [按来源保存、范围与验证](plans/task-motion-triggers.md)。

设备页最近联动 · [动作阶段、首帧回执与验证](plans/task-playback-feedback.md)。

圆屏离线喂食 · [饭团入口、素材身份与应用槽预算](plans/round-pet-feeding.md)。

圆屏自然入睡、低亮循环和任务唤醒 · [三段素材、帧边界抢占与验收](plans/round-pet-sleep.md)。

设备页维护 · [局域网优先升级、USB 备用、真机安装和回退](plans/automatic-firmware-update.md) · [发布输入及天气／时钟设置](plans/desktop-device-maintenance.md)。

圆屏主菜单 · [二级蜂巢](plans/round-pet-launcher.md#034-二级蜂巢离线验证) · [蜂巢布局、能力组合与圆形触摸热区](plans/round-pet-launcher.md)。

圆屏扬声器提示音 · [首帧拟音、菜单音量及真机验收](plans/round-pet-audio-cues.md)。

四麦录音机的主工程已转至 `ai-embedded-studio/boards/esp32s3-four-mic-recorder`。本仓库留存 [R1 PCB 快照](../../hardware/meeting-recorder/board-revision.md) · [打板、物料和组装入门](../../hardware/meeting-recorder/README.md) · [EastRising 2.8 英寸桌面试验](plans/eastrising-display-trial.md) · [四轨写卡、圆屏参考和主控选型](plans/es7210-recorder.md)。

固件同仓开发 · [固件入口](../../firmware/README.md) · [共用协议](../protocol/firmware/README.md) · [迁移 Spec](plans/firmware-repository-migration-spec.md) · [Diff](plans/firmware-repository-migration-diff.md) · [验证与回退](../reports/2026-11-20-firmware-repository-migration.md)。

ESP32 实时 3D 独立路线 · [大肥鱼模型、圆屏对照与资源盘点](../reports/2026-11-19-esp32-3d-bluefatfish.md) · [评估计划](plans/esp32-3d-character-evaluation.md)。

VP8 TCP／USB 主动状态 · [真机联调证据](../reports/2026-11-20-vp8-0133-live.md) · [真机验收方案](plans/vp8-0133-live-acceptance.md) · [离线候选与回退](../reports/2026-11-19-vp8-desktop-vpl1-lifecycle.md)。

VP8 DSH 工作状态联动 · [正式版常规联动及重连](../reports/2026-11-25-dsh-motion-discovery.md#正式版常规联动触摸和重连) · [自动待机真机复测](../reports/2026-11-25-dsh-motion-discovery.md#正式版自动待机真机复测) · [圆屏正式版更新](../reports/2026-11-25-dsh-motion-discovery.md#圆屏正式版更新) · [真机 Spec 与 Diff](plans/vp8-dsh-task-motion-live.md) · [早期真机首帧](../reports/2026-11-20-vp8-dsh-task-motion-live.md)。

VP8 DSH／Codex 本机来源 · [日常 DSH 换装与回退](../reports/2026-11-20-vp8-codex-app-hooks.md#日常-dsh-换装) · [Hooks 验证](../reports/2026-11-20-vp8-codex-app-hooks.md) · [Hooks Spec 与 Diff](plans/vp8-codex-app-hooks.md) · [六档与 App Server 证据](../reports/2026-11-20-vp8-local-task-phases.md) · [来源选择契约](plans/vp8-local-task-sources.md)。

全部对话联动 · [聚合 Spec／Diff、宿主验收与回退](plans/task-source-aggregation.md)。

Hub 设备代码整理 · [源码命名、协议索引与部署边界](plans/device-code-naming.md)。迁移前的固件路径见 [历史命名交接](../protocol/device-naming-firmware-handoff.md)。

同仓共用运行层 · [独占串口、局域网和请求体读取](plans/shared-runtime-cleanup.md)。

管理端多 Wi-Fi 与 DSH 动作 · [Spec／Diff 和离线候选](plans/wifi-profiles-and-dsh-motion.md) · [日常换装与回退](plans/wifi-motion-desktop-deploy.md) · [真机联调](plans/wifi-motion-live.md)。

圆屏局域网发现 · [正式留驻与回退](plans/device-lan-discovery.md#正式留驻-hub-specdiff) · [日常 Hub 开通及冷启动](plans/device-lan-discovery.md#日常纯电池冷启动) · [地址补查和换端口真机复验](plans/device-lan-discovery.md#0144-真机换端口复验2026-11-24)。

圆屏 USB 换钥匙 · [双签名、未知提交恢复与现场入口](plans/device-key-rotation.md)。

设备设置页 · [布局与清理验收](../reports/2026-11-19-vp8-desktop-device-layout.md) · [圆屏与设备卡电池图标](plans/vp8-desktop-device-layout.md#圆屏与设备卡电池图标-specdiff)。

400 VP8 Status v2 · [USB／TCP、日常换包与回退](../reports/2026-11-19-vp8-status-v2-hub.md) · [Spec](plans/vp8-status-v2-hub-spec.md) · [Diff](plans/vp8-status-v2-hub-diff.md) · [换包方案](plans/vp8-status-v2-desktop-deploy.md)。

400 VP8 VPL1 认证 TCP · [候选、对拍和隔离真机入口](../reports/2026-11-19-vp8-vpl1-hub.md) · [Spec](plans/vp8-vpl1-hub-spec.md) · [Diff](plans/vp8-vpl1-hub-diff.md)。

400 VP8 TCP 状态与 USB 回退 · [宿主验证及固件交接](../reports/2026-11-19-vp8-desktop-status.md) · [Spec](plans/vp8-desktop-status-spec.md) · [Diff](plans/vp8-desktop-status-diff.md)。

400 VP8 rc.5 单包 · [实际宿主验收和迁移](../reports/2026-11-19-vp8-desktop-single-rc5.md) · [Spec](plans/vp8-desktop-single-rc5-spec.md) · [Diff](plans/vp8-desktop-single-rc5-diff.md)。

400 VP8 独立天气地点 · [离线验证与候选包](../reports/2026-11-19-vp8-desktop-weather.md) · [Spec](plans/vp8-desktop-weather-spec.md) · [Diff](plans/vp8-desktop-weather-diff.md)。

400 VP8 USB Wi-Fi 配置 · [候选包、离线验证与回退](../reports/2026-11-19-vp8-desktop-network.md) · [Spec](plans/vp8-desktop-network-spec.md) · [Diff](plans/vp8-desktop-network-diff.md)。

400 VP8 Wi-Fi 控制 · [Hub 离线验证与对拍命令](../reports/2026-11-18-vp8-vpc1-hub.md) · [协议与无线认证提案](../protocol/vp8-vpc1-hub.md) · [Spec 与 Diff](plans/vp8-vpc1-hub.md)。

400 VP8 USB 传感器在原电池会话中读取。查看[宿主候选与验收](../protocol/vp8-desktop-sensors.md)。

400 全素材复查 · [114 段审计与 18 段 VP8 补录](../reports/2026-11-18-native400-upstream-action-review.md) · [Spec 与 Diff](plans/native400-upstream-action-review.md)。

400 VP8 USB 电池 · [0.0.4 现场验收、宿主回归与回退](../reports/2026-11-18-vp8-desktop-battery.md) · [Spec](plans/vp8-desktop-battery-spec.md) · [Diff](plans/vp8-desktop-battery-diff.md)。

400 VP8 绑定凭据 · [现场备份、重开复查与原路径恢复](../reports/2026-11-17-vp8-keychain-continuity.md) · [Spec](plans/vp8-keychain-continuity-spec.md) · [Diff](plans/vp8-keychain-continuity-diff.md)。

400 VP8 桌面宠物设备 · [同一 DSH 实装验收与回退](../reports/2026-11-17-vp8-desktop-device-page.md) · [Spec](plans/vp8-desktop-device-page-spec.md) · [Diff](plans/vp8-desktop-device-page-diff.md)。

400 VP8 同进程设置页 · [实装、真机核对及 Keychain 迁移回退](../reports/2026-11-17-vp8-usb-desktop-hotload.md) · [Spec](plans/vp8-usb-desktop-hotload-spec.md) · [Diff](plans/vp8-usb-desktop-hotload-diff.md)。

400 VP8 一键 USB 绑定 · [协议对拍及当前 DSH 接入评估](../reports/2026-11-17-vp8-usb-enroll.md) · [Spec](plans/vp8-usb-enroll-spec.md) · [Diff](plans/vp8-usb-enroll-diff.md)。

400 VP8 BOOT macOS 适配 · [真实 Keychain、PTY 与真机交接](../reports/2026-11-17-vp8-boot-native.md) · [Spec](plans/vp8-boot-native-spec.md) · [Diff](plans/vp8-boot-native-diff.md)。

400 VP8 BOOT 新板登记 · [私有索引、设置页与恢复验收](../reports/2026-11-17-vp8-boot-private-settings.md) · [Spec](plans/vp8-boot-private-settings-spec.md) · [Diff](plans/vp8-boot-private-settings-diff.md) · [C++ 回执与固定向量对拍](../reports/2026-11-17-vp8-boot-proof-host.md)。

400 VP8 BOOT USB · [候选封装与旧帧离线对拍](../reports/2026-11-17-vp8-boot-wire-host.md) · [Spec](plans/vp8-boot-wire-spec.md) · [Diff](plans/vp8-boot-wire-diff.md)。

400 VP8 新板 BOOT 登记 · [管理端离线对照](../reports/2026-11-17-vp8-boot-enrollment-host.md) · [Spec](plans/vp8-boot-enrollment-spec.md) · [Diff](plans/vp8-boot-enrollment-diff.md)。

400 VP8 Desktop 已登记设备免输入 · [真机记录及回退](../reports/2026-11-17-vp8-desktop-no-code.md) · [Spec](plans/vp8-desktop-no-code-spec.md) · [Diff](plans/vp8-desktop-no-code-diff.md)。

400 VP8 Desktop 自动托管 · [现有签名 Desktop 实测及回退](../reports/2026-11-17-vp8-desktop-managed.md) · [Spec](plans/vp8-desktop-managed-spec.md) · [Diff](plans/vp8-desktop-managed-diff.md)。

400 VP8 桌面手动挥手 · [签名 Desktop 真机记录](../reports/2026-11-17-vp8-desktop-wave.md) · [Spec](plans/vp8-desktop-wave-spec.md) · [Diff](plans/vp8-desktop-wave-diff.md)。

400 VP8 签名 DeepSeek Harness rc.3 · [Desktop 安装和真机查询](../reports/2026-11-17-vp8-desktop-rc3.md) · [Spec](plans/vp8-desktop-rc3-spec.md) · [Diff](plans/vp8-desktop-rc3-diff.md)。

400 VP8 OTA 0.1.4 · [独立 DSH 真机升级](../reports/2026-11-16-vp8-ota14-dsh.md) · [Spec](plans/vp8-ota14-spec.md) · [Diff](plans/vp8-ota14-diff.md)。

400 VP8 日常 DSH · [rc.1 部署验证与回退](../reports/2026-11-16-vp8-ota-daily.md) · [Spec](plans/vp8-ota-daily-spec.md) · [Diff](plans/vp8-ota-daily-diff.md)。

400 VP8 动作 67：[独立 DSH 首次安装](../reports/2026-11-16-vp8-media67-dsh.md) · [Spec](plans/vp8-media67-spec.md) · [Diff](plans/vp8-media67-diff.md)。

400 VP8 动作 1：[独立 DSH 与真机查询](../reports/2026-11-16-vp8-action-update-dsh.md) · [插件接入与联调步骤](../reports/2026-11-16-vp8-action-update-plugin.md) · [Spec](plans/vp8-action-update-spec.md) · [Diff](plans/vp8-action-update-diff.md)。

400 TCP 素材维护：[PTM1 提案](../protocol/native400-tcp-media-draft.md) · [字节向量](../protocol/vectors/native400-tcp-media-draft-v1.json) · [宿主 NOR Spec](plans/tcp-media-nor-spec.md) · [Diff](plans/tcp-media-nor-diff.md) · [Node/C++ 回环报告](../reports/2026-11-11-native400-tcp-media-nor.md) · [发送端历史](history/tcp-media-evolution.md)。

400 TCP 维护认证：[PMA1 提案](../protocol/native400-media-auth-draft.md) · [sender Spec](plans/tcp-media-auth-sender-spec.md) · [Diff](plans/tcp-media-auth-sender-diff.md) · [共享字节向量](../protocol/vectors/native400-media-auth-draft-v1.json) · [sender 验证及 USB 交接](../reports/2026-11-11-native400-media-auth-sender.md) · [离线向量历史](../reports/2026-11-11-native400-media-auth.md)。

400 USB 配对：[PBP1 契约](../protocol/native400-pbp1-draft.md) · [Spec](plans/tcp-media-usb-pairing-spec.md) · [Diff](plans/tcp-media-usb-pairing-diff.md) · [共享字节向量](../protocol/vectors/native400-pbp1-draft-v1.json) · [宿主验证与 RAM 租用](../reports/2026-11-11-native400-usb-pairing.md)。

PBP1 串口：[Spec](plans/tcp-media-pbp1-serial-spec.md) · [Diff](plans/tcp-media-pbp1-serial-diff.md) · [人工命令与 PTY 证据](../reports/2026-11-12-native400-pbp1-serial.md)。

PBP1 BOOT 确认：[Spec](plans/tcp-media-pbp1-button-spec.md) · [Diff](plans/tcp-media-pbp1-button-diff.md) · [按键命令与证据](../reports/2026-11-12-native400-pbp1-button.md)。

PBP1 持久绑定：[管理端 Spec](plans/native400-pbp1-persistent-binding-spec.md) · [Diff](plans/native400-pbp1-persistent-binding-diff.md) · [线上帧评审](../protocol/native400-pbp1-persistent-wire-review.md) · [拆分向量](../protocol/vectors/native400-pbp1-split-enroll-proposal-v1.json) · [PTY 报告](../reports/2026-11-13-native400-pbp1-persistent-pty.md)。

PMA1 单动作 LAN：[Spec](plans/tcp-media-pma1-lan-spec.md) · [Diff](plans/tcp-media-pma1-lan-diff.md) · [命令与宿主验证](../reports/2026-11-12-native400-pma1-lan.md)。

PMA1 收尾计时：[Spec](plans/tcp-media-pma1-tail-timing-spec.md) · [Diff](plans/tcp-media-pma1-tail-timing-diff.md) · [实板与宿主证据](../reports/2026-11-13-native400-pma1-tail-timing.md)。

400 主线：[设备及素材基线](native400-baseline.md) · [PTC1 共同交接](plans/round-pet-g0-handoff.md) · [TCP29 隔离宿主](../reports/2026-11-06-tcp29.md)。

动画路线：[挥手过渡优化](../reports/2026-10-30-character-wave-contour.md)。挥手过渡已改为单轮廓形状插值＋轮廓内颜色过渡，替代两张手臂直接淡化；袖口/手掌双轮廓明显减少，细部自然度待确认。360大小/原点、原素材及挥手时序保持，14段4046次身体覆盖/安全区采样候选为0，该预览阶段217测试通过；无设备适配，音频仍延后真机。旧v3与替代关系见[挥手演进](history/character-wave-evolution.md)，四态/抬手历史报告保留。

分层角色包：[真实导出报告](../reports/2026-10-30-layered-character-export.md)、[导出合同](../protocol/layered-character-export.md)、[行为参数API](../protocol/character-behavior-parameters.md)、[L1字段](../protocol/layered-character-package.md)/[固定参数](../protocol/layered-character-profiles-v1.json)。L2真实纯数据包已导出并独立L1复验：21主层、33张去重PNG、37文件、390634B（约381KiB），素材原字节/有效绑定与v4一致，两次包摘要/回执一致。L2[独立加载/首帧切换](../reports/2026-10-30-layered-character-loader.md)已完成：HTML目录选择、完整校验、取消/旧结果保护、失败保留和Bitmap释放均验证；14段4046次扫描与v4一致，该加载切片全套328项通过（含当时其他并行切片）。[使用/API](../protocol/layered-character-loader.md)；[L3宿主验收](../reports/2026-10-30-layered-character-l3.md)已通过：4046帧RGBA/姿态/语义零差异，复制包重开idle重建、失败/取消保留及重复换包回收均验证，L3阶段全套354项通过。当前[高分屏预览](../reports/2026-10-30-character-hidpi.md)入口.cache/layered-character/hidpi-preview-v1/index.html：DPR显示缓冲、2倍平滑/像素检查已实现，360大小/位置/素材与规范4046帧保持，该高分屏切片全套375项通过；生产接入、跨浏览器/设备、音频及长期性能仍待实施/验证。总体[Spec](plans/layered-character-package-spec.md)/[Diff](plans/layered-character-package-diff.md)及[导出切片Spec/Diff](plans/layered-character-export-spec.md)保留后续边界。

并行动画路线：当前[五嘴型与无音频说话预览](../reports/2026-10-29-character-speech-preview.md)已实现开始/停顿/换句/打断及嘴部优先级，8段2312采样覆盖/安全区候选为0，阶段检查通过，观感待确认。[表情](../reports/2026-10-29-character-expressions.md)、[自然动作](../reports/2026-10-29-character-natural-motion.md)、[v5母版](../reports/2026-10-29-character-motion-probe.md)、[完整规划](plans/layered-character-plan.md)为制作链路。真实音频同步/设备运行仍未实现；用户已决定将音频播放/同步延后到真机阶段，移出当前桌面实施顺序，见[规划第4节](plans/layered-character-plan.md#4-对话与口型)。360/46动作与11发束保持。

必读：[当前系统](current-system.md)、[待办](current-todos.md)、[决策](decisions.md)。

实施入口：[分阶段计划](plans/roadmap.md)、[P0 Spec](plans/p0-spec.md)、[P0 Diff](plans/p0-diff.md)、[设备协议边界](protocol-boundary.md)。

证据：[P0 接口与权限调查](../reports/2026-10-29-p0.md)。文档更新不能把设计升级为已验证。

外部只读事实源：固件仓库 ai-embedded-studio 的 docs/context/index.md、current-system.md、current-todos.md、plans/dsh-device-manager-plan.md，apps/round-pet/README.md、reports/2026-10-28-lossless-pet.md，以及 tools/round-pet/{bridge.py,dsh_source.py,catalog_state.py}。P0调查时已读取上述指定文件；本次规则整理未重新核验外部仓库。历史状态仅作追溯，当前结论以本索引及当前系统链接的证据为准。P0当时固件HEAD为919398969328b6b5a71fbcc605f5db4ef7379a65；当前G0输入见末项，不能据旧HEAD还原当前代码；现状含未提交工作，HEAD 不能单独还原当前基线。

主要上游参考：[dsh-pet公开接口/架构补核](../reports/2026-10-29-upstream-reference.md)。

P1：[Spec](plans/p1-spec.md)、[Diff](plans/p1-diff.md)、[真实集成与回退方案](plans/p1-integration.md)、[隔离验证报告](../reports/2026-10-29-p1.md)。

隔离宿主：[实施Spec](plans/p1-host-spec.md)、[Diff](plans/p1-host-diff.md)、[实际加载/重载/卸载报告](../reports/2026-10-29-isolated-host.md)。

设备协议：[Spec](plans/device-protocol-spec.md)、[Diff](plans/device-protocol-diff.md)、[hub-device/1草案](../protocol/hub-device-v1.md)、[v4迁移与回退](plans/legacy-v4-migration.md)、[30项模拟验收清单](plans/device-simulator-acceptance.md)。协议是设计草案；SIM清单已在S1模型层执行，S2已补模拟IPC/UI集成，实物仍待验。

S1离线实现：[Spec](plans/s1-implementation-spec.md)、[Diff](plans/s1-implementation-diff.md)、[逐项结果/未覆盖项](../reports/2026-10-29-s1.md)。运行npm run test:sim生成忽略目录下的合成事件证据。

S2：[Spec](plans/s2-spec.md)、[Diff](plans/s2-diff.md)、[模拟服务/IPC/浏览器报告](../reports/2026-10-29-s2.md)。默认关闭模拟，显式启动指令见报告。

实物承载/认证：[评审Spec](plans/transport-auth-review-spec.md)、[Diff](plans/transport-auth-review-diff.md)、[HTTPS/mTLS与凭据子Spec](../protocol/device-transport-auth-v1.md)、[资源/回退门槛](plans/transport-auth-device-gates.md)、[只读审计结果](../reports/2026-10-29-transport-auth-review.md)。评审阶段未连接；后续Node loopback mTLS见末项，仍无实物连接。

当前管理端目标：[175C／400×400／78动作](native400-baseline.md)、[对齐Spec/Diff](plans/native400-manager-alignment-spec.md)。[原生360基线](native360-baseline.md)及当时切换Spec/Diff保留兼容/回退；旧128与RAM EVAL仅历史参考。

多设备素材变体：[Spec](plans/material-variants-spec.md)、[Diff](plans/material-variants-diff.md)、[离线契约](../protocol/material-variants.md)、[验证报告](../reports/2026-10-29-material-variants.md)。目录/每设备选择已实现；UI/持久化见下一项，设备安装未实现。

每设备素材UI/存储：[Spec](plans/material-ui-storage-spec.md)、[Diff](plans/material-ui-storage-diff.md)、[离线验证报告](../reports/2026-10-29-material-ui-storage.md)。仅simulation，默认关闭；素材偏好与播放安装分离。

素材导入/播放装配：[Spec](plans/material-import-playback-spec.md)、[Diff](plans/material-import-playback-diff.md)、[目录格式](../protocol/material-import.md)、[验证报告](../reports/2026-10-29-material-import-playback.md)。此报告记录SIM2阶段；PET4后续实现见下一项，实物仍未接入。

真实PET4离线：[Spec](plans/pet4-offline-spec.md)、[Diff](plans/pet4-offline-diff.md)、[严格格式契约](../protocol/pet4-offline.md)、[来源/全库审计与集成](../reports/2026-10-29-pet4-offline.md)。已支持真实PET4解码及虚拟帧时钟，未接实物。

流式仓库：[Spec](plans/material-store-spec.md)、[Diff](plans/material-store-diff.md)、[运行/协议](../protocol/material-store.md)、[完整360包离线验证](../reports/2026-10-29-material-store.md)。显式streaming后台线程路径已通过，不等于总内存≤32MiB。

仓库生命周期：[Spec](plans/store-lifecycle-spec.md)、[Diff](plans/store-lifecycle-diff.md)、[版本/配额/清理协议](../protocol/store-lifecycle.md)、[离线与全360回归报告](../reports/2026-10-29-store-lifecycle.md)。显式审阅清理，无自动逐出。

完整角色包：[Spec](plans/role-package-spec.md)、[Diff](plans/role-package-diff.md)、[语义/时序/循环与原子激活契约](../protocol/role-package.md)、[全360与界面验证报告](../reports/2026-10-29-role-package.md)。显式simulation/streaming，125测试；已确认包可脱离原导入目录恢复，未接设备/Flash；宿主离线画布见下一项。

离线帧预览/恢复：[Spec](plans/frame-preview-spec.md)、[Diff](plans/frame-preview-diff.md)、[像素/期限/恢复契约](../protocol/frame-preview.md)、[宿主/浏览器/压力与真实帧报告](../reports/2026-10-29-frame-preview.md)。137测试，50次替换/500次读帧；有界线程/窗口不代表低RSS或多日稳定。

内存/回执回收：[Spec](plans/resource-replay-spec.md)、[Diff](plans/resource-replay-diff.md)、[缓冲/窗口/有序触摸契约](../protocol/resource-replay.md)、[149测试/同参资源/三天虚拟报告](../reports/2026-10-29-resource-replay.md)。完整360默认诊断摘要及worker路径回归通过；无序触摸/多日及更高负载RSS仍待验；core独立双时钟见下一项。

协作规则：[开发规范](../rules/development.md)、[上下文维护](../rules/context-maintenance.md)。阶段记录：[系统演进历史](history/system-evolution.md)，历史的未实现描述不覆盖当前摘要。分层P0已有[Spec](plans/layered-character-p0-spec.md)/[Diff](plans/layered-character-p0-diff.md)及参考准备报告，静态分层形象和设备验收仍待推进。

独立双时钟：[Spec](plans/dual-clock-spec.md)、[Diff](plans/dual-clock-diff.md)、[相对期限契约](../protocol/dual-clock.md)、[验证与墙钟方案](../reports/2026-10-30-dual-clock.md)、[被替代摘要](history/dual-clock-evolution.md)。该切片当时207项，真实承载与漂移硬预算未验。

30分钟墙钟测量：[Spec](plans/wall-memory-spec.md)、[Diff](plans/wall-memory-diff.md)、[运行契约](../protocol/wall-memory.md)、[正式结果](../reports/2026-10-30-wall-memory.md)、[被替代方案状态](history/wall-memory-evolution.md)。已执行1800秒，固定原创小PET4/1Hz/真实UDS；更多负载、硬RAM及实物仍待验。

可信租约预算：[Spec](plans/lease-budget-spec.md)、[Diff](plans/lease-budget-diff.md)、[guard与假设契约](../protocol/lease-budget.md)、[矩阵/回执验证报告](../reports/2026-10-30-lease-budget.md)、[替代历史](history/lease-budget-evolution.md)。该阶段为合成proof与数学参数；后续认证/TTL表示见下一项，实际TLS已补后续Node loopback，固件互操作/漂移时延实测未验。

离线认证/v5期限：[Spec](plans/offline-auth-v5-spec.md)、[Diff](plans/offline-auth-v5-diff.md)、[证书/映射/TTL与延迟契约](../protocol/offline-auth-v5.md)、[270测试与只读核对报告](../reports/2026-10-30-offline-auth-v5.md)、[替代历史](history/offline-auth-v5-evolution.md)。已用真实密码学映射opaque proof及严格TTL候选；该阶段没有TLS握手，后续loopback见下一项；现行固件v5不支持管理租约，实测/休眠与资源门槛保持。

独立loopback mTLS：[Spec](plans/loopback-mtls-spec.md)、[Diff](plans/loopback-mtls-diff.md)、[真实peer/绑定/撤销/Range契约](../protocol/loopback-mtls.md)、[308测试与清理报告](../reports/2026-10-30-loopback-mtls.md)、[替代历史](history/loopback-mtls-evolution.md)。22条真实TLS互操作通过，正常和取消环境已清理；未装配生产listener或连接ESP，设备资源/物理延迟/持久凭据门槛保持。

绑定/会话一致性：[Spec](plans/session-consistency-spec.md)、[Diff](plans/session-consistency-diff.md)、[元数据/失效/hello/恢复契约](../protocol/session-consistency.md)、[348测试及崩溃恢复报告](../reports/2026-10-30-session-consistency.md)、[替代历史](history/session-consistency-evolution.md)。28项专项通过，统一权威和注入休眠已实现于临时/loopback路径；后续选主装配/OS观察源与managed回收见下一项；真实睡眠周期/密钥、设备撤销确认仍待验。

服务/电源/容量：[Spec](plans/service-power-capacity-spec.md)、[Diff](plans/service-power-capacity-diff.md)、[owner/原生源/一次性admission契约](../protocol/service-power-capacity.md)、[376测试与native注册报告](../reports/2026-10-30-service-power-capacity.md)、[替代历史](history/service-power-capacity-evolution.md)。17专项及320重连通过，macOS真实注册/退出已验；默认关闭，物理睡眠时序/签名和ESP门槛保持；宿主成本测量见下一项。

承载负载/延迟：[Spec](plans/transport-load-spec.md)、[Diff](plans/transport-load-diff.md)、[计量/参考lane/预算契约](../protocol/transport-load.md)、[385测试及4档TLS样本报告](../reports/2026-10-30-transport-load.md)、[替代历史](history/transport-load-evolution.md)。该full参考阶段已量化逐块证书/三次元数据加载成本，控制FIFO/取消回收通过，深队列假设不能保证续租窗口；当前scoped减量见下一项，生产队列/物理上界仍未验。

重复复验减量：[Spec](plans/verification-reduction-spec.md)、[Diff](plans/verification-reduction-diff.md)、[静态批准/动态日期与同步revision契约](../protocol/verification-reduction.md)、[399测试与同负载报告](../reports/2026-10-30-verification-reduction.md)、[替代历史](history/verification-reduction-evolution.md)。默认scoped完成：64条绑定/4KiB档load328→100，动态检查和坏档/撤销失效保持；无跨请求元数据缓存，外部scope内变更下一scope发现，物理NO_GO不变。

单设备G0：[当前对齐/差异表](round-pet-hub-baseline-alignment.md)、[管理端Spec](plans/round-pet-single-device-spec.md)/[Diff](plans/round-pet-single-device-diff.md)、[profile/三摘要/状态/调度提案](../protocol/round-pet-single-device-v1.md)、[recipe假向量](../protocol/vectors/round-pet-g0-identity-v1.json)、[固件交接C01–C12](plans/round-pet-g0-handoff.md)、[审查报告](../reports/2026-10-30-round-pet-g0.md)、[替代记录](history/round-pet-g0-evolution.md)。原G0阶段为文档交付；A1–A10宿主候选已实现，G0-R1最新复核见下，实体wire/生产通道仍未准入。

A1资源执行：[Spec](plans/round-pet-a1-spec.md)/[Diff](plans/round-pet-a1-diff.md)、[API与模拟边界](../protocol/round-pet-a1.md)、[35专项/434全套报告](../reports/2026-10-30-round-pet-a1.md)、[替代记录](history/round-pet-a1-evolution.md)。独立schema2单RAM/Flash4＋1、root恢复/保护/read lease/旧票据和维护首帧模型已完成；旧DeviceModel仍schema1；A6已接隔离模型执行，实体runtime/新wire/真实设备和联合G0均未完成。

A2严格身份/导入：[Spec](plans/round-pet-a2-spec.md)/[Diff](plans/round-pet-a2-diff.md)、[API与失败边界](../protocol/round-pet-a2.md)、[35专项/469全套报告](../reports/2026-10-30-round-pet-a2.md)、[替代记录](history/round-pet-a2-evolution.md)。F/M/P/N/I映射、独立批准、固定241/CRC/index SHA、流式CAS与独立来源记录/重开已离线完成；真实46包共同批准、Node/C++golden及设备仍待实施；后续A3候选见下一项。

A3观察/只读管理：[Spec](plans/round-pet-a3-spec.md)/[Diff](plans/round-pet-a3-diff.md)、[候选API](../protocol/round-pet-a3.md)、[状态golden](../protocol/vectors/round-pet-a3-state-v1.json)、[46专项/515全套报告](../reports/2026-10-30-round-pet-a3.md)、[替代记录](history/round-pet-a3-evolution.md)。四流/首帧/保存与库存/维护、内部显式UDS→宿主GET→只读UI候选已完成；原UDS工厂默认不装配，设备/共同wire仍待确认；A4 loopback认证/主动pull进展见下一项。

A4主动pull/有界承载：[Spec](plans/round-pet-a4-spec.md)/[Diff](plans/round-pet-a4-diff.md)、[候选API](../protocol/round-pet-a4.md)、[golden](../protocol/vectors/round-pet-a4-exchange-v1.json)、[48专项/563全套报告](../reports/2026-10-30-round-pet-a4.md)、[替代记录](history/round-pet-a4-evolution.md)。临时真实mTLS/下一HTTP回执/分页分段/单在途/双端相对许可/实际退出与A3 proof已验；无生产装配；A5显式候选见下项，共同G0/真实包/G1G2门槛保持。

A5默认关闭装配/恢复：[Spec](plans/round-pet-a5-spec.md)/[Diff](plans/round-pet-a5-diff.md)、[候选API](../protocol/round-pet-a5.md)、[41专项/604全套报告](../reports/2026-10-30-round-pet-a5.md)、[替代记录](history/round-pet-a5-evolution.md)。单UDS赢家整合A2磁盘CAS/A3只读投影/A4临时TLS，初始库存和保存门禁、持pin实际退出、休眠OFF与无源重开已验；无生产listener/页面控制/真实设备，下一共同契约/真实批准与独立资源门槛。

A6执行模型对照：[Spec](plans/round-pet-a6-spec.md)/[Diff](plans/round-pet-a6-diff.md)、[API](../protocol/round-pet-a6.md)、[30专项/634全套报告](../reports/2026-10-30-round-pet-a6.md)、[替代记录](history/round-pet-a6-evolution.md)。A1 actor驱动A2/A4/A5→A3的库存/首帧/保存/淘汰/故障恢复；未启用实体执行。A7会话/根维护候选见下项；固件共同G0/真实包与独立G1/G2资源窗口保持。

A7会话与根维护：[Spec](plans/round-pet-a7-spec.md)/[Diff](plans/round-pet-a7-diff.md)、[API](../protocol/round-pet-a7.md)、[24专项/658全套报告](../reports/2026-10-30-round-pet-a7.md)、[替代记录](history/round-pet-a7-evolution.md)。新context不reboot的revision与临时floor/commit检查点、低root维护/取消提交已验；原A7缺省无自动持久化；后续A8显式profile见下项，可信恢复/生产准入待验，不代表固件或生产准入。

A8根权威持久化：[Spec](plans/round-pet-a8-spec.md)/[Diff](plans/round-pet-a8-diff.md)、[API](../protocol/round-pet-a8.md)、[34专项/692全套报告](../reports/2026-10-30-round-pet-a8.md)、[替代记录](history/round-pet-a8-evolution.md)。同文件绑定/根CAS、投影提交顺序/进程崩溃已离线验证，旧v1不迁移；后续A9已补宿主计量；物理上界/可信恢复仍待验，不具备跨进程防整盘回滚或生产准入。

视觉评估：[360直接裁切／365缩放对照](../reports/2026-10-30-pet360-crop-ab.md)。已生成6动作同步预览，未替换正式素材；用户观感和全帧边界待确认。

A9持久成本：[Spec](plans/round-pet-a9-spec.md)/[Diff](plans/round-pet-a9-diff.md)、[API](../protocol/round-pet-a9.md)、[14专项/706全套报告](../reports/2026-10-30-round-pet-a9.md)、[替代记录](history/round-pet-a9-evolution.md)。同负载/容量与独立deadline假设已验；局部减量后续见A10，冷盘/设备/可信恢复仍NO_GO。

A10局部减量：[Spec](plans/round-pet-a10-spec.md)/[Diff](plans/round-pet-a10-diff.md)、[API](../protocol/round-pet-a10.md)、[24专项/730全套报告](../reports/2026-10-30-round-pet-a10.md)、[替代记录](history/round-pet-a10-evolution.md)。锁内完整验证/CAS后noop省编码、私有同次已验摘要复用，full对照/回退保留；下一共同G0/真实包批准与实体资源，不自动准入。

400原像素候选：[Spec](plans/native400-material-spec.md)、[Diff](plans/native400-material-diff.md)。400裁区、不缩放、仅物理圆屏裁切；[M0全78动作HTML](../reports/2026-10-30-native400-m0.md)已交付，人工审核待完成，之后才评估宿主适配／性能及另行授权的固件与真机验证，正式360保持。

[400第二轮筛选](../reports/2026-10-30-native400-rescreen.md)：原46保留；新增32全帧几何29无检出出边、3轻微可接受，建议78视觉候选。诊断与完整播放HTML在.cache/native400-rescreen-v1，正式时序／格式与设备仍待验。

[400 M1六动作小样](../reports/2026-10-30-native400-m1.md)：最终HC12和宿主1323帧校验已通过，42原118帧；[设备侧交接](../protocol/native400-device-handoff.md)区分离线样本与设备准入，正式360／M2装配保持。

[400 M2宿主管理](../reports/2026-10-30-native400-m2.md)：显式profile导入、512KiB帧链路、8语义激活／恢复及78完整候选已交付；12动作超旧单文件cap，按能力拒绝整包激活，设备资源仍待验。报告附用户显式启动管理预览命令。

G0-R1共同契约/真实素材：[Spec](plans/round-pet-g0-reconciliation-spec.md)/[Diff](plans/round-pet-g0-reconciliation-diff.md)、[报告](../reports/2026-10-30-round-pet-g0-reconciliation.md)、[46身份复核向量](../protocol/vectors/round-pet-g0-real360-review-v1.json)、[旧快照归档](history/round-pet-g0-reconciliation-evolution.md)。全媒体/源blob/P-M-N已核，无独立approval；首窗口0/11+physical4/remote4暂禁及gate/未知恢复设计已选，R2已补显式离线policy，正式UI/实际wire adapter及实体仍待实现（R3表示与宿主向量已交付）；R1当时引用A/B中断，现由最新核定更新为400窗口已恢复原cbdf/新候选未部署；联合G0及G1/G2未关闭。

[400超限12项压缩候选](../reports/2026-10-30-native400-compression.md)：全部回到5865472B以内；5项RGB565完全无损、7项颜色合并（最大新增单通道差≤9/255），提供同步对照。该阶段未覆盖M2库；用户颜色确认后的独立新库见下方合并报告，设备准入仍待验。

G0-R2执行边界：[Spec](plans/round-pet-g0-r2-spec.md)/[Diff](plans/round-pet-g0-r2-diff.md)、[API](../protocol/round-pet-g0-r2.md)、[35专项报告](../reports/2026-10-30-round-pet-g0-r2.md)、[R1被替代状态](history/round-pet-g0-r2-evolution.md)。A5显式cached0/11门禁/内部选项/固定选主profile、纯local模型及A1 gate/unknown恢复已验证，默认OFF/通用候选保持；R3已补wire表示与宿主向量；R4临时hello/exchange adapter已实现，GET/生产装配/共同签核/独立批准及G1/G2待验。

[400批准合并78库](../reports/2026-10-30-native400-merge.md)：[Spec/Diff](plans/native400-merge-spec.md)，12替换／66文件保持、18675帧校验通过，全部≤旧cap；完整78角色包在旧sim_A cap下激活／IPC代理／缓存恢复通过。新目录与冻结SHA见报告及[设备交接](../protocol/native400-device-handoff.md)，正式360／设备保持。


G0-R3管理端提案：[Spec](plans/round-pet-g0-r3-spec.md)/[Diff](plans/round-pet-g0-r3-diff.md)、[wire/1字段/版本/错误](../protocol/round-pet-wire-v1.md)、[闭合表](../../packages/core/round-pet-wire-contract.json)、[R3原78正/62反字节向量](../protocol/vectors/round-pet-wire-r3-vectors.json)、[24专项/811全套报告](../reports/2026-11-02-round-pet-g0-r3.md)、[被替代记录](history/round-pet-g0-r3-evolution.md)。Node与C++17宿主数据对照，不代固件共同签核；R4已补临时adapter，独立素材批准/共同签核及生产/设备仍未完成。

[400四类动作三档压缩HTML](../reports/2026-11-02-native400-preprocess.md)：[Spec/Diff](plans/native400-preprocess-spec.md)，0／48／67／3共12独立候选，2892帧及浏览器像素对照通过；四样本合计保守／均衡／压缩档省1.15%／5.10%／12.05%，3档位反而变大并超旧cap。原78库SHA保持，视觉待用户评估，未合并／未替换设备侧输入。


G0-R4默认关闭临时宿主：[Spec](plans/round-pet-g0-r4-spec.md)/[Diff](plans/round-pet-g0-r4-diff.md)、[API/所有权/限制](../protocol/round-pet-wire-review.md)、[30专项/844全套报告](../reports/2026-11-02-round-pet-g0-r4.md)、[替代记录及R3原字节](history/round-pet-g0-r4-evolution.md)。新hello/schema2及取消/命中/unknown/A8失败已临时装配；R5已另接临时GET/分段，生产/设备/许可/资源不准入。


G0-R5临时GET/分段：[Spec](plans/round-pet-g0-r5-spec.md)/[Diff](plans/round-pet-g0-r5-diff.md)、[HTTP关联/共享lane/退出契约](../protocol/round-pet-wire-get.md)、[30专项/全套报告](../reports/2026-11-02-round-pet-g0-r5.md)、[替代记录](history/round-pet-g0-r5-evolution.md)。复用A4/R4/A2和既有guard，合同修订2字节保持；R6已补A1 actor新wire对照，不直接接设备。

[400全部78动作压缩优先](../reports/2026-11-02-native400-compact78.md)：[Spec/Diff](plans/native400-compact78-spec.md)，总389.93→332.58MiB／省14.71%，78全变小且均限内、18675帧及浏览器38像素样本通过；42保持118帧。该批量阶段原库保持、8项局部色差有定位入口；后续已获用户视觉确认并合并，新交付见下方。

[400全量压缩版批准合并](../reports/2026-11-02-native400-compact-merge.md)：[Spec/Diff](plans/native400-compact-merge-spec.md)，全部78原字节规范归档、用户视觉批准绑定、role8／完整78目录重建及新冻结SHA；18675帧和旧cap宿主整包链路通过。旧库保留，[设备交接](../protocol/native400-device-handoff.md)已更新，[设备线程提示词](../protocol/native400-compact-device-prompt.md)可复制；无设备写入。


G0-R6 A1 actor新wire：[Spec](plans/round-pet-g0-r6-spec.md)/[Diff](plans/round-pet-g0-r6-diff.md)、[API/事实轴/恢复边界](../protocol/round-pet-wire-execution.md)、[30专项/全套报告](../reports/2026-11-02-round-pet-g0-r6.md)、[替代记录](history/round-pet-g0-r6-evolution.md)。复用既有actor而非静态报告；R7已补同步模型gate失联/暂停收尾，真实设备准入仍独立。


G0-R7 gate失联恢复：[Spec](plans/round-pet-g0-r7-spec.md)/[Diff](plans/round-pet-g0-r7-diff.md)、[本地完成授权/退出API](../protocol/round-pet-gated-recovery.md)、[30专项/全套报告](../reports/2026-11-02-round-pet-g0-r7.md)、[旧缺口归档](history/round-pet-g0-r7-evolution.md)。单个opaque任务、失效结果不回旧会话，unknown只恢复读；本轮只读证据核定已完成，下一独立用途审阅输入及固件共同答复/资源方案，不沿同步模型推断ESP硬上界。
