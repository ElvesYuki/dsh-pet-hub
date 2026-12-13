# 圆屏通用资源分区 · Spec / Diff · 2026-12-12

目标为 32 MiB 设备的正式资源布局。保留前 8 MiB 的配置、模型、两槽与启动链。后 24 MiB 改成 pet_resources。旧版独立构建保留用于还原，禁止应用单独跨布局升级。未经新授权不接触实板。

沿用双 64 KiB 目录、扇区对齐、摘要、写后读回和 512 KiB 连续更新区。新目录魔数隔离旧读者。保留所有原动画负载、身份及保护规则。非动画采用独立命名空间，按类型和编号查找，元数据和内容分别校验，未知类型拒绝。静态资源不参与自动淘汰，静态资源安装不隐式删除动画。双目录仅保护索引，单份载荷损坏需以更高版本重新下发。音乐使用两份独立曲目对象，逐曲校验、分块加载到 PSRAM，坏曲目不阻塞启动。播放期间不替换内存引用，更新在重启后生效。

离线打包器使用已校验的原素材镜像与曲目，可加入其他静态对象。设备复用维护传输，新增独立的类型化请求，保留动画入口的约束。图片、字体、图标、主题、数据和音效提供存储能力，具体渲染、Hub 管理页与远程服务不在本次分区切换中。

验证覆盖原动画、音乐、不同类型同编号、损坏、更新中断、容量和旧布局拒绝。交叉构建及宿主测试后才可进入真机阶段。迁移前须另存本板当前完整备份并验证，核对布局和对象清单，签名后切换资源、双槽、启动记录和分区表。跨布局回退使用同板整片备份。

## 构建与离线复验

使用[锁定工具链](../../../firmware/README.md#构建与验证)和全新的私有构建目录。`SEED` 指向[原 54 段导出流程](round-storage-migration.md#离线复验)产生的 `pet_vp8.bin`，只接受该固定摘要。若真机之后有增删，先对比并导出差异，不能直接用种子覆盖。

```sh
set -eu
d=firmware/devices/esp32s3-touch-amoled-175c
sh firmware/tools/build-device.sh "$BUILD_DIR" "$MUSE_CHECKOUT" 0.3.1-battery-usb-pair-test --resources --audio-cues --aquarium
python3 "$d/board/round_audio/sounds/render_music.py" "$BUILD_DIR/music"
python3 -B firmware/tools/prepare_resources.py "$SEED" "$BUILD_DIR/music" "$BUILD_DIR/pet_resources.bin"
clang++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -DPET_STORAGE_V2=1 -DPET_RESOURCES=1 -I "$d/main" -I firmware/components/protocol/include \
  firmware/tests/storage_media_test.cpp -o "$BUILD_DIR/check-resources"
"$BUILD_DIR/check-resources" "$BUILD_DIR/pet_resources.bin"
python3 -B firmware/tests/test_resource_pack.py "$SEED" "$BUILD_DIR/music" "$BUILD_DIR/check-resources"
```

打包器允许重复指定 `--add TYPE ID VERSION FILE`，例如 `--add image 12 1 "$WALLPAPER"`。同类型同编号禁止重复。默认镜像的两首音乐分别是 music 0、1。类型见[维护协议](../../protocol/firmware/firmware-update.md#通用资源维护)。示例中的镜像测试针对默认选集，混合测试另生成临时样本。

## 实施与证据

[正式布局](../../../firmware/devices/esp32s3-touch-amoled-175c/config/partitions.resources.csv)与旧布局的二进制分区表已比对，前 8 MiB 各分区定义一致。资源区起点 0x800000，尾端 0x2000000（不含）。项目名改成 `round_pet_175c_resources`，固件在选槽前核对项目名。旧 Hub 不接受该项目名。旧构建目录的 sdkconfig 若指向不同分区表，构建脚本直接拒绝。普通 IDF flash 不包含资源镜像，不可作为迁移步骤。

| 24 MiB 资源区 | KiB |
| --- | ---: |
| 双目录 | 128 |
| 54 段动画（含对象头和对齐） | 22,700 |
| 林间、晚风（含对象头和对齐） | 160 |
| 连续更新预留 | 512 |
| 可继续分配 | 1,076 |

- 资源镜像 SHA-256 为 `b32e2e1f1b46003239e7ef1f504853f808b9a6704ecab989b0d0b93385896094`。两曲共 149,008 B，和原曲逐字节一致。原动画负载、头和目录记录均逐项比对一致。当前共 56 项，上限 512 项，最大单项 520,192 B，实际还受连续空间限制。
- ESP-IDF 6.0.2 已交叉构建 `0.3.1-battery-usb-pair-test`，未签名应用 1,376,256 B。旧、新镜像均通过宿主读取。混合测试对照 Python 打包和 C++ 读取，覆盖七种非动画类型同编号、超限、重复和错误输入。写入测试覆盖中断、提交标记失败、重启恢复、版本回放、旧目录拒绝和空间耗尽。宿主、网络和 npm 回归通过。
- 未发布到日常升级源。旧版双音乐副本不再延续。新布局中坏曲目不播放，另一首独立加载。真机仍需验证听感、资源独立更新和掉电恢复。模型分区保留，未启用唤醒。

## 512 项目录 Spec / Diff

在原两份 64 KiB 目录中各容纳 512 项，使用 RPRESRT2 标识。旧 VP8 单独构建继续用 128 项。初装重建双目录并校验对象，拒绝旧目录。三个 Root 和一个读写缓冲均在 PSRAM，每个增加 384 × 56 字节，共增加 84 KiB。验证 512 项往返、513 项拒绝、原始字节一致性和真机启动。先核对本板、签名和全片备份，只写差异扇区，最后切换分区表。失败按同板快照恢复。

## 2026-12-12 真机结果

已验签并写入 `0.3.1`。签名应用 1,380,352 B，单槽余 1,724 KiB，SHA-256 为 `a155c0fd6e0b816780adaeb4829d62f9d04246ee80ed720ddeee98d5d30c31c9`。实际 56 项。512 是索引条目上限，单个对象至少占两个 4 KiB 扇区，现有容量不能再装满全部 456 个空索引。

迁移前按设备摘要核对本板旧应用、素材和配置，读取差异块，按 1 MiB 核对全部 32 块并保存私有快照。写入后同样验证全片，启动链、配置、PHY、模型和动画未被改写。跨布局回退使用本板本次迁移前的 0.2.1 快照，两槽均为新版。

重启确认双目录、两曲加载、待机动画完成、启动自检通过。多次独占 USB 核对版本、ota_0、空闲与无待启动升级，原 Wi-Fi 配置仍在且已联网。未观察到 Hub TCP 认证。
