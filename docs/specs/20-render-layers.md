# 20 Free Play 渲染层与资源映射

- 状态：阶段 B（资源级）第一版；核心层/资源已定位
- 关联：`specs/19-main-loop-map.md`、`specs/18`、`reference/addresses.md`
- 证据标记：`[静态]` / `[实测]` / `[推导]` / `[未决]`
- 地址只对 `SR.exe` 1.0.0.3（base `0x400000`）有效

## 1. 结论

Free Play 的“绘制”不是每帧重新算整屏，而是：

```text
场景节点树 tick
  → 节点 draw 委托 [node+0x84]
    → 各层回调（music unit 注册）
      → 追加矩形/精灵到层
        → 层自己 blit
```

music unit 在构造时创建 UI/精灵对象并绑定资源名，在 `0x4469D8`
把三个绘制回调挂到节点：

| 节点 | 资源名 | 绘制回调 | 作用 |
|---|---|---|---|
| `[music+0x50]` | `BGPanel` | `0x450850` | 背景/BGA 层 |
| `[music+0xA4]` | `SongSheet.png` | `0x44F2B0` | 音符区/谱面 |
| `[music+0x124]` | `WordP` | `0x4511E0` | 歌词/单词层 |

`0x497E00(node, delegate)` 把委托克隆到 `[node+0x84]`；
`0x497B80` 在绘制时以 7 个 dword 的上下文调用 `[node+0x84]`。

## 2. 资源名映射 `[静态]`

从构造函数 `0x446090` 与加载函数 `0x447...` 的字符串常量提取：

| 字段 | 资源名 | 用途 |
|---|---|---|
| `[music+0x04C]` | `MusicPanel` | 面板 |
| `[music+0x050]` | `BGPanel` | 背景层 |
| `[music+0x054]`… | `Curtain00`…`Curtain10` | 幕布/过渡 |
| `[music+0x0A4]` | `SongSheet.png` | 音符区底图 |
| `[music+0x0A8]` | `SongScoreFrame.png` | 分数框 |
| `[music+0x0AC]` | `SongPopLarge.png` | 大数字/气槽 |
| `[music+0x0B0]` | `PopBig01`… | 气槽大段（5 个，7 帧） |
| `[music+0x0C4]` | `PopSmall01`… | 气槽小段（10 个，2 帧） |
| `[music+0x0E8]` | `Score00`…`Score09` | 分数数字 |
| `[music+0x11C]` | `SongHitLamp.bmp` | HitLamp |
| `[music+0x120]` | `SongGclef.png` | 谱号层 |
| `[music+0x124]` | `WordP` | 歌词/单词 |
| `[music+0x128]` | `ContinueCount` | Continue 数字 |
| `[music+0x12C]` | `ContinueInfo` | Continue 信息 |
| `[music+0x130]` | `CaptionPanel` | 字幕/说明 |
| `[music+0x1A0]` / `[+1A4]` | `SongNote.png` | 音符条（两张） |
| `[music+0x1A8]` / `[+1AC]` | `SongAlphabet.png` | 音符字母（两张） |
| `[music+0x210]` / `[+214]` | `SongGclef.png` | 谱号主体（两张） |

`PopBig*` / `PopSmall*` 是气槽分段，不是数字字形。

### 2.1 本地纹理尺寸 `[实测]`

从本地原版纹理读出的像素尺寸（只记数字，不导出图片）：

| 文件 | 尺寸 | 切分 |
|---|---|---|
| `note.png` | 205×198 | 5 列 × 41，2 行 × 99 |
| `alphabet.png` | 410×105 | 10 列 × 41，3 行 × 35 |
| `clef.png` | 84×232 | 单个 2 级基准图 |
| `hit_lamp.bmp` | 39×45 | 单帧贴图，3 tick 显示窗口 |
| `gauge_big.png` | 34×266 | 7 帧 × 34×38 |
| `gauge_small.png` | 15×34 | 2 帧 × 15×17 |
| `score_digits.png` | 18×290 | 10 个 18×29 |
| `sheet.png` | 1013×270 | 单个 |
| `score_frame.png` | 267×270 | 单个 |
| `cursor.png` | 64×32 | 2 帧 × 32×32 |

## 3. 音符区绘制 `0x44F2B0` `[静态]`

仅当 `[music+138h] == 3`（演奏）时绘制。

### 3.1 视口

```text
layer = [music+0A4h]          ; SongSheet.png
view  = [layer+74h]
w = [view+18h]                ; 视口宽
h = [view+1Ch]                ; 视口高
```

所有音符矩形先与 `(0,0,w,h)` 相交，再绘制。

### 3.2 音符条

视觉列表在 `[music+1B44h]`，每条 16 字节：

```text
+00 x
+04 y
+08 type
+0C lane
```

数量 `[music+2B44h]`（上限 0x100）。每条：

```text
dest = (x, y, x+0x29, y+0x63)       ; 41 × 99
col  = type % 5
row  = type / 5
src  = (col*0x29, row*0x63, 41, 99)
draw 0x493AA0(texture=[+1A0]/[+1A4], dest, src)
```

即 `SongNote.png` 是 **5 列 × 41px、每行 99px** 的图集。

### 3.3 音符字母

当 `type >= 5` 时，再画一层 `SongAlphabet.png`：

```text
lane = visual+0Ch
col  = lane % 10
row  = lane / 10
src  = (col*0x29, row*0x23, 41, 35)
dest = 音符条内缩后的区域
draw 0x493AA0(texture=[+1A8]/[+1AC], ...)
```

即 `SongAlphabet.png` 是 **10 列 × 41px、每行 35px** 的字母图集，
`lane` 决定字母。动态证据（`2026-10-19-lamp-note-layout.txt`）：

```text
SongNote.png 行 0..4：头在下、杆向上
SongNote.png 行 5..9：头在上、杆向下
SongAlphabet 字母跟随头：
  行 0..4 字母 y 偏移 59
  行 5..9 字母 y 偏移 0
Hard：lane 0..29；几何列 = lane % 10，字母 cell = lane
```

### 3.4 命中/高亮

第二遍对 `type >= 5` 的条目使用 `[+1A8]/[+1AC]` 和 35px 行高，
在音符条上叠加字母/高亮；`0x493AA0` 的参数支持 alpha/混合。

### 3.5 blit 与裁剪 `[静态/部分]`

`0x483F10` 负责矩形求交；`0x493AA0` 是带裁剪的精灵 blit：

```text
参数：destX, destY, texture, srcX, srcY, w, h, clip
先与 clip 求交，按裁剪量同时调整 dest 与 src，
再调用 texture vtable+0x10 做实际 blit。
```

所以音符条即使部分移出视口，源坐标也会同步偏移，不会拉伸。
`0x492B20` 是背景/大块 blit 的同类入口。

### 3.6 blitter 与透明色 `[静态+实测]`

`0x493AA0` 计算完裁剪后调用 `0x491580`；而 trace 里的音符 blit
返回地址是 `SR.exe+0x92C11`，位于 `0x492B20` 调用 `0x490A00` 之后。
两条路径最终都走核心 blit。

`0x490A00` 用 `[self+0x20]` 查表 `0x6716F4`：

```text
idx 4 → 0x4827A0
```

`0x4827A0` 是 **零键色拷贝**：

```text
for each pixel:
    if src != key: dest = src
    else:          dest 保持不变
```

`0x492B20` 调 `0x490A00` 时把第 8 个参数（key）压成 `0`，
所以音符路径的透明色是 **0x000000**，不是 `special`。
hook 里的 `special=0x630000` 是 blitter 对象字段，不是键色。

`0x6716F4` 的其它槽：

| idx | 函数 | 作用 |
|---:|---|---|
| 1 | `0x4825F0` | 8bpp 键色拷贝 |
| 2 | `0x482660` | 16bpp 键色拷贝 |
| 3 | `0x4826E0` | 24/32bpp 键色拷贝 |
| 4 | `0x4827A0` | 32bpp 键色拷贝（音符用） |
| 6 | `0x482430` | 32bpp 反向/bswap 拷贝 |
| 7 | `0x482480` | 16bpp 反向拷贝 |
| 8 | `0x4824F0` | 24bpp 反向拷贝 |
| 9 | `0x482580` | 32bpp 反向拷贝 |

这些函数全是 **拷贝/键色/字节序转换**，没有 alpha 混合。
所以音符/字母的透明是二值键色，不是半透明。



## 4. 背景/BGA `0x450850` `[静态]`

`BGPanel` 层有 4 个槽：

```text
slot = [music+0xA594h + i*0x44h]
active = [slot+0]
imageA = [slot+0xA598h]      ; type 3
imageB = [slot+0xA5A4h]      ; type 4
movie  = [slot+0xA5B0h]      ; type 1
pos    = [slot+0xA5B8h/0xA5BCh]
```

绘制时对每个 active 槽，按优先级选择 movie / imageB / imageA，
从 `[music+0x4E18h]` / `[music+0x3214h]` 的背景矩形表取源，
`0x492B20` 做 blit。`0x492B20` 最终走 `0x490A00` + `0x4827A0`
（key=0），所以 BGA 图也是 **零键色透明**。事件 type 3/4/5
只改这些槽，不影响判定。

## 5. HitLamp `[静态+实测]`

- 底图：`SongSheet.png` 已含灯座；独立对象 `[+11Ch]` = `SongHitLamp.bmp`
  是高亮叠加层。
- 计数：`[music+0x220h]`
- `0x451A09`：音符距离 `<= 1176` words 且未演奏 → `[+220h] = 3`
- `0x451F64`：

```text
if [220h] > 0:
    if [11Ch+21h] != 1: vtable+0x30()   ; 显示
    [220h]--
else:
    if [11Ch+21h] != 0: vtable+0x34()   ; 隐藏
```

所以原版 HitLamp 是 **高亮层显示 3 个逻辑 tick（约 100ms）**，
底图始终在 `SongSheet.png` 上。`hit_lamp.bmp` 本身只有一张
39×45 图（背景色约 `RGB(208,145,65)`），运行时没有帧选择；
`ui.json` 的 `hit_lamp_frames=3` 实际对应 3 个显示 tick，而不是
三张独立子图。`2026-10-19-lamp-note-layout.txt` 的实测与此一致：
t=34.000 无高亮，t=35.358 音符进入窗口后出现高亮。

## 6. 气槽条/分数 `[静态+实测]`

### 6.1 气槽是分段条，不是数字

- 值：`[music+0x2D58h]`，0..59。
- 大段：`[music+0x1B0h]` 起 **5 个**对象，来自 `PopBig01..`；
  每个是 7 帧动画（`gauge_big.png` 34×266 = 7×34×38）。
- 小段：`[music+0x1C4h]` 起 **10 个**对象，来自 `PopSmall01..`；
  每个是 2 帧（`gauge_small.png` 15×34 = 2×15×17）。
- 位置（`ui.json`，本地）：
  - 大段 `x = 40/78/116/154/192, y=165`
  - 小段 `x = 39/58/.../210, y=216`
- `0x451670`：

```text
q = gauge / 10; r = gauge % 10
for i in 0..4:                      ; 5 个大段
    if i < q:
        if gauge >= 0x28:
            f = [music+2B50h]; if f == 3: f = 1
            frame = (i >= 3 ? 1 : 0) + f*2 + 1
        else:
            frame = (i >= 3 ? 1 : 0) + 1
        obj[i].vtable+0x58(frame)
    else:
        obj[i].vtable+0x58(0)
for i in 0..9:                      ; 10 个小段
    obj2[i].vtable+0x58(i == r ? 1 : 0)
```

所以气槽显示为 **5 个大段 + 10 个小段的条形**，不是“十位/个位数字”。
`gauge >= 40` 时 `0x44EF10` 还驱动 `[+2B54h]`/`[+2B50h]` 的爆闪。

### 6.2 分数

- 值：`[music+0x2D5Ch]`，上限 999,999,999。
- 对象：`[music+0x1ECh]` 起 9 个，来自 `Score00..09`。
- `score_digits.png`：18×290 = 10 个 18×29 数字。
- 位置（`ui.json`）：`x = 213,191,...,37, y=95`。
- `0x4517D0`：对第 i 位取 `(score / 10^i) % 10`，`vtable+0x58(digit)`。

## 7. 谱号 `0x44EF10` `[静态+实测]`

- 等级：`[music+0x218h]`，0..6，目标 2。
- 映射：6 = Perfect、4 = Great/Good、0 = Miss、2 = Idle。
- `0x44F250`：每 4 个逻辑 tick 向 2 移动一级（`[+2B4Ch]` 计数）。
- 绘制条件：`[music+0x21Ch] != [music+0x218h]`。
- 缩放/偏移：

```text
k = 6 - level
offX = k*0x2A / 8        ; 42/8
offY = k*0x74 / 8        ; 116/8
width  = (0x3F - offX) * 2
height = (0xAE - offY) * 2
```

即：

```text
width  = 2*(63  - k*42/8)
height = 2*(174 - k*116/8)
```

| level | 尺寸 |
|---:|---|
| 0 | 64×174 |
| 1 | 74×204 |
| 2 | 84×232 |
| 3 | 96×262 |
| 4 | 106×290 |
| 5 | 116×320 |
| 6 | 126×348 |

中心约 `(324, 586)`。两个对象 `[music+0x210h]` / `[music+0x214h]`，
均来自 `SongGclef.png`，分别用 `0x416D40` / `0x416C80` 绘制，
再把矩形追加到 `[music+0x120h]`（`SongGclef.png` 层）。
绘制后 `[+21Ch] = [+218h]`，所以只在等级变化时重画。

动态证据（`2026-10-18-clef-animation.txt`）：60fps 视频里每级 8 帧，
代码是 4 个 update tick/级，说明 30Hz 逻辑在 60fps 下被重复显示。

## 8. 歌词层 `0x4511E0` `[静态+实测]`

- 仅当 `[music+0x270h] == 2`。
- 对象 `[music+0x124h]` = `WordP`，面板 1152×38，
  运行时 y=375（form 里 OffsetY 由代码设）。
- `[music+0x2B48h]` 是水平偏移；超宽部分按视口裁剪。
- 歌词不是字符图集，而是 **GDI 文本**：
  - 先画到 1152×38 颜色条 + 2304×76 1bpp mask；
  - `0x4511E0` 末尾先 `0x4938B0`、再 `0x4936C0`；
  - `0x4938B0` → `0x491420`，选 `0x6718B0`（平均）/`0x671910`（减），
    使用 `[+228]` 表面；
  - `0x4936C0` → `0x4912C0`，选 `0x671890`（平均）/`0x6718D0`/`0x6718F0`（加），
    使用 `[+224]` 表面；
  - 加：`0x49B930` + 饱和 LUT `0x6C3CB8`；
    减：`0x49C890`（`psubusb`）；
    平均：`0x49C5D0` / `0x49C020`。
- 即 `mask/减` 先写，`color/加` 后写；与动态证据的“先饱和减、再白字加”一致。
- `[surface+0x54]` 不是每表面参数，而是全局 **MMX 支持标志**：
  `[0x703994] >> 23 & 1`（非 MMX CPU 会报
  “This CPU does not support MMX.”）。MMX 机器上 `[+54]=1`，
  所以 `0x4938B0` 走 `0x671910`（减）、`0x4936C0` 走 `0x6718F0`（加/减），
  不走平均表。
- `[surface+0x28] == 0x40` 时会改选 `0x671890`（16bit 平均）；
  文本表面默认 `+0x28=0`，不走这个分支。
- 平移次数已定位：`0x450E10..0x450EB6` 连续 **4 次**
  `0x4936C0`，源偏移为
  `(0,1) / (1,0) / (2,1) / (1,2)`，即围绕 `(1,1)` 的四邻域 ±1。
  在它之前还有一遍描边：`0x450Fxx` 把掩码边缘像素写成 `0x44`。
- 字体是系统字体（实测为 Microsoft YaHei，lfHeight=72，白色、透明底），
  不是内嵌字形图集。

所以 `WordP` 没有“字符图集”需要拆；需要复刻的是文本排版、
`0x4938B0`（mask/减）和 `0x4936C0`（color/加）的合成序列。

## 9. 绘制顺序 `[静态+实测]`

从节点树、blit 序列和实际画面交叉确认：

```text
BGPanel（背景，0..450）
  → 谱号 SongGclef（261,412 / 261,450）
  → 音符 SongNote/SongAlphabet（sheet 267..1280, 450..720）
  → HitLamp（392,450，在音符之上）
  → 光标（640,660，合成到 framebuffer 时）
WordP/歌词（64..1216, 375..413，在 sheet 之上、背景之上）
```

歌词和音符**在垂直方向不重叠**：WordP 占 375..413，sheet/音符从 450
开始，所以两者谁先画不影响画面；歌词只需在 BGA 之上。

证据：

- `clef.log` frame 2701：layer 内先 `126x38 @ (261,412)`、
  `120x270 @ (267,450)`、`6x270 @ (261,450)`，再 7 个
  `47x99` 音符；framebuffer 复合同序。
- `hitlamp.log` frame 2426：音符/长条 `47x181` 之后才 `39x45 @ (392,450)`
  的 HitLamp，说明灯在音符之上。
- `blit.log` frame 2130：音符先画到 layer `09F71020`，再由
  `SR.exe+0x92C11` 复制到 framebuffer `04FA0000`。
- 实际画面（本地 `out/game-run/now.png`）：歌词在背景区底部，
  音符/字母在下方谱面，二者不重叠。
- 长音符是 `47x181`；贴边音符会被裁成 `11x99` 等宽度。

实际 z 序由节点树顺序决定；`WordP` 的绘制回调和资源在 `SongSheet`
之后创建/绑定，倾向在音符之上，但没有同帧 `kind4 + note` trace，
仍标 `[推导/未决]`。BGPanel 在最前，背景在底层。

## 10. 未决

无。歌词四邻域平移为 `(0,1)/(1,0)/(2,1)/(1,2)` 共 4 次，
描边像素值为 `0x44`；音符/BGA 为 key=0；HitLamp 为 3 tick。

音符/字母的透明已确认是 **二值键色 key=0**，不是 alpha 混合；
歌词是 GDI 文本 + `0x4938B0`/`0x4936C0` 的 MMX 合成；
HitLamp 是单张 39×45 图，3 个显示 tick。

这些只影响像素级还原，不影响布局/时序/判定。

## 11. 像素级实现与验收规则（D-2026-12-19-01）

- **音符视口**：`0x44F370` 使用本地 `{11, 0, 1013, 270}`，即 `SheetP`
  左 11px 不属于音符视口；clone `drawNotes` 裁剪 `{sheet.x+11, sheet.y,
  sheet.w-11, sheet.h}`。
- **HitLamp**：`[0x1b38]`（仅 `delta>0` 提交）与 `[0x1b30]` 双 tick 窗口
  计算距离；`<=0x498` 置 3；显隐在 `--countdown` 前判断，因此递减到 0 的
  当帧仍亮、下一 update 隐藏。完整公式见 `D-2026-12-19-01` §2.1。
- **气槽大段**：`gauge>=40` 时每 update `timer++`，每 8 次 `anim++`
  （`>3` 归 0）；显示时 `anim==3` 映射为 1，前三点亮帧 `1/3/5`，后两
  `2/4/6`；`<40` 固定 `1/2`。
- **谱号缩放采样**：放大用 `floor(i*src/dst)`，缩小用
  `floor(((i+1)*src-1)/dst)`；最近邻（点采样）而非线性过滤。
- **Caption**：`caption_auto/demo.png` 为 256×144、1×2 帧（cell 256×72）；
  `timer += delta`，`timer > 15` 时 `-=15` 并翻转 `captionFrame`。
  原版 fixture 进入 state 3 前累计 82 delta ticks，因此 clone 预置
  `captionBlinkTicks=7`、`captionFrame=1`；91 帧 Demo 捕获翻转点为
  fixture 16/46/76。UI pack 缺 `cell/grid` 时按默认值补齐。
- **背景转场**：transition 1..4 为 16 步阶梯，
  `step=min(16, ticks/kind)`、`alpha=min(255, step*16)`，`ticks` 从激活帧
  之后累计，激活帧自身 delta 不计（`D-2026-12-19-02`）。切片 fixture 起点
  已晚于 cue 时间时，按 `floor((visual - cue.time)*30)` 预置已累计 tick。
- **Fade 幕布**：`drawFadeCurtain` 的 `bottom=fadeTicks*24` 不截到 450；
  超出背景区的部分由 canvas `{0,0,1280,450}` clip 裁剪。render compare
  以 `min(450, max(ry+rh))` 对齐原版日志。
- **歌词清空**：`@,,` 是全局空歌词事件；导入保留空文本行至各语言流，
  选中空行时 WordP 不绘制（SR01 在 100.285s、178.285s）。
- **歌词长句/多行/淡入淡出**：`song.txt` `time_words,seconds,@LANG,text,`
  的 `text` 可含内嵌逗号，解析取第 3 个逗号后全部文本并仅去掉末尾分隔逗号
  （`D-2026-12-20-05`；`parseChart` + `srchartparse_test`）。原版 WordP 为单行
  1152×38，单次 GDI 绘制后按面板裁剪，无多行换行；无逐行 alpha 淡入淡出，
  事件到达即替换/清空（SR09 99.0s fixture 5939→5940 直接跳变；state 5 的
  19 步淡出是幕布 strip，不是歌词）。
- **Auto 首帧 / 自动 Miss**：`autoFree==1` 时 `judge.update` 以当前
  `frameRawWords` 扫描自动音符；`srreplay` 同规则。原版 `0x451870` 自动
  Miss 只在 `deltaTicks>0` 时执行，并比较上一提交时间线窗口
  `committedTick`（`loWords`）：`committedTick - note.tick >= 9408 + grace`；
  clone 用 `RhythmJudge::updateWithClock`（`D-2026-12-19-02`）。
- **音符滚动**：x 以整数毫秒快照
  `currentMs=floor(words*1000/88200)` 计算，
  `x=sheet.x+hitLineX+floor((note.time*1000-currentMs)*3/10)`
  （`D-2026-12-19-03`）。
- **歌词 Word 模式**：`WordNormal(1)` 为 36px 非抗锯齿 GDI 32bpp DIB
  → 二值白字 + `#444444` 四邻域描边（opaque）；`WordHiQuality(2)` 为现有
  72px 抗锯齿 2× mask/2×2 box + 四向饱和加；API
  `buildLyricOverlay(song, language, time, wordMode, out)`。
- **BGANIM 组内帧**：`groups[].extra` 是每帧 30Hz delta tick 时长；
  激活帧 timer=0 且不计 delta，后续 `timer > duration[frame]` 时切换并减；
  SR09 group 3 `[40,30]` 已验证。没有合法 extra 的组静态第一帧。
- **角色口型**：Kuchi 透明键同时支持左上角像素色精确匹配与绿幕阈值
  `G>=200 && R<60 && B<60`（SR03 `Kuchi01` 左上角 `(255,250,228)`）；角色
  cue 用上一帧已存原始音频时间，严格 `cue.time < charRawTime`；口型相位用
  `floor(charRawTime*30)/30` + `233.333ms` + 30ms 偏移（`D-2026-12-20-02`）。
- **音符层序**：先绘制全部 note 符头，再绘制全部 alphabet 字母；重叠和弦
  不会让后一个 note 半透明边缘盖住前一个音符字母。
- **Alpha / 历史残差**：整体按 `>>8` 整数混合模型复刻，alpha=254 按 255
  覆盖度处理（`ia=(a==254)?255:a`）；`sheet.png` 右列 `alpha=254` 的
  原版历史残差被压到最多 1~2 LSB。原版对照容差：默认 tolerance=1；仅
  `hit/trans/trans12_full2/trans4/lyrics/lyricend/sr09_bganim*/sr09_cycle/
  sr09_empty_press/sr03_echar/sr03_lyric_empty*` 允许 x=1279 单列 ≤2；
  `clear/capdemo/fail/fail_overlay/retry/abort` 全部 ≤1（不恢复全局
  tolerance=2；`fixture_pixel_verify.py --original`，现 20 个用例）。
- **生产歌词层**：SDL/GL 后端实现 `drawLyricOverlay`（CPU 读回 + 精确
  sat_sub/sat_add 合成）；Windows 关闭 ImGui 近似歌词，非 Windows 保留
  fallback。GDI/DIB 初始化失败时 `nativeLyricsSupported()` 返回 false，
  自动回退 ImGui 文本，不会静默丢失歌词层。

## 12. Free Play 全屏遮罩与加载过场 `[静态+实测]`（D-2026-12-23-03/04）

- **进入 Reader**：`0x4032F0` 内 `0x40352E` `push 0x14; call 0x433340` →
  `0x433010` style `0x14` → `FadeMask07_Swirl.bmp`（`Swirl`）；旧画面为黑。
- **进入 Song Select**：Title 点击 Free Play 或 Reader 返回外层 state 7
  `0x467F10` 内 `0x46802F` `push 0x1B; call 0x433340` → style `0x1B` →
  `FadeMask14_Windmill.bmp`（`Windmill`）；Title→Select 的旧画面为黑，
  Reader→Select 的旧画面为 Reader state-5 最终关闭幕布帧。Title→Select 与
  Song Select→Title 也使用同一 Windmill 以黑底揭示目标页。
- **stub/算法**：`0x433340` → `0x414240`/`0x422AA0`/`0x422C00`/`0x497E90`/
  `0x4998F0` → `0x433010(style, from, to)` → `0x422D30`/`0x4230F0`；
  mode 9 动态循环 `0x414430` → 类型 `0x0E` `0x4150F0` → `0x413DD0`。
  `0x433010` 跳表 `0x4332F4` 将 style `0x0D..0x1F` 映到 `FadeMask00..18`
  共 19 张 BMP；进度控制器 `0x4231B0`：`+0x14 = (+0x0C * +0x10)/100`，
  传入 duration/speed 通常 `100`，`+0x10` 按 delta 累加。
- **阈值**：`p` 每 30Hz tick +1；`p=0..31` 时 `threshold = p*8`，新画面
  可见条件 `mask > 255 - threshold`（即 `mask + threshold > 255`）；
  `p>=32` 全显示新画面；约 32 tick ≈ 1.07 s。渲染叠加旧画面 RGBA：
  已揭示像素 `alpha=0`、未揭示 `alpha=255`，RGB 为旧帧颜色；`p=0` 全旧帧。
- **遮罩资源**：原版为 1280×720 8-bit grayscale BMP；Swirl 54..255 中心亮；
  Windmill 0..255、水平中线 `y=360` 全 255、围绕 `(640,360)` 的八叶径向
  锯齿。`default` 包用 `generate_default_ui.py` 数学公式生成的 1280×720
  8-bit PNG 等价替代（不嵌入原版字节），`original` 仅本地导入 BMP。
- **加载卡过程**（原版 `Wait.bmp`/`now_loading`，`0x41cb70` 初始化时载入
  `Wait.bmp` 至 `[app+0x138]`）：菜单切换先做线性 crossfade：
  `out = (1-f)*old_scene + f*WaitFrame`，`f=t/N`；`WaitFrame` 是黑底
  `1280x720`，左上加原版 240×72 卡（`Wait.BMP` 顶部 `240x72`，位置
  `(1024,632)`，黑底、`Now Loading` 白字、右侧吉祥物、下划线）；`t=N` 显示
  完整卡，下一 tick 进入纯黑等待；随后以 `Windmill` 从黑底揭示目标页。
  实测（本地 gitignored `out/fade_probe*`、`out/probe_title_exit*`）：
  - Title→Song Select：fade `N=32` tick、纯黑 `4` tick、Windmill `32` tick；
  - Song Select→Title：fade `N=16` tick、纯黑 `3` tick、Windmill `16` tick
    （返回 Title 路径进度为 2×；同一 Windmill 32 进度在 16 tick 内完成）；
  - Song Select→Reader：fade `N=32` tick、纯黑 `19` tick（实际加载等待，
    clone 用固定测量值做确定性等待）、Reader `Swirl` `32` tick；
  - Reader→Song Select：不经过 Wait 卡，关闭幕布后直接 Windmill `32` tick。
  返回 Title 的加速路径及 black hold 为动态捕获实测；fade 阶段 Wait 卡和旧
  场景由同一线性权重混合（回归拟合 sum≈1，旧场景/黑底/卡白字系数和 1）。
- **实现契约**：交互式 Reader 入口以 `fade_swirl` 从黑底叠加揭示 Reader；
  flow `Done`（或 Esc 退出）在 present 前捕获最终关闭幕布/Reader 帧，present
  后以 `fade_windmill` 开始退出遮罩，resumed Song Select 绘制在叠加层下并
  按 `p` 揭示；Title→Select 与 Select→Title 使用 `now_loading` 线性 crossfade
  + 黑场 + `fade_windmill` 从黑底揭示，并按 `loading.start/tick/phase/end`
  记录 trace；首次实际绘制启动计时（保证显示 `p=0` 和 `f=0`）；SDL/GL 同一
  `AppSession` 叠加纹理与帧读回，不依赖 ImGui；`--fixture`/`--screenshot`/
  `--calibrate`/`--menu-shot`/`--menu-auto-quit`/`--menu-tick` 跳过或禁用过场
  保持确定性。既有 state-5 纵向 `drawFadeCurtain` 是独立层，继续保留。
- **遮罩/加载卡资源**：原版遮罩为 1280×720 8-bit grayscale BMP；Swirl
  54..255 中心亮；Windmill 0..255、水平中线 `y=360` 全 255、围绕 `(640,360)`
  的八叶径向锯齿。`default` 包用 `generate_default_ui.py` 数学公式生成的
  1280×720 8-bit PNG 等价替代（不嵌入原版字节）及自有 240×72 `now_loading.png`；
  `original` 仅本地导入 `FadeMask07/14` BMP 与 `Wait.BMP`（39 张纹理）。
- **动态捕获**（本地 gitignored `out/fade_probe*`、`out/probe_title_exit*`）：
  入口 Song Select 先 crossfade 到 Wait 卡（tick1..32）再黑屏后 Swirl 揭示
  Reader；Title→Free Play 与 Song Select EXIT→Title 也经过同一 Wait 卡与
  Windmill；退出帧按 mask 阈值分类误差约 0.15%（JPEG 近似）。
