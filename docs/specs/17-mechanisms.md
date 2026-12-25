# 17 · 原版机理分析（渲染 / 判定 / 播放）

- 状态：P0/P1 完成，P2 主要机理已闭合（2026-12-26 更新见下）
- 关联：`adr/0008-analysis-runtime-separation.md`、`adr/0009-text-rendering-tiers.md`
- 时钟全景：`specs/18-clock-loops.md`
- 当前多时钟/判定口径：`specs/22-timing-model.md`、`specs/03-rhythm-rules.md`
- 目标：把原版的关键机理变成可复现的事实，再决定"精确复刻 / 导入期烘焙 / 接受差异"。

## 0. 2026-12-26 状态注记（后文未决项请先对照）

后文 §3 的“待回答/未确定”保留了当时的研究状态，其中以下各项已由后续
动态验证闭合，阅读时以本表为准：

| 原待确认项 | 当前结论 | 证据 |
|---|---|---|
| `MusicTimingMode` WAVE/TIMER | 默认 WAVE 读流位置 `>>1`；TIMER 用 timer-ms 累加 `[app+0x328]`×88.2；当前实现支持 `--music-timing` 实验切换 | D-2026-12-20-04 |
| DInput8 输入路径/延迟 | DInput 缓冲 + 30Hz 扫描；实测输入到判定中位 15ms（0/15/16/31/32ms）；SDL2/DirectInput probe 25/30 键/和弦一致 | D-2026-12-20-03、D-2026-12-21-03 |
| 空按/错 lane/已判/未入窗 | 无候选 keydown 进入 `0x45208A` Miss（气槽-1、连击清零、分数不变）；同扫描同 lane 只消费一次 | D-2026-12-20-01、D-2026-12-20-13 |
| 判定窗口 `[lo,hi]`/阈值/边界 | 统一物理模型：original/legacy 30/40ms `[lo,hi]` + 1176/4704/9408 words 阈值；precise 单点；阈值/scan pad 已可配置 | D-2026-12-15-06、D-2026-12-24-08、D-2026-12-25-05/06 |
| `now` 缓存 `+0x1B30` 偏差 | cached-now 滞后约 6.1ms；`now-nowLo` 0–40ms 是观测锚点不是物理窗口宽度 | D-2026-12-24-08 |
| 全屏/放大/滤镜与窗口量化 | 原版全屏 D3D9 `Reset(Windowed=0)` 到 1280×720，GPU/显示器缩放；clone 保留桌面全屏+双线性并可选 GL 滤镜 | D-2026-12-24-02/03/04 |
| 输出延迟绝对值 | 仍受本机 loopback 缺失限制；clone 提供 submitted/audible/bufferLatency 与 `--output-latency-ms` | D-2026-12-20-04、`specs/04` |

仍属开放/环境相关的内容：原版绝对输出延迟、真实显示器刷新率下 `FULL`
长时表现、部分硬件/系统相关的宿主 stall 长尾（vision 验证中已量化并归因，
见 `specs/24-vision-verification-summary.md`）。

## 1. 方法

```text
静态    PE 导入表/字符串、Ghidra 反汇编、RTTI/虚表
动态    注入 DLL：IAT/vtable hook + 逐 draw/clock/input trace
对照    无损录屏、资产探针、配置 A/B
验证    trace 重放 / 判定回放 / 时钟回放
```

分析工具仅在 `tools/win32/`，不进入运行时（ADR-0008）。

## 2. 已有静态证据

| ID | 证据 | 结论 | 等级 |
|---|---|---|---|
| REN-001 | 仅导入 `Direct3DCreate9` / `Direct3DCreate9Ex` | 最终呈现走 D3D9 | 静态 |
| REN-002 | `CreateDIBSection` `BitBlt` `StretchBlt` + `AlphaBlend` `TransparentBlt` | 存在 GDI 2D 合成 | 静态 |
| REN-003 | `CreateFontIndirectW` `ExtTextOutW`；`0x86` charset；`Microsoft YaHei`、`NSimSun`（VA `0x681998` / `0x6819A8`） | 字体用 GDI 创建，但逐帧无 `ExtTextOutW`；文本是引擎自定义字形栅格化 | 静态+动态 |
| REN-004 | 字符串 `Direct3D - BackBufferTexture Fail` / `BackBufferImage Fail`；`tex1` lock 一次后保留指针 | 软件 framebuffer → D3D9 纹理 | **动态确认** |
| REN-005 | 无 `d3dx9`、无 `vs_/ps_` 字符串；每帧只有 1 个 `DrawPrimitiveUP` | 固定管线 + 单 quad，无着色器 | **动态确认** |
| REN-006 | `quartz.dll` 创建 `tex4/5/6` 并每帧 `StretchRect` | 菜单/开场走 DirectShow 视频，独立于曲目画面 | **动态确认** |
| REN-007 | `tex1` 1280x720 A8R8G8B8 usage=512 pool=0；lock pitch=5120；alpha=0 | 软件合成 framebuffer 按 RGB 使用 | **动态确认** |
| AUD-001 | `DSOUND #11` = `DirectSoundCreate8` | 播放走 DirectSound8 | 静态 |
| AUD-002 | DSound buffer 192000 B / 48 kHz / stereo / 16-bit；`ResampleDmo` 加载 | 1 秒流式 buffer，重采样到 48k | 动态 |
| TIM-001 | `timeSetEvent` / `timeGetTime` / `QueryPerformanceCounter` | 30Hz 更新可能由多媒体定时器驱动 | 静态/推测 |
| TIM-002 | `timeSetEvent delay=5ms resolution=5ms` | 定时器周期 5ms；逻辑 tick 待断点确认 | 动态 |
| CFG-001 | 配置键 `MusicTimingMode` = `WAVE` / `TIMER` | 默认 WAVE(1)；Free Play 复制到 `[music+0x25C]`；WAVE 取流位置 `>>1`，TIMER 取 `[app+0x328]` ms×88.2（D-2026-12-20-04） | 静态 |
| CFG-002 | `MusicWordMode` = `HIGHQUALITY` / `NOTHING`、`MusicAnime` | 文本/角色动画有开关，可做 A/B | 静态 |
| SYS-001 | `Game.pak` 内含 `WaterDist/Sin/MultiTbl.bin`、`Halo*.bmp`、`MesRain.png`、`Snow.bmp` | AVG/TStageUnit 特效资源（`TStageUnit+0x170/+0x18c` 与 `BGStatCreate`）；`AVGBGEFFECT` 仅写入 AVG 背景；不属于 Free Play 曲目画面（D-2026-12-20-05） | 静态 |

地址基于 `SR.exe 1.0.0.3`（SHA-256 `AF6884E8...F92B01B`），其它版本无效。

## 3. 待回答的问题

### 渲染

已确认：

1. 曲目画面是 **软件合成**：`tex1` 1280x720 A8R8G8B8（dynamic）只 `LockRect`
   一次，引擎保留 `pBits`（pitch 5120）并每帧写入；每帧只 `SetTexture(tex1)`
   + `DrawPrimitiveUP(TRIANGLESTRIP, 2, stride 28)`，无逐帧 GDI/D3D 精灵。
   大多数图层直接写 tex1；**歌词 band 例外**：先在私有 1280 宽 layer 合成，
   再把 layer 第 408 行起的 1280x48 拷到 tex1（见 D-2026-12-09-07）。
2. `tex1` 的 alpha 通道为 0，最终 quad 按 RGB 呈现；参考帧必须按 RGB 解码。
3. 文本不是 `ExtTextOutW`：仅用 GDI 创建字体（`Microsoft YaHei` 72 /
   GB2312 / ANTIALIASED），字形由引擎自定义栅格化 + 软件合成。
4. 菜单/开场是 `quartz.dll` 的 DirectShow 视频（`tex4/5/6` + 每帧
   `StretchRect`），与曲目画面解耦。
5. D3D9 设备：1280x720 窗口化，backbuffer `X8R8G8B8`（fmt 22）。
6. 软件合成器的核心 blit：`SR.exe` 文件 VA `0x490A00`（thiscall，8 个栈参数，
   `ret 0x20`），按 `this+0x20` 索引 `0x6716F4` 的 8 个 blitter
   （`0x482430..0x4827A0`）；`0x490BB6` 是 8-bit 字节拷贝路径。
7. 曲目画面的 BGA 雨/水波/光晕仅来自 `Song.pak` 的预渲染图/`Anime_xx.txt`；
   `TMusicUnit` 不加载 Water/Halo/Snow 也不读 `0x6D56C8`，这些属 `TStageUnit` AVG
   特效（D-2026-12-20-05）。
8. 用 `PAGE_GUARD` 在 framebuffer 上抓到了合成器写点：page 2（谱面区）
   `EIP SR+0x90BB6`，调用链 `SR+0x92C11 → 0x21D1C → 0x1EB93 → 0x32AE2 → …`；
   page 0 的命中来自 `igd9trinity32.dll`/`d3d9.dll`，是 Present 读纹理，忽略。
9. `0x490A00` 已 detour；参数顺序
   `[dstX, dstY, width, height, srcBits, srcPitch, 0, 0]`，`idx=4` 为 32-bit blitter。
10. 曲目画面是**脏矩形合成**：一帧只有动态层（音符/光标）blit；背景、人物、
    歌词在变化时画一次并缓存。音符先画进 sheet buffer，再复制到 framebuffer。
11. 音符高度 99；宽度出现 22 与 47 两种（reader 当前统一 41×99，待核对）。
12. 歌词文字是 **GDI `TextOutW`**：`Microsoft YaHei`，`lfHeight=72`，
    charset 134，quality 4，白色，bk 透明。真实目标缓冲是
    **1152x38 32bpp 颜色条 + 2304x76 8bpp 二值 mask（2x）**；1920x1080 是
    window/compatible DC 的 `GetDeviceCaps`（显示器分辨率），不是缓冲区/资源/
    backbuffer。2x mask 下采样到 1x，1x 文字 bbox 约 391x26.5；颜色条
    `lyric_color` 只有 0/63/127/191/255 五级，证明下采样是 **2x2 box average**
    （32bpp 循环 `0x450CC0`，24bpp 变体 `0x450D90`），
    白色文字 bbox 393x28，黑底为 key；颜色条是 bottom-up，放置 dy=17，ink top
    约 393。reader 使用 YaHei 30 + `lyricY=15`。
    歌词**逐帧**重绘 `TextOutW`；最终白字 + 描边不是单个 alpha/key 公式，而是
    `0x49C510`(`paddusb` 饱和加) / `0x49C890`(`psubusb` 饱和减) 等 MMX 原语
    对颜色条做多次 **±1 行平移**后叠加（`0x4936C0` 分派，`0x450Dxx`/`0x451xxx`
    歌词更新函数）。合成目标是**私有 1280 宽 layer**（约 `+0x09E04020`），
    不是 tex1；减后 layer 在 Present 时已含白字 + 黑边，白色 add 是紧随
    `0x4938B0` 之后的 `0x4936C0` blit（src=`[text+0x224]`）。
    随后把 layer 第 408 行起的 1280x48 拷到 tex1（kind4 blit）。
    见 D-2026-12-09-07。
13. clef 是**单个 84×232 源图最近邻缩放**（`0x416C80`/`0x416D40`）到等级尺寸，
    再居中到 126×348 面板；`(261,412,126,38)` 是 dirty band，不是视觉分段。
    见 D-2026-12-09-09。
14. HitLamp `(392,450,39,45)`，与布局一致；idx=4。触发窗口 `0x498`=1176
    就是 **Perfect 判定边界**（±13.33ms）；同函数 `0x24c0`=9408 是 Good
    边界（自动 Miss/可判定）。见 D-2026-12-09-08。

仍待确认：

1. 8 个 blitter 的像素公式（straight/premultiplied、key color、源常量 alpha）；
2. 素材缩放是引擎自己采样还是 GDI+ 预缩放（`GdipSetInterpolationMode` 的模式）；
3. 字形栅格化细节（`GetGlyphOutlineW` 的 flags、抗锯齿、描边）；
4. 1920x1080 scratch 的创建 API（CreateBitmap/CreateDC/GetDC）与 2x 二值 mask
   的下采样/描边算法；
5. 歌词描边/过渡 pass 的完整顺序：饱和减已确认写进私有 1280 宽 layer，
   但白色 add 的来源未定（mask / 另一白色 surface / core blit 某个 idx）；
   `0x49C5D0` 变体语义；
6. clef 缩放后在 126×348 面板内的精确整数偏移；`0x6d0424`（8bpp/32bpp 选择）的含义；
7. ~~雨/水波/光晕是否出现在曲目画面~~：已闭合（D-2026-12-20-05）——
   AVG/TStageUnit 特效不属于曲目画面；曲目背景仅由 BGA 资源/`Anime_xx.txt` 提供。
8. 软件 framebuffer 的 1:1 呈现与窗口缩放策略（窗口化 1280×720 已实测；
   D-2026-12-24-03 动态确认全屏为 D3D9 `Reset(Windowed=0)` 切到
   1280×720 显示模式，最终 720p→面板缩放由 GPU/显示器完成，软件截屏
   不可见；clone 保留桌面原生全屏 + 双线性算法放大（另提供 GL
   `--scale-filter sharp|fsr1|bicubic` 可选），见 `specs/21` §17）。

### 判定

已确定：

- 判定时钟 = 音频流位置（`TMusicUnit+0x1B2C` 的 vtable +0x18，`shr 1`
  转 words），不是 `timeGetTime`（D-2026-10-18-05 / D-2026-12-09-15）；
- 动态 `now` 斜率 88.2 words/ms，量子 882 words = 10ms；
- 反馈/自动 Miss/谱号/灯按 30Hz tick；key-down 用当前 tick；
- 窗口/分级/分数/气槽/Auto 已由 `rhythm_judge` 复刻并测试。

仍未确定：

1. `MusicTimingMode` 默认值为 WAVE；TIMER 分支公式与状态计数已定位（`D-2026-12-20-04`）。
2. DInput8 轮询/缓冲；键位映射、同 tick 多键/和弦（静态倾向每帧轮询）。
3. 判定窗口比较的 `<` / `<=` 边界。
4. 暂停、重试、A-B、跳转对判定状态的精确影响。

### 播放

已确定：

- DSound：菜单/BGM `192000 B @ 48k stereo`（1.0s），曲目
  `705600 B @ 44.1k stereo`（4.0s），D-2026-12-09-15；
- `timeGetTime` 由 `SR.exe+0x41B81B` 每帧读取（中位 17ms），用于帧时间；
- 歌曲开始/停止与幕布同步点已由 intro/curtain 逻辑复刻。

仍未确定：

1. 原版流对象位置与缓存的 `+0x1B30` 的逐帧偏差。
2. 采样率/位深/重采样/音量/变速的精确路径。
3. `Key.pak` 样本混音的声道数、优先级、音量。
4. 设备初始化延迟与漂移。

## 4. 工具

### 注入器

```text
tools/win32/srhook_launcher.exe   32 位
  CreateProcess(SR.exe, SUSPENDED)
  inject srhook.dll
  ResumeThread
  --seconds N 可选，到时结束
  SRHOOK_LOG=<path> 指定日志
```

### hook DLL

- IAT hook：`d3d9`、`gdi32`、`msimg32`、`gdiplus`、`dsound`、`dinput8`、`winmm`；
- vtable hook：`IDirect3D9(Ex)::CreateDevice`、`IDirect3DDevice9` 的
  `Present/CreateTexture/UpdateSurface/UpdateTexture/SetTexture/SetSamplerState/SetRenderState/SetScissorRect/DrawPrimitive*`；
- `IDirectSound8::CreateSoundBuffer` 与 buffer 的 `Play/Stop/SetFrequency/GetCurrentPosition`；
- 记录调用方 module+RVA、时间戳、参数，`Present` 作为帧边界；
- `IDirect3DTexture9` 的 `LockRect/UnlockRect`；`SRHOOK_FB_DUMP` 可按帧把
  软件 framebuffer 写成 raw（本地，不入库）；
- `F10` 在 framebuffer 的 4 个页面开关 `PAGE_GUARD`，VEH 记录 `watch.hit`
  （EIP + 栈）；`Present` 后重新武装，一帧一页一次；
- `F11` 开关 `0x490A00` 的 blit 记录，只抓一帧（`Present` 后自动关闭），
  参数为 `[dstX,dstY,w,h,srcBits,srcPitch,0,0]`；
- 始终把 blit 压入内存环形缓冲（14000 条）；`kind==3/4`（背景/歌词条）自动
  dump 最近 4 帧，30 帧冷却，最多 40 次；
- IAT hook 额外覆盖 `TextOutW/A`（歌词文字实际路径）、`GetGlyphOutlineW`；
  另有 `0x490C60` special alpha detour（本曲未命中）。

### trace schema（草案）

```json
{"frame":1234,"t":12.300,"caller":"SR.exe+0x55CA","op":"d3d9.texture_lock",
 "tex":"tex1","level":0,"pitch":5120,"bits":"0x04D90000"}
{"frame":1234,"t":12.316,"op":"frame",
 "d3d":{"draw":1,"tex":1,"update":0,"clear":0,
        "texLock":0,"texUnlock":0,"texHash":"C45B9B7F"}}
{"frame":1234,"t":12.316,"caller":"SR.exe+0x5759","op":"d3d9.set_texture",
 "stage":0,"tex":"tex1(1280x720,fmt21)"}
{"frame":1234,"t":12.316,"caller":"SR.exe+0x5770","op":"d3d9.draw_up",
 "type":5,"count":2,"stride":28,"tex":"tex1"}
```

提交到仓库的样例必须把文本、路径、位图内容换成占位符；真实 trace 只留本地。

## 5. 验收（"机理清楚"的定义）

1. **渲染**：用可移植合成器离线重放原版 draw trace，与同帧原版截图比较；
2. **判定**：把原版输入/时钟 trace 喂给我们的 judge，逐 note grade/offset、
   score/gauge/final 一致；
3. **播放**：用同一公式从 trace 预测歌曲位置，误差 ≤ 1 tick / 1 buffer。

## 6. 阶段

| 阶段 | 内容 | 出口 |
|---|---|---|
| P0 | 注入器 + hook + 账本 | 一帧 trace（完成） |
| P1 | 渲染管线确认 | 软件合成（完成） |
| P2 | 混合/过滤/字体 LOGFONT | 取舍矩阵（进行中） |
| P3 | 判定 tick/窗口/气槽 | 判定回放一致 |
| P4 | DSound/时钟/混音 | 时钟回放达标 |
| P5 | ADR + 实现清单 | 可开工 |

## 7. 未决

- 软件合成器的精确混合公式与素材缩放路径：主模型 `(src*a+dst*(256-a))>>8`，
  缩放最近邻（放大 floor / 缩小 `(i+1)*src-1/dst`）已实测；原版 framebuffer
  历史残差与 1-LSB 细节见 `D-2026-12-19-01`；
- GDI+ 插值模式；
- `MusicTimingMode` 默认 WAVE；TIMER 计时公式已定位（D-2026-12-20-04）；
- 原版输出延迟/硬件部分仍需实测（D-2026-12-20-04）；AVG 水波/Halo/雪/雨归属已闭合（D-2026-12-20-05）；
- 字体授权与 Tier A 图集的本机生成流程；
- 曲目画面的 alpha=0 framebuffer 与最终 blend 的对应关系。
