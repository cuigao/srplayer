---
status: draft
confidence: high (坐标/尺寸/谱号动态) / medium (其他动画细节)
evidence: [D-2026-10-18-02, D-2026-10-18-04, D-2026-10-18-13, D-2026-10-18-14, D-2026-10-19-02, D-2026-10-19-05]
---

# 05 渲染与布局

## 逻辑分辨率

```text
1280×720
```

## 主要控件

| 控件 | 位置 | 尺寸 | 作用 |
|---|---|---|---|
| `MusicPanel` | 全屏 | 1280×720 | 根面板 |
| `BGPanel` | (0,0) | 1280×450 | 背景动画 |
| `SheetP` | (267,450) | 1013×270 | 五线谱/音符 |
| `ScoreFrameP` | (0,450) | 267×270 | 分数/气槽 |
| `HitLamp` | (392,450) | 39×45 | 判定灯 |
| `GClef` | (261,412) | 84×232 | 高音谱号 |
| `WordP` | (64,375) | 1152×38 | 歌词（由录像确认 y≈375） |
| `TitleP` | (361,137) | 562×220 | 标题 |
| `CaptionPanel` | (512,60) | 256×72 | AUTO/DEMO |
| `FrameTop` | (46,0) | 1185×59 | 上边框 |
| `FrameBottom` | (46,434) | 1185×16 | 下边框 |
| `FrameLeft` | (0,0) | 46×459 | 左边框 |
| `FrameRight` | (1231,0) | 49×459 | 右边框 |

## 五线谱

`SongSheet.png`：1013×270。

五条线：

```text
y = 63, 95, 127, 159, 191
```

间距 32px。

## 音符

`SongNote.png`：205×198 = 5 列 × 2 行，每格 41×99。

纵向位置（`index % 10`）：

```text
0:130  1:114  2:98   3:82   4:96
5:80   6:64   7:48   8:82   9:96
```

类型（选择 10 个格子）：

```text
0:0  1:1  2:2  3:3  4:8
5:7  6:6  7:5  8:3  9:8
```

## 字母贴图

`SongAlphabet.png`：410×105 = 10 列 × 3 行，每格 41×35。

字母按**轨道索引**排列，不按物理键盘行排列：

```text
行1（轨道 0..9）：  A S D F J K L : G H
行2（轨道 10..19）：Q W E R U I O P T Y
行3（轨道 20..29）：Z X C V M < > ? B N
```

音符绘制时，先画全部 `SongNote.png` 符头，再画全部对应轨道字母
（两遍绘制；同一和弦/重叠音符处顺序可见，SR09 137.003s `U`+`D` 捕获
`D-2026-12-20-02`）。  
字母是白色字形，颜色来自音符贴图。

音符图集有两排方向：

```text
cell 0..4：符头在下方，字母 y 偏移约 59
cell 5..9：符头在上方，字母 y 偏移约 0
```

Hard 谱面保留完整 lane 0..29：

```text
音符几何 index = lane % 10
字母 cell      = lane
```

因此字母始终跟着符头，而不是落在符杆上。

> 录像观察：SR03 中 Q/O/I/U/R/K/J/S 等字母都直接叠在音符头上，确认该贴图不是单独的键盘面板。

绘制位置：

```text
x = 124 + (t_note - t_now)/294   （SheetP 内部）
y = y_table[index % 10]
```

单元宽 41，判定灯宽 39，判定线在 x=124。

同一 `tick` 的多行谱面是 chord；每行独立绘制，不合并。SR03 Hard 共 29 个
chord 组，已验证 P/Q 这类同 tick 双音符会落在相同 x、不同 y。

## 分数/气槽

`ScoreFrameP` 267×270：

- 9 个分数数字：`Score00`~`Score08`，18×29，y=95；
- 5 个大圆：`PopBig00`~`PopBig04`，34×38，y=165；
- 10 个小圆：`PopSmall00`~`PopSmall09`，15×17，y=216。

`SongScore.png` 的单元格背景是分数面板颜色（约 `RGB(63,65,70)`），不是透明。
渲染时要以首像素为背景色做 alpha mask，否则前导零周围会出现深色方块。

气槽：

```text
大圆数量 = gauge / 10
小圆数量 = gauge % 10
```

满分 59 = 5 大 + 9 小。

## 动画

- `SongPopLarge.png`：7 帧，34×38，大圆点亮/爆闪。
- `SongPopSmall.png`：2 帧，15×17，小圆点亮。
- `SongScore.png`：10 帧，18×29，数字 0~9。
- HitLamp：`TMusicUnit+0x220` 是计数器。音符有效且距当前时间 <= 1176 words
  （`0x498`）时设为 3，每个 update tick 递减；到 0 时关闭高亮。
  `sheet.png` 已包含灯座，`hit_lamp` 是高亮叠层。
  **1176 就是 Perfect 判定边界**（`ad <= 1176`，±13.33ms）；同一函数
  `0x451A27` 还用 `0x24c0`（9408 = Good 边界）做自动 Miss/可判定范围。
  所以灯亮表示“现在有音符落在 Perfect 窗口内”，不是“音符可判定”。
  **样式**：就是 `SongHitLamp.bmp`（39×45，无 alpha）原图，不透明整块拷贝，
  无 tint/缩放/多帧；`hit_lamp_frames=3` 是计数器，不是帧数。
  `ui/default` 里的 `hit_lamp.png` 是占位图，需用 `ui/original`。

## 谱号动态动画

谱号不是固定 1.5×，而是随判定反馈连续变化。

### 状态

`TMusicUnit+0x218` 是反馈等级：

| 等级 | 含义 |
|---:|---|
| 6 | Perfect |
| 4 | Great |
| 0 | Good / Miss |
| 2 | 空闲 |
| 1/3/5 | 向 2 过渡的中间状态 |

`TMusicUnit+0x21c` 记录上次绘制的等级；只有等级变化时才重绘谱号。

判定→等级由 `0x4521D8` 的跳表选择（表项 = `0x45208A,0x45208A,0x452102,
0x452174`）：Good/Miss → `0x452093` 置 0，Great → `0x45210B` 置 4，
Perfect → `0x45217D` 置 6。所以“击键正确变大、错误缩小”成立，
且 Good 与 Miss 是同一档（都缩到最小）。

### 衰减

`0x44F250`：

```text
每 4 个 update tick，等级向 2 移动 1 档：
  6 -> 5 -> 4 -> 3 -> 2
  4 -> 3 -> 2
  0 -> 1 -> 2
```

`TMusicUnit+0x2B4C` 是 4-tick 计数器。命中时重置为 0。

动态日志确认：每次调用 `0x44F250` 的 `delta` 为 1；等级每 4 次调用变化一档。

### 尺寸

`0x44EF10`：

```text
delta = 6 - level
width  = 2 * (63  - (delta * 42)  / 8)
height = 2 * (174 - (delta * 116) / 8)
```

整数除法按正数截断。

| 等级 | 尺寸 |
|---:|---:|
| 0 | 64×174 |
| 1 | 74×204 |
| 2 | 84×232（贴图原生尺寸） |
| 3 | 96×262 |
| 4 | 106×290 |
| 5 | 116×320 |
| 6 | 126×348（1.5×） |

### 绘制方式 `[实测]`

`0x44EF10` 先清空 GClef 面板缓冲（`0x4959F0`），再用**单次最近邻缩放**
`0x416C80`(8bpp) / `0x416D40`(32bpp) 把 84×232 源图画到等级尺寸；
不是分段绘制。`(261,412,126,38)` 是 dirty band。见 D-2026-12-09-09。

### 锚点

`GClef` 面板：

```text
x=261, y=412, w=126, h=348
center = (324, 586)
```

缩放后的谱号以 `(324,586)` 为中心：

```text
left = 324 - width/2
top  = 586 - height/2
```

因此：

- level 2：左上 `(282,470)`，84×232；
- level 5：左上 `(266,426)`，116×320；
- level 6：左上 `(261,412)`，126×348；
- level 0：左上 `(292,499)`，64×174。

底部超出 720 是原版行为，会被画布裁切。

### 录屏验证

在 60fps 录屏中检测到：

```text
level 2 -> 6 -> 5 -> 4 -> 3 -> 2
每档约 8 个视频帧
```

截图帧中：

- 20s / 60s：谱号约 116×320（level 5）；
- 120s：谱号 84×232（level 2）。

这与尺寸公式和中心锚点一致。

### 动态日志验证

用 x32dbg 在 `SR.exe+0x4EAA1`（调用 `0x44F250` 的 `call`）记录 1077 次调用：

- `delta` 全部为 1；
- 计数器按 `0 → 1 → 2 → 3 → 0` 循环；
- 等级每 4 次调用变化一档；
- Perfect `6 → 5 → 4 → 3 → 2`、Great `4 → 3 → 2`、Good/Miss `0 → 1 → 2` 都严格为每档 4 次调用。

60fps 录屏中每档约 8 帧，因此：

```text
4 次 update 调用 = 8 个渲染帧
1 次 update 调用 = 2 个渲染帧
```

对应：

```text
30Hz 谱号反馈逻辑 + 60Hz 渲染
```

> x32dbg 日志中的 `time` 间隔受断点开销影响（整体约 15 次调用/秒），
> 不能用于反推未附加调试器时的真实帧率；帧率结论来自“4 次调用/档”与
> 60fps 录屏“8 帧/档”的组合。

## 背景/标题/幕布

- 背景帧 `01.png`~`30.png`，1280×?，由 `Anime_xx.txt` 的 BGPIC 切换。
- `songbg_xx.png` 为基础背景。
- `BGANIM` 定义背景帧组（如 `bg0[0-1].png`），由时间轴切组。
  组内循环按 `extra` 中每个帧的 **30Hz delta tick 时长** 驱动
  （`D-2026-12-19-03`）：
  - 激活帧把 timer 置 0 且不消耗该帧 delta；后续每帧
    `timer += deltaTicks`，当 `timer > duration[current]` 时
    `timer -= duration[current]` 并前进到下一帧；
  - SR09 group 3 `extra=[40,30]`：`bg06` 40 ticks、`bg07` 30 ticks；
  - 没有合法 `extra`（数量不足或非正）的组保持第一帧静态
    （SR03/05/07 的重复帧组本身无视觉差别）；
  - `--bganim-frame-ms <ms>` 仍保留为实验覆盖（时间公式），默认关闭。
  - 切组：`transition==0` 的 BGANIM 组（SR09 98.30、106.50）在 30Hz scene
    tick 时钟上生效；带 transition 的 BGANIM 组（1.001、11.45、35.62、51、
    83.575、135.5）用当前帧原始音频 `timeSeconds` 与 `cue.time` 比较门控
    （`D-2026-12-20-02`；不是 floor 30Hz visual 时钟）；进入后
    `transition 1..4` 仍用 §背景转场 的 16 步 delta tick 阶梯。
  - `anime.json` 的 `groups[].extra` 原样保存这些参数。
- 各组帧是否真的不同（用 SHA-256 比对实际资源）：

```text
SR03  4 张 / 2 个不同   （两组各有一对完全相同的帧）
SR05  4 张 / 2 个不同
SR07  4 张 / 2 个不同
SR09  8 张 / 5 个不同   （group 3 的 bg06/bg07 不同，是唯一真正会动的组）
```

因此 SR03/05/07 里"只画第一帧"与"循环播放"没有视觉差别；SR09 才有区别。
- `ECHAR00` / `CHAR00` 定义人物口型帧组和状态时间轴；位置来自 `POS00`。
  - Kuchi 色键同时支持两路：与左上角像素色精确相等，或绿幕条件
    `G>=200 && R<60 && B<60`（兼容 `(0,255,0)`、`(0,200,0)`；SR03
    `Kuchi01` 左上角为 `(255,250,228)`，见 `D-2026-12-20-02`）。
  - 角色时钟（`D-2026-12-20-02`）：主循环 scene/character 更新早于 music
    update 刷新流位置，因此组选择用**上一帧已存原始音频时间**
    `charRawTime`，严格 `cue.time < charRawTime`；口型相位用
    `floor(charRawTime*30)/30`，`elapsed = max(0, charVisualTime - active.time
    + 30ms)`，帧长 `233.333ms`。
  - 原实现使用当前帧 floor visual 时钟会在 SR09 2088/2140/5018/6458、
    SR03 8154 等边界帧差一帧；新规则经 `sr09_cycle` 225 帧与 `sr03_echar`
    172 帧捕获验证。
- `Kuchi01` 的 10 帧循环形状为 4 张口 / 2 闭口 / 2 张口 / 2 闭口；
  60Hz 录屏帧数为 `56 / 28 / 28 / 28`，即每个 `S266` 约 `233.333ms`。
  读谱器默认使用 `233.333ms` + `30ms` 起始偏移。
  [推测] 在 30Hz update 下约等于 7 个 tick。
- `CHAR00 group 1` 区间内嘴型连续循环；`group 0` 区间嘴型闭合，
  不能跨 `group 0` 继续外推。背景 BGANIM 与嘴型状态相互独立。
- `curtain_xx.png` 562×220 为幕布上的曲名 logo（`title` 面板 361,137），
  带 alpha；`songtitle_xx.png` 528×216 是结算/曲目卡，不用于开场。
- `songname_xx.png` 268×50 是选曲列表的曲名条（带角色头像），不是开场左上角的
  「♪ 曲名」文字。左上角文字烘焙在背景图 `songbg_xx.png` 内（D-2026-12-20-08）。
- `SongCurtain.png` 1280×72 = 3 帧 × 24px。开场共 19 条幕布（`curtain.00..18`），
  主体按第 0 帧每 24px 纵向平铺，底部 52px 用第 20..71 行做扇贝金边。
- `SongCapAuto.png` / `SongCapDemo.png` 为 AUTO/DEMO 提示。

## 歌词字体

原版中文版用**无衬线（黑体）**渲染歌词：白色字身 + 深色描边，居中于 word panel 顶部。

读谱器默认字体顺序已改为：

```text
C:/Windows/Fonts/simhei.ttf     (黑体，最接近原版)
C:/Windows/Fonts/msyh.ttc
C:/Windows/Fonts/simsun.ttc     (宋体，衬线，明显不同)
```

之前默认取 SimSun，与参考录屏差异明显；改为 SimHei 后字形风格一致。

以 SR03 第 2 句（song 35.4s）对比参考录屏（1920×1080 裁剪客户区 8,31）：

```text
参考：文字宽约 420px，高约 35px，纵向 393..427
读谱器：宽 465px，高 31px，纵向 390..420（30px 字号 + 2px 描边）
```

两者居中位置一致（中心 x≈638），但参考字体**更窄更高**，推测原版用的是另一种
更紧凑的黑体（`[推测]`）。当前保留 30px，未按单帧强行拉伸。

日语歌词需要 `--font C:/Windows/Fonts/msgothic.ttc`（SimHei 的假名覆盖不完整）。

## 背景转场（D-2026-12-19-02 修正）

`Anime_xx.txt` 的 BGPIC / BGANIM 都带 `transition` 参数。原版 framebuffer
密集捕获证明 transition 1..4 共用同一套 16 步阶梯，由 **30Hz delta tick**
驱动：

```text
transition 0    瞬时切换
transition 1..4 ticks = 激活帧之后累计的 deltaTicks（激活帧自身 delta 不计）
                step  = min(16, ticks / kind)   // 整数除法
                alpha = min(255, step * 16)     // step=16 -> 255
```

每帧先不透明画上一张，再用 alpha 叠当前张。总时长 `16 * kind / 30 s`：

```text
type1 ≈ 0.533 s    type2 ≈ 1.067 s    type3 ≈ 1.600 s    type4 ≈ 2.133 s
```

BGANIM 的 `transition!=0` 切组门控用当前原始音频 `timeSeconds`（见上节），
BGPIC/BGPANEL 仍走 visual 时钟；`transition==0` BGANIM 走 scene tick 时钟。

捕获证据：65.5s（type1）ticks 1→16、2→32、…、15→240；89.8s（type2）
ticks 2→16、4→32、…、32→255；111.5s（type2）激活帧 `delta=1` 不累计。
97s（type4）24 帧捕获与公式逐像素一致。早期录屏把 type1 看成连续淡入，
实际是 1 tick/步的 16 阶，录屏帧率下不易分辨。

复刻实现（`drawBackground` / `ReaderView::backgroundTransitionStep`）：

- 完整运行从 cue 激活帧开始累计；激活帧不消耗自己的 delta。
- 切片 fixture 若从 cue 时间之后开始（如曲末 199s 的 clear/retry 捕获），
  用 `floor((visualTimeSeconds - cue.time) * 30)` 估算已累计 tick，再套同一
  公式，避免把已经结束的转场误当成第 0 步。
- `--bganim-fade-ms` 仍可覆盖（实验用）；`bganimFadeSeconds > 0` 时走旧的
  时间插值路径。
- 注意：从曲中切片运行的 fixture 起始 BGA 历史固定为 `songbg_cn`，不能
  用于推演转场；转场证据都来自 `retry_a+0ms` 从 0 开始的完整 fixture。

## 开场幕布与标题（已实现，RE 确认）

### 引擎状态机

`SR.exe 0x44E8B2` 是音乐单位的开场分支，两个子状态（`[esi+0x13c]`）：

```text
子状态 0  闭合保持。计时器 [esi+0x140] < 0x3C (60) 时等待；
          到 60 后子状态=1、计时器=0。
子状态 1  每 tick 计时器先 +1，然后：
            t >= 0x15 (21)  → 0x44E98D，检查后 Play(0)（0x44E9F5）
            t <  0x15       → edi = 18 - t
                              curtain[edi]   置帧 1
                              curtain[edi+1] 置帧 2（扇贝金边）
                              curtain[edi+2] 复位
            t <  0x10       → title.y = 0x71 - 24*t
```

`curtain[i]` 是 `[esi+0x150 + i*4]`，y = i*24。计时器在判断前自增，所以：

- 第一个 opening tick 是 t=1：标题 y = 113-24 = 89，幕布下沿不动；
- t=2 起下沿每 tick 上移 24px（`hidden = t - 1`）；
- t=19 时最后一条收完，t=21 开始放音频。

### 与录屏对齐

用画面测得的视频↔歌曲偏移是 `video = song + 12.83`（音频时钟）。之前
note 对齐用的 `12.921` 包含了约 90ms 的输入/显示延迟，不能用于开场逐帧比较。

```text
video 12.167  song -0.663   t=1  下沿 450，标题跳到 y=89
video 12.200  song -0.630   t=2  下沿 426
video 12.300  song -0.530   t=5  下沿 354
video 12.400  song -0.430   t=8  下沿 282，标题被顶部装饰条遮挡
video 12.750  song -0.080   t=18 下沿 66
video 12.800  song -0.030   t=19 完全打开
video 12.920  song  0.000   t=21 Play(0)
```

读谱器实现：

```text
intro      = 81/30 = 2.7s
openStart  = intro - 20/30
tickIndex  = floor((elapsed - openStart) / (1/30))
hidden     = clamp(tickIndex, 0, 19)
titleY     = 137 - clamp((tickIndex + 2) * 24, 0, 480)
```

`--intro <秒>` 改长度，`--no-intro` 关闭。pre-roll 期间判定不更新、音频不启动；
音频在 `intro` 结束的那一帧才 `seek(0) + play()`。

### 纹理

`SongCurtain.png` 1280×72，参考帧 12.00 与第 0 帧平铺（每 24px）逐像素平均差 3.4，
所以主体不平铺拉伸；底部 52px 用 `[20,72)` 行覆盖（扇贝边 + 金边）。

曲名 logo 用 `curtain_xx.png`（562×220，alpha），画在 `title` 面板；参考帧
12.0 的白色文字 bbox `(571..713, 226..268)` 与实现完全一致。

## 待确认

- 原版纹理过滤：已确认最近邻点采样；缩小使用右边界内缩公式（见
  `D-2026-12-19-01` §2.4）。
- alpha 混合模式：整体 `(src*a + dst*(256-a)) >> 8` 模型，`sheet` 右列
  历史残差与 1-LSB 细节见 `D-2026-12-19-01` §3。
- 音符灰色/彩色 tint 的实现。
- 歌词文本渲染按 Word 模式分两条 GDI 管线（`D-2026-12-19-03`）：
  - **WordNormal (`1`)**：Microsoft YaHei 36px quality=3（非抗锯齿），
    画到 1152×38 32bpp DIB；二值白字 + 1px 四邻域 `#444444` 不透明描边；
  - **WordHiQuality (`2`)**：Microsoft YaHei 72px quality=4（抗锯齿），
    2304×76 8bpp mask → 2×2 box 下采样成 1152×38 base，再做四向平移饱和加
    描边，`sat_sub(dst,outline)+base` 合成；
  - `WordOFF (0)` 不绘制、不加载。
- 歌词长句/多行/淡入淡出（`D-2026-12-20-05`）：
  - `song.txt` 歌词行 `time_words,seconds,@LANG,text,` 的 `text` 可含逗号；
    解析取第 3 个逗号后全部文本并仅去掉末尾分隔逗号（`parseChart` 已修正，
    `srchartparse_test` 覆盖）。
  - 原版 `0x450B00` 单次 GDI 单行文本重绘，无换行/多行布局；`0x4511E0` 仅按
    `WordP` 1152×38 面板裁剪，超宽长句水平截断。
  - 歌词没有 alpha 淡入/淡出：事件 tick 瞬时切换或 `@,,` 清空；SR09 99.000s
    fixture 5939→5940 歌词 ROI 由 2045 个差异像素直接归零。state 5 的 19 步
    淡出是幕布 strip，不是歌词。
- 原版音符 x 位置使用整数毫秒快照
  `currentMs=floor(words*1000/88200)`：
  `x = sheet.x + hitLineX + floor((note.time*1000 - currentMs)*3/10)`；
  直接用 raw tick/294 会在整数毫秒音符上出现 1px 浮点下溢偏差。
- `WordP` 的视觉位置来自 `layout.word_panel`（`y=375`），合成到
  `(x, y+12)`（原版 y=387），行高 38、宽 1152。
- 开场左上角的「♪ 曲名」文字：**已闭合（D-2026-12-20-08）**，不是引擎文本，
  而是烘焙在 `bg/songbg_<lang>.png` 左上角（SR03 实测 bbox `(66,67)..(155,95)`，
  白色像素阈值>200；英文 `songbg_en.png` 为「♪ Secret」）。Reader 按语言绘制
  `songbg` 即显示，随 `songbg→bg00` transition 4 淡出；无需运行时文本层。
  不属于菜单按钮文字（Title/SongSelect 的按钮文字烘焙在 `Title*.png`/`SSelBtn*.png`
  帧中，无运行时文本层，D-2026-12-20-05）。

## 像素级验收补充（D-2026-12-19-01 / 02 / 03）

- 逻辑分辨率 1280×720；`PixelCanvas` 以 BGRA 输出（alpha=0），与原版
  framebuffer dump 同布局，比较只看 RGB。
- 关键视觉规则：
  - 音符视口 `{sheet.x+11, sheet.y, sheet.w-11, sheet.h}`；
  - 音符 x 用整数毫秒快照 `currentMs=floor(words*1000/88200)`：
    `floor((note.time*1000-currentMs)*3/10)`；
  - HitLamp 计数窗口 `[prevTick, currentTick]`，阈值 `0x498`，显示判定
    在递减之前；
  - 气槽大段在 `gauge>=40` 时按 8 update/帧循环；
  - 谱号按等级尺寸公式缩放，最近邻采样的缩小公式带 `-1` 内缩；
  - Caption 1×2（256×72），`timer>15` 翻转；fixture 进入 state 3 前累计
    82 delta ticks，故预置 `captionBlinkTicks=7`、`captionFrame=1`；
  - 歌词清空 `@,,` 清空 WordP；WordNormal（36px 非抗锯齿 + 0x44 四邻域 opaque）
    与 WordHiQuality（72px 抗锯齿 + 2x mask/2x2 box + 四向饱和加）分两条管线；
  - 背景 transition 1..4 为 16 步阶梯，`step=min(16, ticks/kind)`、
    `alpha=min(255, step*16)`，激活帧 delta 不计；
  - BGANIM `extra` 为每帧 30Hz delta tick 时长（SR09 group3 [40,30]）；
  - Fade 幕布按 `bottom=fadeTicks*24` 继续推进，由 `{0,0,1280,450}`
    背景裁剪区裁掉超出部分（不把 bottom 截到 450）。
- 原版像素容差（`fixture_pixel_verify.py --original`）：
  - 默认 tolerance=1；只有
    `hit/trans/trans12_full2/trans4/lyrics/lyricend/sr09_bganim*`、
    `sr09_cycle/sr09_empty_press/sr03_echar/sr03_lyric_empty*` 允许
    `x=1279` 单列 ≤2（`sheet.png` alpha=254 历史残差）；
  - `clear/capdemo/fail/fail_overlay/retry/abort` 全部 ≤1，连 x=1279 也
    不允许 2；
  - 不再使用全局 tolerance=2。
- 回归入口：`fixture_pixel_verify.py`（离线 default UI A/B+基线；20 个
  `--original` 本地捕获用例，含 SR09 全周期 225 帧、SR03 口型 172 帧、
  SR03 空歌词 WordNormal/HQ 各24 帧）；`fixture_verify.py --pixel[/--pixel-original]`
  同时运行 `default_menu_verify.py`（default UI Title/Select/Option 双后端确定性
  SHA-256 基线及 SDL/GL 同帧 ≤1）、`reader_backend_verify.py`（SDL vs OpenGL 同一帧
  像素 max ≤1；共 6 个用例，覆盖 native lyric WordNormal/Off/HQ 与 AutoFree）与
  `continuous_app_verify.py`（`--app-trace` 断言单窗口 create/destroy 各一次，
  覆盖 menu→reader→menu 的 fixture 与真实渲染路径，D-2026-12-20-17/18/19）、
  `ui_pack_verify.py`（default 包可复现与 original/default 语义一致，D-20）与
  `song_import_verify.py`（乐曲完整解包/无 PAK 引用，D-21）。
