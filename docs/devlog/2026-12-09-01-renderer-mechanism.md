# D-2026-12-09-01 渲染机理确认：软件合成 + D3D9 单 quad

- 状态：完成（渲染主路径）
- 关联阶段：Phase 3（视觉复刻）
- 关联规格：`specs/17-mechanisms.md`
- 关联决策：`adr/0008-analysis-runtime-separation.md`、`adr/0009-text-rendering-tiers.md`

## 方法

32 位注入器 `tools/win32/srhook_launcher.exe` 在 `SR.exe` 入口前注入
`srhook.dll`，对主模块 IAT 与 D3D9/DSound/DInput/WinMM 虚表做**原地** hook，
输出 JSONL trace；再用 `ReadProcessMemory` 读取软件 framebuffer 验证。

关键修正：D3D9 设备**不能替换对象的 vtable 指针**（会让 Clear 走到
`0xFFFFFFFF`），必须 `VirtualProtect` 后**原地改共享 vtable 的槽位**。

## 确认的渲染管线（曲目画面）

```text
软件合成器（KsImage/KsAlpha，CPU）
  -> 1280x720 A8R8G8B8 动态纹理 tex1（D3DUSAGE_DYNAMIC）
  -> LockRect 一次，pitch 5120，保留 pBits 指针
  -> 每帧直接写 pBits（不再 Lock/Unlock）
  -> SetTexture(tex1)
  -> DrawPrimitiveUP(TRIANGLESTRIP, 2, stride 28)
  -> Present
```

证据：

```text
create_texture tex1 1280x720 usage=512 format=21 pool=0
texture_lock tex1 level=0 pitch=5120 bits=04D90000
texture_lock tex2 256x32  / tex3 104x26
之后每帧 0 次 texture_lock / 0 次 GDI / 0 次 D3D draw
frame: draw=1 tex=1 update=0 clear=0
set_texture tex1 -> draw_up type=5 count=2 stride=28
```

用 `ReadProcessMemory(0x04D90000, 1280*720*4)` 读出的图像与屏幕逐像素同源：
角色、音符、分数都在；**alpha 通道为 0**，必须按 RGB 解码（PNG 的 alpha=0
会看起来全白）。这说明引擎把 `A8R8G8B8` 当 `X8R8G8B8` 用，最终 quad 不按
源 alpha 混合。

## 菜单/开场是另一条路径

`quartz.dll`（DirectShow）被动态加载，创建 `tex4/5/6`（usage=1，渲染目标，
format=22），每帧 `StretchRect` 把视频帧写到 tex4，然后画 tex4。调用方是
`quartz.dll+0xFAC17`，与 SR.exe 的软件合成无关。

结论：

- **曲目画面**：软件合成。
- **菜单/开场动画**：DirectShow 视频 + D3D9 纹理；曲目复刻可后置。

## 文本

GDI 字体创建（全部启动期）：

```text
Segoe UI -11/-8, Marlett 16, Arial -12, SimSun -12 (weight 400/700)
frame 2607: Microsoft YaHei, height=72, charset=134 (GB2312), quality=4 (ANTIALIASED)
```

但**没有**每帧 `ExtTextOutW`/AlphaBlend/GDI+ draw。文本是引擎自己的
**字形栅格化 + 软件 alpha 合成**（`GetGlyphOutlineW` 在导入表里），不是 GDI
绘制。当前 reader 用 SimHei 是错的，应改为 Microsoft YaHei（本机 Tier A）
或 Noto Sans CJK（Tier C）。

## 时序/音频

```text
timeSetEvent delay=5ms resolution=5ms
DSound buffer 192000 bytes, 48000 Hz, stereo, 16-bit
ResampleDmo.DLL loaded
```

5ms 只是多媒体定时器周期，逻辑 tick 仍需断点确认；DSound 1 秒 buffer 是
播放时钟的候选。

## 对实现的影响

1. **不要复刻 D3D9 状态机**：曲目画面是 CPU 合成，复刻合成公式/顺序/混合即可。
2. **参考帧用软件 framebuffer**，不要用视频/PNG 屏幕截图；它排除了 D3D9 呈现差异。
3. 文本改为 YaHei 度量 + 本机 GDI 字形图集（Tier A）/ 开源回退（Tier C）。
4. 菜单视频路径（quartz）与曲目画面解耦，不阻塞音游复刻。
5. `tex1` 的 alpha=0，最终呈现按 RGB；我们的 compositor 也应忽略该通道。

## 工具状态

```text
tools/win32/srhook_launcher.exe   注入 + 32 位
tools/win32/srhook.dll            D3D9/GDI/GDI+/DSound/WinMM hook + JSONL
```

未完成：surface 的 LockRect/GetDC、GetGlyphOutlineW、DInput8 输入 trace、
判定/播放时钟 trace。

## 数据边界

trace、framebuffer dump、截图、字体图集全部在 `out/` / `traces/`，已 gitignore；
仓库只提交工具源码、schema、spec 和结论。
