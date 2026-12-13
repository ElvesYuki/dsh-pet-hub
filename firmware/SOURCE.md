# 固件来源

1.75C-EN 圆屏产品源码从 `ai-embedded-studio` 的 `b04a1920f107de66bbe3acf40c3a158b65c871d3` 导入。源提交仍可用于迁移前构建与回退。

主入口来自 `tools/round-pet/vp8-probe`，板级依赖来自 `boards/esp32s3-touch-amoled-175c`，共用协议和绑定依赖来自 `apps/round-pet/common` 与相应设备目录。USB 登记宿主测试的 OpenSSL 适配取自同一源仓的 `4b3ce3c4a73a6884fe5d7190d19f2a679a9fb71d`。

源仓代码采用 [Apache 2.0](LICENSE)。圆屏驱动中的 Waveshare 文件保留其 [许可](devices/esp32s3-touch-amoled-175c/board/round_display/LICENSE-Waveshare) 与原有声明。来自 Source Han Sans 和 Montserrat 的字体内容保留 [各自 OFL](licenses/)。Muse 解码器与转换代码由构建读取独立固定提交，ESP-IDF 及托管组件按各自许可与锁文件管理。素材边界见 [400×400 规格](../media/profiles/400x400/README.md)。

圆屏局域网发现使用 ESP Component Registry 的 `espressif/mdns` `1.11.3`，Apache 2.0。以设备目录锁文件中的组件摘要为准，源码由构建读取。[组件来源](https://components.espressif.com/components/espressif/mdns/versions/1.11.3)

圆屏提示音候选使用 `espressif/esp_codec_dev` `1.5.11` 的 ES8311 播放驱动，Apache 2.0。组件摘要由设备目录的 `config/audio.dependencies.lock` 固定。板级连线参考固定版微雪 BSP。四态拟音由 Kenney 的 CC0 录音混制，源文件与许可见[声音素材](devices/esp32s3-touch-amoled-175c/board/round_audio/sounds/README.md)。[组件来源](https://components.espressif.com/components/espressif/esp_codec_dev/versions/1.5.11/readme) · [板级参考](https://github.com/waveshareteam/Waveshare-ESP32-components/tree/010c5fb39ea7f0e996efd1f8e162cc70e569e57f/bsp/esp32_s3_touch_amoled_1_75c)

圆屏本地唤醒候选从组件注册表读取 ESP-SR 2.4.6，源提交为 `7ff63a7da40e15e502681be48c4d0e78475544a3`。ESP-SR 沿用乐鑫组件的许可，`dl_fft` 与 `esp-dsp` 继续遵守各自许可。模型与库由构建读取锁定组件。上游将「你好小智」列为测试词，商用时还需核对唤醒词名称的权利。[固定版来源与许可](https://github.com/espressif/esp-sr/tree/7ff63a7da40e15e502681be48c4d0e78475544a3)
