# D-2026-12-14-04 Free Play 渲染资源映射

- 状态：完成（静态，阶段 B 第一版）
- 关联：`specs/20-render-layers.md`、`specs/19`、`reference/addresses.md`
- 关联前序：`D-2026-12-14-03`

## 目标

把 Free Play 的绘制从“每帧追加矩形”推进到“哪个节点、哪个回调、
哪张资源、哪一帧”。

## 证据

反汇编：`out/SR.disasm.txt`。资源名从 `SR.exe` 字符串表读取
（地址 `0x683xxx`），只记录名字，不导出图片。

动态对照：

- `docs/evidence/logs/2026-10-19-lamp-note-layout.txt`：
  HitLamp 高亮、`SongNote.png` 行方向、字母 y 偏移 59/0；
- `docs/evidence/logs/2026-10-18-clef-animation.txt`：
  等级 6/4/0/2、4 tick/级、尺寸表、中心 `(324,586)`。

关键地址：

```text
0x446090  TMusicUnit 构造：创建 UI/精灵对象
0x4469D8  绑定三个绘制回调
0x497E00  node+84h = 绘制委托（克隆）
0x497B80  绘制时调用 node+84h
0x44F2B0  音符区绘制（SongSheet.png）
0x450850  背景/BGA 绘制（BGPanel）
0x4511E0  歌词绘制（WordP）
0x44EF10  谱号绘制（SongGclef.png）
0x451670  气槽数字（PopBig/PopSmall）
0x4517D0  分数数字（Score00..09）
0x451F64  HitLamp 显隐
```

## 结果

### 1. 绘制链

```text
0x49B190 场景节点 tick
  → 节点 draw
    → [node+84h] 委托    ; 0x497E00 设置，0x497B80 调用
      → music 注册的回调
        → 0x49A6A0 / 0x493AA0 追加或直接 blit
```

music unit 的注册：

```text
[+50h] BGPanel        → 0x450850
[+A4h] SongSheet.png  → 0x44F2B0
[+124h] WordP         → 0x4511E0
```

### 2. 资源名

从构造函数/加载函数读出：

```text
MusicPanel, BGPanel, Curtain00..10,
SongSheet.png, SongScoreFrame.png, SongPopLarge.png,
SongNote.png, SongAlphabet.png, SongHitLamp.bmp, SongGclef.png,
WordP, ContinueCount, ContinueInfo, CaptionPanel,
PopBig01..10, PopSmall01..10, Score00..09
```

### 3. 音符区 `0x44F2B0`

- 只在 state 3 绘制。
- 视觉列表 `[+1B44h]`，每条 `{x,y,type,lane}`，数量 `[+2B44h]`。
- 音符条：`SongNote.png`，5 列 × 41px，行高 99px，
  `col = type%5`，`row = type/5`。
- 字母：`SongAlphabet.png`，10 列 × 41px，行高 35px，
  `col = lane%10`，`row = lane/10`，仅 `type >= 5`。
- 行 0..4 字母 y 偏移 59，行 5..9 偏移 0（跟随符头）。
- 先与 `view+18h/1Ch` 视口相交，再画。
- `0x493AA0` 是实际 blit。

### 3.1 歌词 `WordP` 是 GDI 文本

- `[+124h]` WordP 面板 1152×38，运行时 y=375。
- `0x4511E0` 用 `[+2B48h]` 水平偏移，超出视口裁剪。
- 歌词先画到 1152×38 颜色条 + 2304×76 1bpp mask，
  再由 `0x4938B0`/`0x4936C0` 合成。
- 顺序：`0x4938B0`（`[+228]`，平均/sub）→ `0x4936C0`
  （`[+224]`，平均/add）。
- `0x4938B0` → `0x6718B0`/`0x671910`；`0x4936C0` → `0x671890`/
  `0x6718D0`/`0x6718F0`。
- 加用 `0x49B930` + LUT `0x6C3CB8`；减用 `0x49C890`（`psubusb`）；
  平均用 `0x49C5D0`/`0x49C020`。
- `[surface+0x54]` = 全局 MMX 支持标志 `[0x703994]>>23&1`；
  MMX 机器为 1，所以走减/加表，不走平均表。
- 这对应“先饱和减、再白字加”，不是单一 alpha。
- 字体是系统 Microsoft YaHei（lfHeight=72）。
- 所以没有字符图集，只有文本排版 + 合成序列。

### 4. HitLamp

`[+11C]` = `SongHitLamp.bmp`，是高亮叠加层；灯座在 `SongSheet.png`。
`[+220]` 在距离 `<=1176` 时置 3，每 tick 减 1；`0x451F64` 只做
`vtable+0x30` 显示 / `+0x34` 隐藏。`hit_lamp.bmp` 只有一张 39×45 图，
`hit_lamp_frames=3` 对应 3 个显示 tick，不是三张子图。

### 5. 气槽/分数

气槽不是数字，是 **5 个大段 + 10 个小段**：

- 大段：`[+1B0h]` 5 个，`gauge_big.png` 34×266 = 7 帧 × 34×38；
- 小段：`[+1C4h]` 10 个，`gauge_small.png` 15×34 = 2 帧 × 15×17；
- `0x451670` 用 `q=gauge/10` 点前 q 个大段，用 `r=gauge%10` 点第 r 个小段；
- `gauge >= 40` 时 `[+2B50h]` 驱动大段爆闪帧。
- 分数才是数字：`Score00..09`，`score_digits.png` 18×290 = 10 个 18×29，
  9 位位置 `x=213..37, y=95`。

### 5.1 本地纹理尺寸

```text
note.png         205x198 = 5x41, 2x99
alphabet.png     410x105 = 10x41, 3x35
clef.png         84x232  (level 2 基准)
gauge_big.png    34x266  = 7x34x38
gauge_small.png  15x34   = 2x15x17
score_digits.png 18x290  = 10x18x29
sheet.png        1013x270
score_frame.png  267x270
hit_lamp.bmp     39x45
cursor.png       64x32   = 2x32x32
```

### 6. 谱号 `0x44EF10`

```text
level = [+218h]（0..6，目标 2；6=Perfect,4=Great,0=Miss）
if [+21Ch] == level: skip
k = 6 - level
offX = k*0x2A/8       ; 42/8
offY = k*0x74/8       ; 116/8
width  = (0x3F - offX)*2
height = (0xAE - offY)*2
draw [+210h]/[+214h]（SongGclef.png）via 0x416D40/0x416C80
append rect to [+120h] layer
[+21C] = level
```

修正：高度系数是 `0x74`（116），不是宽度系数 `0x2A`（42）。
尺寸表与动态证据（`2026-10-18-clef-animation.txt`）：

```text
0 64x174 / 1 74x204 / 2 84x232 / 3 96x262 /
4 106x290 / 5 116x320 / 6 126x348，中心约 (324,586)
```

`0x493AA0` 是带裁剪的精灵 blit：先与 clip 求交，按裁剪量同时调整
dest 与 src，再调 `0x491580`；`0x492B20` 是背景/大块 blit。

`0x490A00` 用 `[self+0x20]` 查 `0x6716F4`：idx 4 → `0x4827A0`。
`0x4827A0` 是**零键色拷贝**：`src != 0` 才写 dest。`0x492B20`
调用时把 key 参数压成 0，所以音符透明色是 `0x000000`。
hook 的 `special=0x630000` 是 blitter 字段，不是键色。

表里 idx 1/2/3/4 分别是 8/16/24/32bpp 键色拷贝，idx 6/7/8/9 是
对应字节序的反向拷贝；**没有 alpha 混合函数**。所以音符/字母的
透明是二值键色，不是半透明。

### 7. z 序（实测）

用现有 blit trace 交叉确认：

```text
clef.log frame 2701
  layer: 126x38 @ (261,412) → 120x270 @ (267,450) → 6x270 @ (261,450)
         → 7 个 47x99 音符
  fb:    32x32 光标 → 126x308 @ (261,412) → 7 个音符

hitlamp.log frame 2426
  layer: 音符/47x181 长条 → 39x45 @ (392,450) HitLamp
```

所以：**谱号在音符下，HitLamp 在音符上**；长音符是 `47x181`，
贴边会被裁成 `11x99` 等宽度。`blit.log` frame 2130 还显示音符
先写 layer `09F71020`，再由 `SR.exe+0x92C11` 复制到 framebuffer。

## 结论

- 音符条、字母、谱号、HitLamp、气槽、分数、BGA 的**资源和帧公式**
  已经定位；
- z 序已确认：谱号 < 音符 < HitLamp，光标最后合成；
- 歌词/音符垂直不重叠，相对 z 序不影响画面；
- 流程图 `main-loop` 与 `render-layers` 已同步到这版结论。
- 还差像素级细节：alpha/混合、歌词层序、`0x493AA0` 参数。

## 仍未决

无。歌词四邻域平移 `(0,1)/(1,0)/(2,1)/(1,2)` 共 4 次，描边值 `0x44`；
歌词和音符垂直不重叠（375..413 vs 450..720），相对 z 序不影响画面。
