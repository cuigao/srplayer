# D-2026-12-24-03 原版全屏机制动态确认与放大对比评估

- 状态：完成（动态确认原版 Full 为 D3D9 独占 1280×720 显示模式；
  评估驱动/算法放大差异；决定保留 clone 桌面全屏 + 显式双线性）
- 关联：`specs/17-mechanisms.md`、`specs/21-freeplay-flow.md` §17、
  `tasks/freeplay-flow.md`、`roadmap.md`
- 上游：`D-2026-12-24-02`（clone 全屏改双线性；当时原版全屏过滤未捕获）
- 证据：`docs/evidence/logs/2026-12-24-original-fullscreen-compare.txt`

## 1. 原版全屏动态确认

静态分析定位：

- `SR.ini [Game] WindowMode=ON` → 模式 2（窗口）；`OFF` → 模式 0（全屏）；
- `0x41DA60`（切换窗口/全屏）在全屏分支设置 `Windowed=0`、
  backbuffer/显示尺寸 1280×720（或分辨率表索引 6=1280×720），调用
  `0x405850` → `IDirect3DDevice9::Reset`；
- 初始 `IDirect3DDevice9::CreateDevice` 固定为窗口化 1280×720。

动态验证（备份并临时设 `SR.ini WindowMode=OFF`，用
`build-win32/Release/srhook_launcher.exe --verbose` 运行本地原版，
hook 新增 `Reset` 日志）：

```text
d3d9.create_device_ex ... bb=1280x720 fmt=22 windowed=1
d3d9.reset.before  hr=0 bb=1280x720 windowed=0 swap=1 interval=1
                   screen=1920x1080 adapter_mode=1920x1080
d3d9.reset.after   hr=0 bb=1280x720 windowed=0 swap=1 interval=1
                   screen=1280x720 adapter_mode=1280x720
```

全屏后 5 秒前台窗口：

```text
screen_metrics=1280x720
window_rect=(0,0,1280,720) size=1280x720
client_size=1280x720 style=0x14000000 exstyle=0x00040008
```

`exstyle 0x40008` = `WS_EX_APPWINDOW | WS_EX_TOPMOST`；`style 0x14000000`
为无标题栏/边框可见窗口。`--verbose` sampler 日志：

```text
d3d9.sampler_state stage=0 type=5 value=1   (D3DSAMP_MINFILTER = POINT)
d3d9.sampler_state stage=0 type=6 value=1   (D3DSAMP_MIPFILTER = POINT)
```

`MAGFILTER` 未设置（D3D9 默认 POINT）。但游戏最终 quad 从 1280×720
`tex1` 画到 1280×720 backbuffer，点采样发生在 1:1 映射上，**不参与
全屏放大**。GDI/ImageGrab 在独占全屏下只能拿到 1280×720 的近乎空白
前缓冲（18 种颜色），证明 720p→面板原生分辨率的放大在显示引擎/面板
scaler 之后，软件截图不可见。

结论：**原版 Full 是真正的 D3D9 独占全屏，默认把显示模式切到 1280×720；
最终放大由 GPU 显示引擎/显示器完成，不受游戏内部控制。**

## 2. 驱动放大 vs 算法放大评估

由于独占 720p 的终显像素无法从软件抓取（显示模式已是 1280×720，
GDI 截屏空白/仅前缓冲），本机只能对驱动输出做行为判定，不能得到其
数值像素误差；算法侧则在原版 1280×720 framebuffer
（`out/game-run/fb_lyric_001261.raw`）上对比候选滤波器
（脚本 `tools/analysis/upscale_algorithm_compare.py`）：

| 算法 | 梯度均值 X/Y | 相邻完全相等比例 H/V | 唯一色数 | 相对 bilinear 平均差 / max / >8 像素数 |
|---|---:|---:|---:|---:|
| nearest | 2.844 / 3.901 | 0.3896 / 0.3911 | 64297 | 2.310 / 163 / 155545 |
| bilinear（当前 clone） | 2.441 / 3.423 | 0.1523 / 0.1478 | 100916 | 0 / 0 / 0 |
| bicubic | 2.821 / 3.892 | 0.1319 / 0.1329 | 112160 | 0.801 / 34 / 20774 |
| lanczos | 3.003 / 4.129 | 0.1207 / 0.1231 | 118416 | 1.170 / 53 / 54452 |

（1280×720→1920×1080；nearest 有约 39% 相邻行列完全复制，bilinear
降到 15%，bicubic/lanczos 更锐但可能引入振铃。）

视觉对照：`out/fullscreen_compare/upscale_compare_crop.png`
（nearest 的文字/五线谱锯齿最明显；bilinear 平滑偏柔；bicubic/lanczos
恢复锐度）。clone 实际放大路径在 `fullscreen_scale_verify.py` 已测得
SDL/GL 输出一致（max=1），且 1600×900 帧相对 bilinear 参考
mean=0.464、gt8=12106，远好于 nearest 的 mean=1.121、gt8=38838。

## 3. 决定

**保留当前 clone 实现：桌面原生分辨率全屏（`SDL_WINDOW_FULLSCREEN_DESKTOP`）
+ 显式双线性放大；不模拟原版的 1280×720 独占显示模式切换。**

理由：

1. 原版全屏的最终观感取决于本机 GPU/显示器 scaler，软件无法测量；
   切到 1280×720 独占模式会改变桌面分辨率（动态实测本机
   `GetSystemMetrics` 变为 1280×720），带来 Alt-Tab/多显示器/录屏/远程
   桌面副作用，且可能因驱动点采样重新出现马赛克。
2. 原版游戏自身输出固定 1280×720；当前 clone 的 1280×720 内部合成与
   1:1 窗口像素基线保持一致，仅在最末呈现做双线性放大。nearest 的 39%
   完全重复行列与 155k 像素 >8 差异正是旧全屏的马赛克来源；双线性
   与常见的平滑 GPU/显示插值目标一致，且跨驱动确定性更好。
3. 若未来要求严格 OS 级全屏模式对齐，可在 Option 之外增加可选的
   "native 720p fullscreen" 开关，再单独验证驱动缩放；默认保持平滑
   桌面全屏。

## 4. 验证

- 原版切换验证：`Reset` 前 `adapter_mode=1920x1080` / `windowed=0`，
  `Reset` 后 `screen=1280x720`、`adapter_mode=1280x720`；前台窗口
  `1280×720 (0,0)` 无边框 topmost；`SR.ini` 备份后已恢复。
- `python tools/analysis/upscale_algorithm_compare.py --source
  out/game-run/fb_lyric_001261.raw --out out/fullscreen_compare` 输出见上表；
  对照图 `out/fullscreen_compare/upscale_compare_crop.png`。
- 生产代码未变；`fullscreen_scale_verify.py` 之前已通过（SDL/GL 放大
  parity max=1、双线性/最近邻对比、真实全屏 1920×1080 -> linear trace）。
