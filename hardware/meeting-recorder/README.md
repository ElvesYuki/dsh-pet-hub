# S3 四麦录音机硬件

本目录保留 2026-11-27 R1 交付快照。四麦主板、供应商资料及后续开发已集中至 `ai-embedded-studio/boards/esp32s3-four-mic-recorder`。

当前方案使用海量视界 HL028BWV8483BCT3 裸屏、ESP32-S3、四颗 IM73A135、ES7210、microSD、扬声器回听和 1S 电池。原生 KiCad 工程从 [recorder-mainboard.kicad_pro](recorder-mainboard.kicad_pro) 打开。八张电路分页集中在顶层[原理图](recorder-mainboard.kicad_sch)，[四层 PCB](recorder-mainboard.kicad_pcb) 已完成布线。[设计、接口、配置及验证状态](board-revision.md)

R1 工程样板的 ERC、DRC、未连接项和网表一致性问题均为 0。首件投板前需复核贴片、屏排线试装、USB 走线与工厂叠层，整机录音和续航待真机验证。[制造资料与首件验收](board-revision.md#r1-工程样板与制造资料) · [BOM](mainboard-bom.csv) · [装配图](engineering-sample/assembly-top.svg)

## 早期 EastRising 显示试验及打样草案（归档）

以下采购表、20P 屏座、组装与初版板框进度用于回顾早期分立试验。当前板按上面的 40P 裸屏工程选料。

嘉立创做一块四层录音主板，装好 ESP32-S3、四麦、microSD 卡座、回放功放、充电电路和实体键。屏幕买带驱动板的 EastRising 2.8 英寸触摸屏，作为整件用排线连接。首台样机用绝缘支架把屏放在四麦旁边。四颗麦仍按 80 mm 对径分布，便于在会议桌上检验拾音。

**早期阶段记录。** 当时已建立首版[可编辑 PCB 板框](recorder-mainboard.kicad_pcb)，包含四个铜层、Ø98 mm 板边、四个声孔中心定位标记。该文件只有机械起点，标记位于绘图辅助层；声孔最终孔径、器件封装、走线和安装孔要在电路设计后确定。已绘制[四麦输入原理图](recorder-microphones.kicad_sch)，包含四颗麦、四个本地去耦电容和八个差分隔直电容。已用独立解析器核对四麦的电源、两只地脚和八条输出各自的网络，以及板框直径。ADC、主控和电源等后续图页、整机电气检查、生产 BOM、Gerber（含钻孔）、贴片坐标、整机固件及真机验收仍待完成。现有交叉编译通过的固件用于独立屏幕试验。[整机电路设计输入](../../docs/context/plans/es7210-recorder.md) · [显示接线与试验固件说明](../../docs/context/plans/eastrising-display-trial.md)

## 物料按谁来装分清

下表按一块贴好的主板计数。立创 C 编号可用于定位具体型号，PCBA 库存和工费以当次选型匹配为准。备两块贴好的板时，四麦合计八颗；外接件先买一套即可轮换测试。

| 由嘉立创贴在主板上 | 每板 | 型号、料号和用途 |
| --- | ---: | --- |
| S3 主控模组 | 1 | [ESP32-S3-WROOM-1-N16R8，C2913202](https://jlcpcb.com/partdetail/C2913202)，自带 Flash、PSRAM 和天线 |
| 模拟麦克风 | 4 | [IM73A135V01XTSA1，C3171831](https://jlcpcb.com/partdetail/3733768-IM73A135V01XTSA1/C3171831)，每颗的底部进音口各对一个 PCB 声孔 |
| 四通道 ADC | 1 | [ES7210，C365743](https://www.lcsc.com/product-detail/Codec-ICs_Everest-semi-Everest-Semiconductor-ES7210_C365743.html)，把四路同步送进 S3 |
| 麦克风电源 | 1 | [TPS7A2028PDBVR，C2869847](https://www.lcsc.com/product-detail/Linear-Voltage-Regulators-LDO_Texas-Instruments-TPS7A2028PDBVR_C2869847.html)，独立 2.8 V |
| 卡座 | 1 | [Molex 1040310811，C585350](https://www.lcsc.com/product-detail/sd-card-memory-card-connector_molex-1040310811_C585350.html)，插拔式 microSD，向板边留取卡空间 |
| 扬声器功放 | 1 | [MAX98357AETE+T，C910544](https://www.lcsc.com/product-detail/C910544.html)，接外部 8 Ω 扬声器 |
| 电池充电、系统稳压、电量计 | 各 1 | [BQ24074RGTR，C54313](https://www.lcsc.com/product-detail/PMIC-Battery-Management_TI_BQ24074RGTR_BQ24074RGTR_C54313.html)、[TPS63070RNMR，C109322](https://www.lcsc.com/product-detail/C109322.html)、[MAX17048G+T10，C2682616](https://www.lcsc.com/product-detail/Battery-Management-ICs_Maxim-Integrated_C2682616.html) |
| 连接器、开关和配套电路 | 依原理图 | USB-C、屏的 20P 1.0 mm FFC 座、电池三芯座、喇叭两芯座、REC/PLAY、BOOT/EN、系统电源开关、USB 输入限流配置、电感、阻容、静电保护与测试点。位号、阻容值、插座方向与匹配线束在生产 BOM 定稿 |

| 你拿到主板后安装 | 每台 | 采购要求 |
| --- | ---: | --- |
| 2.8 英寸圆屏和驱动板 | 1 套 | [ER-TFT028-2-6318](https://www.buydisplay.com/round-2-8-inch-480x480-tft-module-spi-i2c-opt-capacitive-touch-arduino-shield)，选 3.3 V、四线 SPI 和 ER-TPC028-2 电容触摸。保留整套驱动板 |
| 屏排线 | 1 | 20P、1.0 mm。按两端插座的接触面和 1 脚位置确定同面或异面，订单优先选厂家匹配线。屏侧参考[底接触 ZIF 座](https://www.buydisplay.com/er-con20hb-2-zif-connector) |
| 电池包 | 1 | 1S、标称 3.7 V、充满 4.20 V、4000 mAh、内置保护和 10 kΩ NTC 三线。结构基准 [AMC-BATT-LP805080-RL01](https://alphamicro.net/wp-content/uploads/2025/01/AMC-BATT-LP805080-RL01_4.0Ah-LiPo_Datasheet_Ver-A_20241014.pdf)，插头为 PHR-03 reverse。先锁定一个确切电池包，再给板端插座编号 |
| 喇叭 | 1 | 8 Ω、2 W、带音腔、带两芯插头。候选[3080BOX-8Ω2W-2P2.0，C49247018](https://item.szlcsc.com/51674987.html)。随实物核对插头系列和极性，扬声器两线接功放 OUT+ 和 OUT− |
| 存储与供电 | 各 1 | 32 GB FAT32 microSD 卡、能传数据的 USB-C 线和合适的 5 V USB 电源。现成合规配件可复用 |
| 固定件 | 1 套 | 绝缘支架、螺钉与隔离柱、麦克风独立密封垫、喇叭减振垫。长度、孔径和密封垫厚度按最终装配图买 |
| 装配工具 | 1 套 | 小螺丝刀、万用表。首次上电最好能借到可限流电源及相应 USB-C 供电转接夹具；微小焊点由工厂完成 |

## 从工程到 PCBA

1. **画电路。** 四麦第一页将 2.8 V 接每颗麦的 2 脚、4/5 脚接地、1/3 脚的差分信号分别经电容引到对应 MICxP/N。100 nF 去耦和每臂 1 µF 隔直为设计起点；集成时把本页网络接到电源与 ADC 图页，结合输入阻抗和增益校验低频响应。 按 USB 和电池电源、S3 下载和启动、四麦和 ADC、卡座、功放、屏和按键六个功能块建立原理图。给可测电源留 TP_GND、TP_SYS、TP_3V3、TP_MIC_2V8 等测试点。首台可独立启动和测电源，屏、电池与扬声器都可拔下。屏的 12–15 脚在不同厂家资料中定义不一致，先留可断开的配置位置，取得实购版本线序后确定装配。
2. **画 PCB。** 用[板框文件](recorder-mainboard.kicad_pcb)作为定位起点。四个十字是实际声孔的中心，不是芯片封装中心；按英飞凌推荐封装核声孔、钢网与焊盘。随后安排天线净空、屏排线、USB 插头、SD 卡进出、电池线和喇叭出声方向。完成布局布线，检查电路规则（ERC）、PCB 设计规则（DRC）和未布通网络。[麦克风封装依据](https://www.infineon.com/assets/row/public/documents/30/49/infineon-im73a135-datasheet-en.pdf)
3. **准备上传文件。** 从同一修订导出 Gerber 与钻孔、含位号和完整订货型号的 BOM、带坐标/角度/面的贴片文件、正反面装配图。保留可编辑工程。电池、喇叭、屏和排线放到外购物料清单；它们在主板上的插座列入工厂 BOM。
4. **核价。** 嘉立创小助手进入「PCB 订单 → 计价/下单」，上传已复核的生产包，选与设计一致的四层叠层和板厚，再进入「SMT 贴片 → 自助匹配」。第一次可按 **PCB 5 片、贴 2 片**询价，以系统可选组合为准。逐行检查型号和缺料，特别看四颗麦是否都匹配，USB-C 和排线座金属固定脚是否包含装配。打开贴片预览，核对模组方向、麦克风旋转、排线座触点朝向。报价要一起看 PCB、贴片、扩展料、两面装配或特殊焊接和运费。[嘉立创官方下单流程](https://www.jlc.com/portal/q6i19858.html)
5. **到板后分步组装。** 在绝缘台面上看清板上的 BAT、SPK、LCD 和卡座。第一轮只装主板，断电时查有无明显焊接短路。用限流 5 V 输入，电池和屏先拔下；测 3.3 V 和麦克风 2.8 V，并检查输入电流及异常发热。具体限流值和允许偏差随生产版原理图的电源预算给出。电压通过后断电，打开屏座锁扣、对正触点、插到底、合上锁扣。接喇叭、插卡，再上电做 USB 测试。所有插拔都在 USB 和电池均断开时操作。
6. **测录音再装电池。** 整机录放固件就绪后，对四个方位逐个近讲，确认四个不同声道依次最响；停止后等文件落盘，再抽卡用电脑看 WAV 是否为 48 kHz、16-bit、四声道。将保存的 WAV 复制到电脑后，断电插回卡，上电小音量回听。断开 USB 后按电池资料和主板标记逐脚核对 BAT+、BAT−、NTC，再插成品电池包；检验纯电池开机、边充边录、USB 插拔和低电正常保存。最后装支架、密封垫与外壳，保持四个声道畅通。以亮屏和灭屏各一次的会议桌录音比对底噪，八小时续航以样机测试为准。

**现在可以做的采购**是确认屏样品和配套排线，索取对应批次的触摸脚序与背板图，并确认电池插头端视图。开发板只在希望提前做显示试验时需要。主板贴片料由嘉立创按正式 BOM 匹配，暂不单买散装芯片。缺板的状态下也能展开主控、音频和电源的原理图设计。
