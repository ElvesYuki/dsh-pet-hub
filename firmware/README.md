# 设备固件

日常圆屏入口在 `devices/esp32s3-touch-amoled-175c/`。板级驱动和分区位于设备目录。共用播放与协议头文件位于 `components/`。Hub 和固件共同维护 [设备协议与字节向量](../docs/protocol/firmware/README.md)。[导入来源与许可](SOURCE.md)

## 当前正式留驻版

1.75C-EN 当前运行本机签名的 [`0.3.12-battery-usb-pair-test`／`ota_1`](../docs/context/plans/round-pet-sleep.md#0312-局域网升级)。局域网 OTA 后已复核版本和启动槽，`ota_0` 保留同布局 `0.3.11`。回到 `0.2.1` 需恢复同板完整备份。下方默认构建仅适用于旧布局。

新布局使用 `--resources --audio-cues --aquarium`，将动画、音乐和其他静态文件放入同一个 24 MiB 分区。日常播放器只播放内嵌的两首 PCM 原声。旧 IMA 素材留在资源区，只有额外指定 `--music-ab` 的五曲对照版才加载。应用与资源镜像分别构建，不可直接给旧布局推送。[构建、打包与实测边界](../docs/context/plans/round-resources.md)

## 构建与验证

0.1.48 建立认证 TCP 升级请求和 USB 直传。0.1.49 在真机通过了局域网写槽并新增蜂巢菜单实体确认。[实体键](../docs/context/plans/round-pet-launcher.md#实体确认-specdiff)

| 依赖 | 锁定版本 |
| --- | --- |
| ESP-IDF | 6.0.2，`7101770dc6db2667b3c477cc31365dd1acd6db4e` |
| Xtensa GCC | 15.2.0，`esp-15.2.0_20251204` |
| CMake / Ninja | 4.0.3 / 1.12.1 |
| Muse | `7b302e37561652eefcc8a4d58085de6f7f800f29`，只读 checkout |
| ESP-IDF 组件 | 设备目录的 `dependencies.lock` |

激活 ESP-IDF 6.0.2 后，在仓库根目录运行以下命令。构建目录可放私有临时位置。版本作为显式发布元数据传入。日常应用从板上缓存读取素材，编译只需工具链和固定依赖。旧诊断构建需要私有输入，见 [400×400 规格](../media/profiles/400x400/README.md)。

```sh
sh firmware/tools/build-device.sh "$BUILD_DIR" "$MUSE_CHECKOUT" 0.1.46-i-battery-usb-pair-test
sh firmware/tools/test-host.sh "$HOST_WORK_DIR"
sh firmware/tools/test-network.sh "$NETWORK_WORK_DIR"
npm run check
npm test
```

在新构建目录使用 `--aquarium` 可加入蜂巢「鱼缸」。进入后鱼会自行游动，轻点水面投喂，短按上方 PWR 返回。鱼缸复用现有屏幕缓冲及本地交互优先规则。[效果、构建与回退](../docs/context/plans/round-pet-aquarium.md)

`test-host.sh` 用本机 C++20、ASan／UBSan 和 Python 3 运行玩法规则及播放回环。 `test-network.sh` 使用锁定 ESP-IDF 的 PSA 实现，运行实际 Node／C++ loopback 与 USB 状态向量。Hub 的 USB 配对 C++ 对拍还需要本机 OpenSSL 开发文件，macOS 可用 `OPENSSL_PREFIX` 指定路径。

按同一版本标识构建的输出仍是未签名候选。核对真机留驻版时使用已验收签名镜像的 SHA-256。使用现有签名发布和部署流程前，先核对目标设备、分区与可用回退。迁移保留原仓固定提交和现场镜像，详见 [验证与回退](../docs/reports/2026-11-20-firmware-repository-migration.md)。

## 圆屏离线喂饭团候选

在日常构建命令末尾追加 `--feeding-assets "$ASSET_DIRECTORY"` 即可使用已核定的 83、85 两个私用 IVF。可与 `--audio-cues` 一起启用。短按 PWR 打开蜂巢，选择「饭团」，看到期待动画后再轻点一次。无人操作时两轮后回待机。[素材来源、验收与回退](../docs/context/plans/round-pet-feeding.md)

## 圆屏本地录音

0.1.52 音频构建的蜂巢新增「录音」。先把音量调到可听档位，在动画下方按住说一句话，松手回听。滑出控件取消，短按上方 PWR 回蜂巢。四秒单声道音频保存在临时 PSRAM。真机验收入口见[录音回听](../docs/context/plans/round-pet-voice.md)。

## 圆屏本地唤醒候选

在聊天候选参数后追加 `--voice-wake`，使用锁定的 ESP-SR 和「你好小智」。构建生成独立的 `srmodels/srmodels.bin`。实体写入前先核对模型分区内容、备份及应用回退。[本地唤醒方案](../docs/context/plans/round-pet-local-wake.md)

## 圆屏聊天候选

给日常构建命令传入 `--audio-cues --chat-preview` 会加入「聊天」。候选使用板内模拟对端，松手后回传录音末尾的短片段，用于验证接通、收音、等待、播放和打断。云端接入与实板验收见[聊天方案](../docs/context/plans/round-pet-chat.md)。

## 圆屏提示音候选

显式传入 `--audio-cues` 构建 1.75C-EN 候选。它使用 `config/audio.dependencies.lock` 锁定扬声器依赖。首次使用静音；以后开机恢复最近保存的档位。短按机身 PWR 打开功能菜单，在屏上点「音量」。USB 朝下时，页内短按右上 PWR 加一档、短按右下 BOOT 减一档，中央七格从底部开始点亮，点屏幕「返回」退出，每次有效调整立即保存。0 格静音，1 至 7 格从 −24 到 0 dB，每格增加 4 dB，第 4 格为 −12 dB。点击有效菜单按钮有短筹码声。USB 诊断支持 `SOUND LEVEL` 读档位、`SOUND STATUS` 查开关、`SOUND ON` 开启及 `SOUND OFF` 静音。声音已开启时可用 `SOUND PREVIEW` 按当前档位试听一次菜单音。`QUEUED` 表示已受理。[触发条件与验收](../docs/context/plans/round-pet-audio-cues.md)

```sh
sh firmware/tools/build-device.sh "$BUILD_DIR" "$MUSE_CHECKOUT" 0.1.47-j-battery-usb-pair-test --audio-cues
```

### 圆屏局部刷新候选

在 24 MiB 通用资源、音频和鱼缸构建中，可追加 `--frame-regions "$RESOURCE_IMAGE"`。输入为本机已有的固定资源镜像。需在 PATH 中提供 FFmpeg。工具只生成帧矩形和内容摘要到构建目录，不修改镜像。省略该参数时不编入矩形表，沿用整帧路径。切换参数后重新运行完整构建。相同摘要、相同帧数的素材才使用对应矩形。不能把生成的私有素材衍生数据加入仓库。

可在仓库根目录用以下命令独立复验。第二个测试需要本机 libvpx 开发文件，设置 VPX_PREFIX 为其安装前缀。

```sh
python3 firmware/tests/check_frame_regions.py "$RESOURCE_IMAGE" "$BUILD_DIR/regions.inc"
clang++ -std=c++20 -O1 -DPET_RESOURCES=1 -DPET_STORAGE_V2=1 \
  -I firmware/devices/esp32s3-touch-amoled-175c/main -I firmware/components/protocol/include \
  -I "$BUILD_DIR" -I "$VPX_PREFIX/include" firmware/tests/frame_region_decoder_test.cpp \
  -L "$VPX_PREFIX/lib" -lvpx -o "$BUILD_DIR/region-check"
"$BUILD_DIR/region-check" "$RESOURCE_IMAGE"
```

[执行计划及验证边界](../docs/context/plans/round-performance.md) · [帧率诊断](../docs/protocol/firmware/device-status.md#0313-候选版睡眠帧率诊断)
