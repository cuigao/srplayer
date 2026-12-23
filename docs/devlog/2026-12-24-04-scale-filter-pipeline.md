# D-2026-12-24-04 软缩放滤镜管线与性能评估

- 状态：完成（GL 后端新增 1280×720 离屏后缩放与 `sharp`/`fsr1`/`bicubic`
  滤镜；实测 Intel Iris Xe 开销与画质，默认保持 bilinear）
- 关联：`specs/17-mechanisms.md`、`specs/21-freeplay-flow.md` §17、
  `tasks/freeplay-flow.md`、`roadmap.md`、`README.md`
- 上游：`D-2026-12-24-02`（双线性全屏）、`D-2026-12-24-03`（原版 720p
  独占全屏 + 外置 scaler 评估）
- 证据：`docs/evidence/logs/2026-12-24-scale-filter-pipeline.txt`

## 1. GPU 常用缩放行为（检索结论）

- NVIDIA：Integer Scaling 是整数倍最近邻（仅整数倍）；GPU/显示器缩放滤波
  由驱动/面板决定，不公开；NIS 是 6-tap 方向性空间缩放 + 自适应锐化。
- AMD：Scaler 分为 Bilinear（2×2）、Bicubic（4×4，平滑/伪影更少但更贵）、
  Polyphase（多相位多抽头）；FSR1 EASU 是 12-tap 边缘自适应空间上采样，
  MIT 许可、单 pass、无时间累积。
- Intel：显示引擎默认走内部 medium/polyphase 系数滤波，最近邻可编程；
  Retro/Integer Scaling 为整数倍最近邻；公开材料旧平台动态分辨率示例
  bilinear ~0.4ms、bicubic ~3.5ms，说明 bicubic 成本显著高于 bilinear。
- sharp-bilinear：integer prescale + 硬件 bilinear；整数倍时清晰，分数倍
  由 prescale=floor(ratio) 退化为普通 bilinear，避免非整数像素抖动。

## 2. 实现

- `src/render/gl_api.{h,cpp}`：加载 FBO/`DrawBuffers`/`Uniform2f`/`Finish`
  等 GL 3.3 入口。
- `src/render/canvas.{h,cpp}`：
  - 新增 `ScaleFilter { Bilinear, Fsr1, Bicubic, Sharp }`；
  - `GlCanvas` 初始化创建 1280×720 RGBA8 FBO 纹理及 4 个缩放 shader
    （bilinear / FSR1 EASU / Catmull-Rom bicubic / sharp-bilinear）；
  - 不改变默认 bilinear 的直绘路径（1:1 与 1600×900 跨后端 pixel parity
    保持 max=1）；仅非 bilinear 且输出≠1280×720 时渲染到 1280×720 FBO，
    `endFrame()` 再按输出 viewport 单 pass 放大；
  - FSR1 EASU 为 AMD MIT 许可算法移植（含 tonemap/clamp，12 taps）；
    sharp-bilinear 采用官方 `floor(output/input)` 整数 prescale 公式
    （分数倍等同整帧双线性，2×/3× 最近邻锐利，无 pixel wobble）。
- `src/app/app_session.{h,cpp}`：`setScaleFilter`，trace 记录
  `window.scale.filter <name>`；新增 `finishGpu()`（`glFinish`）。
- `src/app/select_main.cpp`、`src/reader/main.cpp`：
  - 新增 `--scale-filter <bilinear|sharp|fsr1|bicubic>`（GL 后端，默认
    bilinear；菜单设置后共享给进程内 Reader）；
  - Reader 新增测试钩子 `--scale-bench <frames>`（无 vsync、`glFinish`
    计时，跳过前 10% warmup 后输出 avg/min/p95/max）。
- `tools/analysis/fullscreen_scale_verify.py`：新增 sharp/fsr1/bicubic
  截图与 trace/差异检查；`tools/analysis/upscale_algorithm_compare.py`
  （D-2026-12-24-03）用于离线 candidate 对比。

## 3. 性能评估（Intel Iris Xe Graphics，OpenGL 3.3，vsync off）

`--scale-bench 300`（20 warmup，280 测量；beginFrame→flushScene→glFinish）：

| 分辨率 | filter | avg ms | min ms | p95 ms | max ms |
|---|---:|---:|---:|---:|---:|
| 1920×1080 | bilinear（直绘默认） | 2.870 | 2.208 | 4.050 | 5.656 |
| 1920×1080 | sharp | 3.021 | 2.310 | 4.406 | 5.761 |
| 1920×1080 | fsr1 | 5.860 | 4.806 | 7.033 | 8.570 |
| 1920×1080 | bicubic | 5.971 | 5.061 | 7.295 | 8.368 |
| 1600×900 | bilinear | 1.348 | 0.849 | 2.320 | 3.729 |
| 1600×900 | sharp | 1.683 | 0.798 | 2.262 | 3.555 |
| 1600×900 | fsr1 | 2.006 | 1.554 | 2.736 | 3.173 |
| 1600×900 | bicubic | 1.855 | 1.379 | 2.503 | 3.967 |

说明：本机为 Intel Iris Xe（无独显直连），1080p 下 FSR1/bicubic 总耗时
约为 bilinear 的 2×，p95 已接近/超过 144Hz 预算（6.94ms）；重复测量
FSR1 在 7.1–8.8ms 间波动但始终明显高于 bilinear。sharp 与 bilinear
成本基本同级（仅多离屏 pass 约 0.15–0.35ms）。

## 4. 画质对比

- 基于原版 1280×720 reader 帧（`upscale_algorithm_compare.py`，D-03）：
  nearest 相邻行列 39% 完全重复、grad 2.844/3.901；bilinear grad
  2.441/3.423；bicubic 2.821/3.892；lanczos 3.003/4.129；bicubic 相对
  bilinear 平均差 0.801/gt8 20774，lanczos 1.170/gt8 54452。
- 在 SR03 1600×900 实际 clone 截图上（相对默认 bilinear 直绘）：
  sharp mean=0.605 max=49 gt8=23332；fsr1 mean=1.192 max=130 gt8=60559；
  bicubic mean=0.959 max=48 gt8=38947（本地对照图
  `out/scale_probe/sr03_compare_crop.png`、`sr03_text_zoom.png`）。
- sharp-bilinear：1.5× 退化为整帧双线性，2×/3× 为清晰整数最近邻；
  对 1080p 不增加画质，但为 1440p/4K 提供零模糊零抖动选项。

## 5. 决定

- **默认继续使用 bilinear**（GL 直绘 / SDL 线性）：最低开销、时间稳定、
  跨后端 parity 不变，满足 1080p 60/120/144/240Hz 性能目标。
- 提供可选 `--scale-filter`：
  - `sharp`：性能≈bilinear，适合 1440p/4K 整数倍；1080p 1.5× 等同整帧
    bilinear（无 pixel wobble）。
  - `fsr1`：画质最佳候选（边缘自适应 12-tap），1080p Iris Xe 开销约 2×
    bilinear，建议 60Hz 或高画质场景手动启用，不设为默认。
  - `bicubic`：Catmull-Rom 4×4，画质介于 bilinear/fsr1，成本与 fsr1 同级。
- 未加入 RCAS：其需要额外全分辨率锐化 pass，在已测得 FSR1 约 2× 成本的
  情况下会进一步增加音游帧时间；保留为后续可选优化。

## 6. 验证

- 16 个 C++ 测试全过；
- `python tools/analysis/fullscreen_scale_verify.py`：
  - 默认 SDL/GL 1280/1600 parity max=1、双线性/最近邻检查、全屏 trace OK；
  - GL 新增 sharp/fsr1/bicubic 滤镜 trace/尺寸/与默认差异检查 OK；
- `python tools/analysis/fixture_verify.py --pixel` overall OK；
- `python tools/analysis/menu_pixel_verify.py` OK；
- `python tools/analysis/fixture_pixel_verify.py --original --jobs 4` 20
  原版捕获全过。
