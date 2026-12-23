---
status: verified
confidence: high
evidence: [D-2026-10-18-04]
---

# 06 难度、键位与输入

## 物理键→轨道索引

原版使用 DirectInput 扫描码，按 US QWERTY 物理位置映射。字符表在 `0x670AE8`（按 ASCII 索引）。

| 列 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| 中排 | A | S | D | F | G | H | J | K | L | ; |
| 上排 | Q | W | E | R | T | Y | U | I | O | P |
| 下排 | Z | X | C | V | B | N | M | , | . | / |
| 索引 | 0 | 1 | 2 | 3 | 8 | 9 | 4 | 5 | 6 | 7 |
| 上排 +10 | 10 | 11 | 12 | 13 | 18 | 19 | 14 | 15 | 16 | 17 |
| 下排 +20 | 20 | 21 | 22 | 23 | 28 | 29 | 24 | 25 | 26 | 27 |

等价写法：

```text
A=0  S=1  D=2  F=3  G=8  H=9  J=4  K=5  L=6  ;=7
Q=10 W=11 E=12 R=13 T=18 Y=19 U=14 I=15 O=16 P=17
Z=20 X=21 C=22 V=23 B=28 N=29 M=24 ,=25 .=26 /=27
```

大小写等价；`+` 与 `;` 同索引，`<` 与 `,`，`>` 与 `.`，`?` 与 `/`。

## 输入路径 `[实测]`

- `SR.exe` 只导入 `DINPUT8.dll!DirectInput8Create`；
- 主路径是 **DirectInput8 缓冲事件**：`0x406040` 取事件，`0x451CEB` 起
  处理 `[edi]=scan code, [edi+4]=pressed, [edi+8]=timestamp`；
- 扫描码→lane 用 `table[0x670A10]=[0,1,2,3,8,9,4,5,6,7]` + 行偏移
  （`0x1E..0x27`+0、`0x10..0x19`+10、`0x2C..0x35`+20）；
- 难度折叠（`0x451D54`..`0x451D78`）后调用判定入口 `0x452000(lane)`；
- 另有 8 键轮询 `0x451570`（`[dev+0x222..0x233]` 高位），边沿触发
  `0x452000(lane 0..7)`，`[推测]` 为手柄/第二设备。

判定是**帧量化**的：每帧扫描音符算好每 lane 的 grade，按键事件只消费它；
事件时间戳不参与分级（见 D-2026-12-09-10）。

## 难度值

`TMusicUnit+0x268`：

| 值 | 名称 | 行为 |
|---:|---|---|
| 1 | Hard | 0..29 全部独立，30 键 |
| 0 | Normal | 折叠到 0..7，只允许 0..7 |
| 2 | Easy | 折叠到 0..7，只允许 2..5，其余 auto |

## 折叠规则

非 Hard：

```text
lane = lane % 10
if lane > 7:
    lane -= 5
```

```text
0..7 -> 0..7
8    -> 3
9    -> 4
```

## 输入过滤

按键映射后：

```text
Hard:   接受 0..29
Normal: 若 index >= 8，忽略；接受 0..7
Easy:   若 index >= 8，忽略；只接受 2..5
```

因此 Easy/Normal 下，G/H、T/Y、B/N 会折叠到 F/J 等轨道；同一轨道可被多个物理键触发。

## Auto 标志

谱面加载时：

```text
if auto_mode:
    auto = 1
elif difficulty == Easy and lane not in 2..5:
    auto = 1
else:
    auto = 0
```

## 输入行为

- 只处理 key-down；长按不重复。
- 被难度过滤的物理键忽略，不惩罚。
- 通过过滤的 keydown 若当前窗口没有可命中的 Note（无 Note、未入窗、超过
  Good 窗口、Note 已被判过或该 Note 是 Auto）：仍按 `0x45208A` 的 Miss
  处理，气槽 -1、Perfect 连击清零、触发谱号 Miss；score 不变、不消费 Note、
  不播放样本。每个扫描同一 lane 只处理第一次 keydown，不同 lane 独立；
  下一次扫描可再次扣槽（`D-2026-12-20-01`）。
- 进入窗口后按键：命中并消费该 Note。
- 超过 Good 窗口：自动 Miss。

## 和弦

同一时间戳可以有多条 Note。原版有多个按键状态槽，硬件键盘的 rollover 会影响实际可同时按下的键数。

复刻程序应：

- 支持所有 30 个键的独立状态；
- 记录用户的键盘 rollover 限制，供训练器提示；
- 不因软件层限制丢和弦。

## 当前实现

`srplayer` 初版支持 `--difficulty hard|normal|easy`：

- Hard 保留完整 30 lane；
- Normal/Easy 按 `lane % 10` 折叠，8→3、9→4；
- Normal 忽略物理 lane 8/9 组输入；
- Easy 只接受折叠后的 2..5 输入，其余 Note 作为 Auto；
- Auto Note 加气槽、播放样本，不加分、不增加 Perfect 连击、不触发谱号反馈。

Reader 面板提供运行时 Difficulty 下拉框；切换会重载判定、重置分数/气槽，并从当前音频位置继续。

歌曲包仅含 `charts.hard`（`normal/easy` 为 `null` 或缺失）时，Normal/Easy 仍由
hard 按上述折叠/Auto 规则派生，菜单曲目可用性、默认配置难度与 Reader 配置难度
均将其视为可用，不强制回退到 Hard；显式 `--difficulty` 保持请求值
（D-2026-12-23-01）。

## 待实测

- 原版是否允许同一轨道上多个 Note 重叠。
- ~~非 US 键盘布局下原版是否仍按 US 物理位置~~ 已闭合
  （D-2026-12-20-10）：原版 `0x451CEB` 用 DirectInput 扫描码 `dwOfs` +
  `0x670A10` 表，忽略字符/布局；复刻 `laneForScancode(SDL_Scancode)` 使用
  SDL 物理 scancode，逐项映射同一表。
- SDL2 vs DirectInput 驱动→API 可读延时探针（D-2026-12-21-03）：
  本机 Interception 驱动注入下，spin 轮询 SDL 中位 744us（p95 1561us）/
  DirectInput 691us（p95 1511us）；30/60/144Hz 轮询分别约 17.2/8.75/4.0ms，
  两路径差异在噪声级；A+S 和弦 100/100 双键到达且顺序保持；30 键映射全部
  匹配。测量不包含物理键盘硬件→驱动与声卡输出延迟。
- 手柄/鼠标是否参与音游输入（DFM 未见相关控件）。
