# 1.75C-EN 双 3 MiB 本机迁移

## Spec / Diff · 2026-12-12

从 0.1.63 迁移到本机专用 0.2.1。保持原 bootloader、nvsfactory、nvs、phy、model，保留设备绑定、网络、天气、音量及鱼缸偏好。保留原注销和升级授权边界。仅本机签名，不改变日常 Hub 发布源。本轮不启用聊天、语音唤醒或新网络服务。

新增显式构建选项，旧板继续按旧分区编译。两个 3 MiB 应用槽起点为 0x200000、0x500000，VP8 素材从 0x800000 到 0x1fb0000，双目录、512 KiB 更新保留。尾部 320 KiB 保存两份相同原曲，按应用固定摘要选择。饭团读取对象 83、85，保留睡眠与任务动作，横滑按 54 段新选集调整。旧 Hub 只接受至 2 MiB 的包，暂不扩大其发布权限。新固件布局只用于配套分区，禁止向旧布局单独发送。

先核对绑定与空闲、分块备份整片并验证、校验旧槽和素材，失败不写。离线构造两份有效素材目录、双份音乐及同版双槽。核对签名信任、分区表、宿主回归与交叉构建。受控 USB 下载模式中先写新内容并读回，最后切换启动记录和分区表，保留未改地址的原始字节。切换期间断电需 USB 恢复，旧应用不兼容新布局。异常以同板完整备份恢复原分区、应用、选择器与素材。重启核对原绑定、版本、启动槽、空闲与心跳。手势、音质和实际联动另验。

## 离线复验

使用 [工具链与依赖](../../../firmware/README.md#构建与验证)，构建目录必须新建。原 78 段导出、动作 1 更新版与补录 18 段由已授权的私有库提供，保留原许可与署名，见[素材复查](../../reports/2026-11-18-native400-upstream-action-review.md)。三个 manifest 摘要由打包工具锁定。下列操作不接触设备。

```sh
set -eu
sh firmware/tools/build-device.sh "$BUILD_DIR" "$MUSE_CHECKOUT" 0.2.1-battery-usb-pair-test --storage-v2 --audio-cues --aquarium
python3 firmware/tools/prepare_round_media.py "$BASE_EXPORT" "$UPDATED_ACTION" "$EXTRA_EXPORT" "$BUILD_DIR/pet_vp8.bin"
main=firmware/devices/esp32s3-touch-amoled-175c/main
clang++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DPET_STORAGE_V2=1 \
  -I "$main" -I firmware/components/protocol/include firmware/tests/storage_media_test.cpp -o "$BUILD_DIR/check-media"
"$BUILD_DIR/check-media" "$BUILD_DIR/pet_vp8.bin"
```

- 分区表以 [partitions.storage.csv](../../../firmware/devices/esp32s3-touch-amoled-175c/config/partitions.storage.csv) 为准。未签名应用 1,376,256 B，设备原 RSA 验签通过的本机镜像 1,380,352 B，SHA-256 为 `38ab5bb45400911b662e60039586d959f870acf51228c1f7aaf74142a2e03fac`。单槽剩余 1,724 KiB。未将此包发布到日常升级源。
- VP8 分区镜像 SHA-256 为 `51a696632c0cd62ee91b7b185ded5e621022f6364f236f3d4d22dee6fd33ff80`。54 段保留 VP8 原字节，按对象头和扇区对齐占 22,700 KiB，目录 128 KiB，更新预留 512 KiB，另余 916 KiB。33 段功能动作受自动淘汰保护。宿主检查覆盖双目录挂载、54 段摘要和 IVF、36 段横滑顺序、损坏拒绝和单目录恢复。横滑不自动触发音乐、鲸鱼或云端任务。
- 构建生成 `esp-idf/round_audio/music/pet_audio.bin`，SHA-256 为 `1b6c032b2f7d578b2bbdee94e6037cdaa9c28da52fa32be030302c6acfd0af5d`。两份 160 KiB 同内容副本，启动时按编译期 SHA-256 选择可读副本。两首音乐与先前板上应用字节一致。两份均不可用时禁用音乐，继续启动。未实现独立音乐在线更新。
- 默认构建仍使用原 2 MiB 布局，禁止混刷。分区表、两槽、VP8 与音乐均须匹配。跨布局回退需要同板旧备份，不能直接选槽。首次迁移的两个槽使用同一版本，第二槽不能用于找回旧版。后续大包发布前需另核对管理端长度限制和布局识别。

## 真机结果 · 2026-12-12

迁移前按 1 MiB 分块核对同板 32 MiB 备份。串口读取中断区域仅使用设备分块摘要匹配的本地原镜像补齐，全部 32 块均与设备核对。写入后校验分区表、双槽、素材和音乐，核对 bootloader、出厂配置、NVS、PHY 与模型分区未被刷写改变。恢复旧布局需通过 USB 使用同板完整备份，恢复会覆盖备份之后的更改。备份含私有配置，仅本机保留。

首版 `0.2.0` 在 24 位缓存映射范围外调用 `esp_partition_mmap` 读取高于 16 MiB 的音乐，导致重启黑屏，禁止部署。修复版 `0.2.1` 改用 `esp_partition_read` 每次最多读取 4 KiB 到 PSRAM，校验失败时尝试另一份副本。两槽均写入并校验修复版，当前从 `ota_0` 启动。

USB 复查启动自检已确认、无待确认升级、双目录可用、音乐加载成功、待机动画播放完成。用户确认宠物正常显示。设备保留原 Wi-Fi 配置并已联网。复查时未检测到 DeepSeek Harness 进程，尚未验证迁移后的 Hub 认证与心跳。音乐听感、饭团、横滑和鱼缸交互待复验，旧版鱼缸验收记录仍归属 `0.1.63`。
