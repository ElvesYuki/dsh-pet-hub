# 桌边拟音

Kenney 的 CC0 音效经过单声道混音、淡入淡出和电平调整，保存为 16 kHz 小端有符号 16 位 PCM。思考、工作、等待和完成的独立采样合计 36,160 字节。等待音内含两次筹码声。菜单轻点取第一下的前 90 ms，再收短尾音、降低增益，另占 2,880 字节。源文件名、混音参数和试听时序见[设计](../../../../../../docs/context/plans/round-pet-audio-cues.md#桌边拟音设计)。

来源为 [Kenney 棋牌音效](https://opengameart.org/content/54-casino-sound-effects-cards-dice-chips) 与 [Kenney RPG 音效](https://opengameart.org/content/50-rpg-sound-effects)，适用 [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)。

播放器内置的《林间》和《晚风》为本项目原创编曲和拨弦音色，按固件目录的 Apache 2.0 许可提供。构建时用 ESP-IDF 的 Python 解释器运行 render_music.py，生成 16 kHz 单声道乐曲。0.3.7 的通用资源构建默认只播放内嵌的两首 PCM16 原声，按最多 256 帧一批送往双槽 DMA。资源区保留原 IMA 对象供对照或回退使用，更新这些对象不会改变内嵌原声。旧布局继续按每块 128 帧解码 IMA。

## 0.3.6 同曲对照

正式通用资源布局的构建命令可额外指定 `--music-ab`。需要同时传入 `--resources --audio-cues`。两首乐曲由原渲染器在编码前按小端 PCM16 单声道输出，末尾补零至 128 帧边界。构建目录内的原声随应用只读映射。压缩音轨沿用资源分区 music 0、1。若更换过这两项资源，需先核对曲目和摘要，避免把不同来源当成同曲比较。

上一首和下一首按林间原声、林间压缩、晚风原声、晚风压缩、静音循环。两种音源均按 16 kHz 双槽播放，保持音量不变，从开头对比同一小节。曲目停止后的 tx_gap_us 是相邻成功写入完成时刻的最大间隔，不能据此单独断定扬声器失真或 DMA 欠载。通用资源构建省略对照选项即可恢复双曲原声版本。
