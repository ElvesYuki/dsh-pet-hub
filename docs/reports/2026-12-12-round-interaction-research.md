# 圆屏下一阶段交互调研

2026-12-12，基线为圆屏 0.3.15 和 Hub 0.0.20。本文记录公开资料、只读代码检查与离线测量。调研建议已纳入[圆屏产品路线图](../context/plans/roadmap.md#圆屏产品路线图)，实施顺序和验收条件以路线图为准。以下测量不代表新增功能已上板。将 iPhone Watch 按 Apple Watch 理解，同时考察 iPhone 的桌面待机体验。

## 一、DSH Pet 更新与动画取舍

本机日常桌面包和 [GitHub 最新发布](https://github.com/PC2005-cloud/dsh-pet/releases/tag/v0.4.14) 都是 0.4.14。对比 [0.4.9](https://github.com/PC2005-cloud/dsh-pet/tree/v0.4.9/dsh-pet/assets/webm) 和 [0.4.14](https://github.com/PC2005-cloud/dsh-pet/tree/41adc398ee51c7cd966e01f8d97a906c7a363199/dsh-pet/assets/webm) 的完整 Git 树，按文件名和 Git blob 复核。114 段旧 WebM 未删改，本机 115 段全部匹配新版。仅统计内置 WebM，预览 GIF 不计。新增的《碰撞回应-眩晕扶额》在 [0.4.10](https://github.com/PC2005-cloud/dsh-pet/tree/v0.4.10/dsh-pet/assets/webm) 已存在，blob 为 `a334aac37e353faf0b8226c81bee4020b7acc53f`。[上游改动](https://github.com/PC2005-cloud/dsh-pet/commit/11834b35ef59752b5c8c3dc331977d87ea000379)用于桌面抛掷碰边、宠物互撞，屏幕运动速度阈值不能直接当作加速度阈值。

| 核查项 | 离线结果 |
| --- | --- |
| 源片 | VP9 透明 WebM，640×360，24 FPS，217 帧，约 9.04 秒，400,286 字节 |
| [边缘检查](../../scripts/audit-native400-edges.mjs) | 沿用裁区 (124, -6, 400, 400)、466 圆屏与 alpha ≥ 8。217 帧中 0 帧损失可测前景。尚未人工验收色彩和动作观感 |
| [试编码参数](../../scripts/review-native400-upstream.mjs) | 内存中按原黑底、VP8 profile 1、350 kbit/s、GOP 12 试算，IVF 流 387,445 字节，最大帧包 19,688 字节，低于脚本上限 22,000。未生成正式包或执行双解码验收 |
| [空间预算](../context/plans/round-resources.md) | 以基线镜像计，向上取整到 95 个 4 KiB 扇区，另加一个头扇区，共 384 KiB。保留 512 KiB 更新预留后，可分配 1,076 → 692 KiB。应用槽余量另计，未查询现场碎片 |

**建议列为可选候选。** 先保留[原 96 段离线库](2026-11-18-native400-upstream-action-review.md)和 54 段板载清单。若用户想要摇晃反馈，再追加离线身份，不能覆盖 71 号或直接把新文件写入旧清单。复核[上游许可](https://github.com/PC2005-cloud/dsh-pet/blob/v0.4.14/README.md#许可)、署名和非商业范围，重建素材身份、兼容检查、动作映射及局刷矩形，逐帧双解码并检查实际可用连续空间。上善无形、ZipZipPipe、PC2005-cloud/dsh-pet 的署名与媒体许可独立于项目代码。当前未导入媒体。

[现有动作选择](../../firmware/devices/esp32s3-touch-amoled-175c/main/playful_interactions.h)将摇晃映射至 71，倾斜映射至 57。建议首次摇晃维持 71，在已有去抖和冷却允许的下一次独立摇晃才偶尔播放新片。仅在清醒空闲时触发，可被触摸及任务打断。拿起唤醒、插电、睡眠、专注、音乐、录音时不触发，缺片退回 71。无需模拟实物撞击。

## 二、三类产品各自能解决什么问题

| 参照与已核实行为 | 圆屏建议 | 主要代价 |
| --- | --- | --- |
| [DSH Pet 待办与笔记](https://github.com/PC2005-cloud/dsh-pet/blob/v0.4.14/README.md)支持到期提醒、笔记与待办关联 | 默认仅显示最近到期时间和数量。详情留在桌面，避免在共享办公桌上显示正文 | [只读待办路由](https://github.com/PC2005-cloud/dsh-pet/blob/v0.4.14/dsh-pet/src/host/routes/todos.ts)的 GET 返回列表及关联笔记数量，可能含完整待办文本。默认关闭，开启后仅在 Hub 内存提取时间和数量，不记录正文、不读笔记、不写 pet |
| [Muse Charm](https://www.meta.com/muse-charm/charm/)可发起后台任务，稍后带回结果 | 完成动画播过后保留短时结果标记，用户离开桌面回来仍能看到成功或异常 | 须区分任务结果与用户手动播放同一动画，不能根据动画编号猜结论 |
| [Muse Notes](https://www.meta.com/help/muse-charm/1170061678695896/)显式开始、可暂停、确认或丢弃，[屏幕显示采集状态](https://www.meta.com/help/muse-charm/1852049812809117/) | 在录音页主动按住记一句，试听后再决定丢弃或发给 Hub。首期仅做本机临时试听，用户确认后才能进入外发流程 | 当前本地回听和默认关闭的[聊天候选](../context/plans/round-pet-chat.md)不提供完整转写。16 kHz 单声道 16 位 PCM 每秒 32,000 字节，10 秒约 313 KiB，勿写入素材区 |
| [Apple Watch 实时活动](https://support.apple.com/zh-cn/guide/watch/bz1vx4mwqbw9/27/watchos/27)和[智能叠放](https://support.apple.com/zh-hans/guide/watch/apdecf142fb9/27/watchos/27)按场景突出正在发生的事 | 桌面只保留一项，展开后最多三张卡，有活动才出现。第一版先放专注、音乐和电量 | 复用现有状态与图标，避免新增常驻刷新线程和整屏缓存 |
| [Watch 通知摘要](https://support.apple.com/zh-cn/guide/watch/-apd9b833c9f3/watchos)与[专注模式](https://support.apple.com/zh-hans/guide/watch/apd6640937c4/27/watchos/27)可控制何时显示细节和提醒 | 专注中普通反馈静默，结果保留，结束后用户主动查看。不要把无提醒推断成任务成功 | 音频与任务抢占策略要与 Hub 联动，静音不改变任务结算 |
| [Watch 正念](https://support.apple.com/zh-cn/guide/watch/apd371dfe3d7/27/watchos/27)和[计时器](https://support.apple.com/zh-cn/guide/watch/-apdf448955b2/watchos) | 专注结束后可选休息 5 分钟或跟随圆环 1 分钟，允许跳过。圆环由代码绘制 | 复用计时器与局刷，避免新增视频和常驻语音 |
| [iPhone 待机显示](https://support.apple.com/zh-cn/guide/iphone/-iph878d77632/ios)提供床头时钟、实时活动及弱光显示 | 插电且进入夜间时段后可选大字时钟、低亮宠物或真正关屏。先用现有时段与亮度设置 | 不假设有环境光数据。时钟按分钟和事件更新，保留像素位移，不覆盖用户关屏选择 |

## 三、推荐原型和工程顺序

[微雪硬件资料](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C)与[当前固件](../context/current-system.md)支持在本机做低成本原型。400×400 RGB565 全帧约 313 KiB。新增状态提示优先复用字形、图标、裁剪和已有缓冲区，避免把完整中文字体、会议录音或长文本引入常驻路径。

1. **先做离线专注与休息。** [现有计时器](../../firmware/devices/esp32s3-touch-amoled-175c/main/focus_menu.h)固定 25 分钟，保留原默认值，补 5 分钟休息和 1 分钟呼吸。只在到期后出现选择，不自动开下一轮。验收到期只提示一次、后台切页不丢时间、触摸退出、音乐不被重启、外部任务结束后能恢复。
2. **再做单张活动卡。** [手势](../../firmware/devices/esp32s3-touch-amoled-175c/main/touch_gesture.h)已占用轻触、长按、左右划和上划。候选入口为清醒桌面从顶部下划，需先验证与喂食、状态弧、唤醒首触和菜单返回的冲突。无卡不截获手势。展开时固定顺序，避免手指下内容跳位。选择专注或音乐直达现有页，PWR 返回。睡眠不显示卡，亮屏后再看。
3. **让任务结果可回看。** 复用[批次结算](../context/plans/dsh-aggregate-outcome.md)，只从现有已确认终态产生标记。现有[播放票据](../../firmware/devices/esp32s3-touch-amoled-175c/main/playback_control.h)仅标识会话、序号、角色和动作，[播放参数](../../firmware/devices/esp32s3-touch-amoled-175c/main/playback_control.cpp)用于有效期。首帧回执只证明送屏。需要新增可协商的摘要能力，旧版继续只播放。按连接代次和事件序号去重，只显示状态、相对时间和有效期。建议保留 10 分钟，点阅清除。断线提示失联，切换来源、过期和重启清空，不补播旧动画，不伪造进度，不显示会话原文。不重复订阅 DSH。
4. **待办摘要及语音速记分开试验。** 待办用只读适配，断网或数据过期时隐藏。语音第一步只验证主动录制、明显的录制标识、取消和清理。以后再设计经过确认的传输、转写和保存，传输失败不能显示已保存。避免常开监听、后台上传、直接代用户审批或执行外部动作。

**回归条件。** 先完成[现有睡眠 P0](../context/current-todos.md)，再同亮度、同滤镜比较至少两轮完整低亮及唤醒。参考[0.3.15 实测](../context/plans/round-performance.md#0315-局域网升级与实测)，低亮约 21 FPS，唤醒 P95 ≤50 ms，最大轮询间隔仍需争取低于 80 ms。新增卡片应同时记录无卡时刷新次数、卡片变化时局刷面积、最小空闲内存和音频连续性。纯电池、整夜睡眠和真实联动需另行实测。
