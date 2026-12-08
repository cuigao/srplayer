# tools/win32 · 原版运行时分析工具（开发期）

32 位注入器 + hook DLL，用于记录 `SR.exe` 的 D3D9/GDI/GDI+/DirectSound/WinMM
调用，并读取软件 framebuffer。**只用于分析，不进入 `srreader`，不随发布包分发。**

## 构建

```powershell
cmake -S tools/win32 -B build-win32 -G "Visual Studio 17 2022" -A Win32
cmake --build build-win32 --config Release
```

产物：

```text
build-win32/Release/srhook_launcher.exe
build-win32/Release/srhook.dll
```

`SR.exe` 是 32 位，必须用 `-A Win32`；x64 构建会被 CMake 拒绝。

## 运行

```powershell
$env:SRHOOK_LOG = "$PWD\out\game-run\trace.log"
$env:SRHOOK_VERBOSE = "0"
.\build-win32\Release\srhook_launcher.exe `
  --log "$PWD\out\game-run\trace.log" `
  --cwd "$PWD\out\game-run" `
  "$PWD\out\game-run\SR.exe"
```

- `--seconds N`：到时结束进程；`0`/省略表示等待退出。
- `--cwd DIR`：目标工作目录（游戏数据目录）。
- `SRHOOK_LOG`：JSONL 输出路径；启动器也会用 `--log` 设置。
- `SRHOOK_VERBOSE=1`：额外记录 render/sampler state。
- `SRHOOK_FB_DUMP=<dir>` + `SRHOOK_FB_EVERY=<frames>`：在 `Present` 时把
  锁定中的 1280x720 软件 framebuffer 写成 `fb_<frame>.raw`（BGRA，alpha 为 0，
  按 RGB 使用）。最多 32 帧。

## 软件合成器写点（F10）

在游戏内按 `F10` 开/关 framebuffer 的 `PAGE_GUARD`（4 个页面，每帧每页一次）。
命中记录为 `watch.hit`，含 `EIP`、fault 地址和栈；`Present` 后自动重新武装，
4 帧后关闭。

- 第一次命中可能来自 `igd9trinity32.dll` / `d3d9.dll`（Present 读纹理），
  不是合成器；过滤含这些模块的栈。
- 曲目画面的合成器命中示例：`SR.exe+0x90BB6`（8-bit 拷贝），
  调用链 `SR+0x92C11 → 0x21D1C → 0x1EB93 → 0x32AE2 → …`。
- 核心 blit：`SR.exe` file VA `0x490A00`，thiscall，8 个栈参数，
  `this+0x20` 索引 `0x6716F4` 的 blitter 表（`0x482430..0x4827A0`）。

## 一层 blit（F11）

在游戏内按 `F11`，对 `0x490A00` 开一帧记录（`Present` 后自动关闭）。
参数：

```text
[dstX, dstY, width, height, srcBits, srcPitch, 0, 0]
```

示例（t=99.7）：

```text
音符 5 条 (22/47 x 99) -> sheet buffer 0A0E6020
光标 32x32 (640,660)   -> framebuffer 054C0000
音符 5 条              -> framebuffer 054C0000
```

这确认原版是**脏矩形合成**：静态背景/人物/歌词只在变化时画一次，每帧只重画
动态层。`dest` 与 `blit.trace` 里的 `scene` 相同即为最终 framebuffer。

## 滚动缓冲与自动抓取

`HookedBlit` 始终把 blit 压入内存环形缓冲（14000 条），F11 或自动条件触发时
dump 最近 4 帧。自动触发：

```text
kind 3  bg    宽>=320 高>=240 且不是 1280x720 全屏 present
kind 4  text  宽>=1000, y 350..435, 高<=60（歌词条）
30 帧冷却，最多 40 次
```

实测：

```text
歌词条   [0,408,1280,42]  -> layer，再 [0,408,1280,48] -> framebuffer
clef     [261,412,126,38]（分段，不是整张 126x348）
HitLamp  [392,450,39,45]
音符     22/47 x 99
```

歌词文字是 GDI `TextOutW`（不是 ExtTextOutW）：`Microsoft YaHei`、lfHeight=72、
charset 134、quality 4、白色、bk 透明。真实目标是 **1152x38 颜色条 +
2304x76 8bpp 二值 mask（2x）**；1920x1080 只是 window/compatible DC 的
`GetDeviceCaps`（显示器分辨率），不是缓冲区/资源。下采样是 **2x2 box**：
1152x38 颜色条只有 0/63/127/191/255 五级，白字 bbox 393x28，黑底为 key。2x mask 下采样到 1x，文字 bbox 约 391x26.5。
reader 使用 YaHei 30 + `lyricY=15`（ink top 约 393）。

## 记录内容

- D3D9：`Direct3DCreate9/Ex`、`CreateDevice/Ex`、`Present`、`CreateTexture`、
  `SetTexture`、`SetSamplerState`、`SetRenderState`、`SetScissorRect`、
  `DrawPrimitive*`、`UpdateSurface/Texture`、`StretchRect`、
  `IDirect3DTexture9::LockRect/UnlockRect`；
- GDI/GDI+：`CreateDIBSection`、`BitBlt/StretchBlt`、`AlphaBlend/TransparentBlt`、
  `ExtTextOutW`、`TextOutW/A`、`GetGlyphOutlineW`、`CreateFontIndirectW/A`、`GdipCreateBitmap*`、
  `GdipDrawImageRectI`、`GdipSetInterpolationMode`；
- DirectSound：`DirectSoundCreate8`、`CreateSoundBuffer`、`Play/Stop/Seek/Frequency`；
- WinMM：`timeSetEvent`、`timeBeginPeriod`；
- 调用方 `module+RVA`（可识别 `quartz.dll` 等动态模块）；
- 模块列表（启动时）。

## 关键注意

- D3D9 设备 vtable 必须**原地**改 `VirtualProtect` 后的槽位；替换对象 vtable
  指针会让 D3D9 内部 `Clear` 走到 `0xFFFFFFFF`。
- 曲目画面是软件合成：`tex1` 只 `LockRect` 一次，引擎保留 `pBits` 后每帧直接写；
  不要期待每帧 `LockRect`/`DrawPrimitive` 精灵。
- 菜单/开场是 `quartz.dll` 的 DirectStream 视频路径，和曲目画面不同。
- 所有 trace、raw framebuffer、截图都含游戏数据，**只留本地**（`.gitignore`
  已覆盖 `traces/`、`refs/`、`out/`、`fontprofiles/`）。
