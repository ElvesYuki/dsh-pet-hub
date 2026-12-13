# 2026-12-12 工作区基线

## Spec / Diff

保留工作树和 Git 暂存区。以 `999273e6e39d0ad0367fc9add0b411d3bf35a1ad` 为父版本，按当前文件内容保存完整本机快照。分别归档主线、EastRising 试验、录音板设计和打样输出。每组保留路径、权限和 SHA-256。排除 Git 元数据、忽略项、运行配置、签名材料和外部私有输入。仅向空目录恢复，任何摘要不符都停止。恢复源码不会切换日常插件、设备或固件。归档不改变 Git 历史，发布或提交前独立复核各组许可和产物。

## 版本与输入

- Node.js 24.14.1、npm 11.11.0。DSH Desktop 0.2.2-rc.5 的 Hub 版本由 [桌面构建入口](../../../scripts/build-desktop-plugin.mjs) 决定。已核对 [0.0.20 发布包摘要](dsh-aggregate-outcome.md#验证与发布)。根包 0.0.0 仅作工作区版本。
- 圆屏 [0.1.63 正式镜像](round-pet-aquarium.md#缩放切换上板结果) 的签名、未签名文件摘要均与留档记录一致。分区表 SHA-256 为 `51dda4590365c8ddd5fab8e330c36a2cc2368ea6f639214b442a731f42fb1dfd`。2 MiB 应用槽扣除 1,970,176 B 签名应用后余 126,976 B（124 KiB）。运行内存和任务栈另测。
- 使用[固件工具链](../../../firmware/README.md#构建与验证)、固定 Muse 提交和 `config/audio.dependencies.lock`。五个短音随源码保存，音乐构建时生成。私有饭团目录需提供 `83-400.ivf` 和 `85-400.ivf`，由[板级 CMake](../../../firmware/devices/esp32s3-touch-amoled-175c/CMakeLists.txt) 校验摘要。关闭聊天和唤醒。保持板端素材缓存独立。

## 从本机归档复验

将 BASE 指向本机 `.runtime/baselines/2026-12-12` 的绝对路径。校验后只解包主线，其余三组可按需解到同一新目录。外部输入变量均使用绝对路径。签名与上板独立授权。

```sh
set -eu
(cd "$BASE" && shasum -a 256 -c SHA256SUMS)
work=$(mktemp -d)
cd "$work"
tar -xzf "$BASE/main.tar.gz"
shasum -a 256 -c "$BASE/main.sha256" >/dev/null
npm run check
npm test
node scripts/build-desktop-plugin.mjs --target desktop
# 激活锁定的 ESP-IDF 后
sh firmware/tools/test-host.sh "$work/host"
sh firmware/tools/build-device.sh "$work/build" "$MUSE_CHECKOUT" 0.1.63-battery-usb-pair-test --audio-cues --aquarium --feeding-assets "$FEEDING_INPUT"
```

快照用于还原文件与复验构建。未随仓库分发，跨机恢复需要另行取得归档及授权输入。重建产物按内容比对，不能仅凭版本号认定与在用版本相同。
