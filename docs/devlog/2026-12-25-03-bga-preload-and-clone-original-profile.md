# D-2026-12-25-03 clone BGA 纹理预热与 clone_original 稳定化

- 状态：完成（源码+profile 已更新；clone_original 11 曲显著改善；
  precise 需在安静宿主机上重跑矩阵）
- 关联：`docs/evidence/logs/2026-12-25-bga-preload.txt`
- 上游：`D-2026-12-25-01/02`（动态调度负结果、matrix_v3 基线）、
  `D-2026-12-24-10`（precise 输入/锚点）、`D-2026-12-24-11`（presentQpc）

## 1. 根因：clone 在 bgpic cue 处同步 PNG 解码 + GL 上传

clone reader `drawBackground()` 首次遇到新背景路径才调用
`TextureCache::get(path)`，触发同步 `IMG_Load` + 格式转换 +
`glTexImage2D`（1280×720）。这发生在渲染帧内、发生在 BGA 切换 cue 时刻：

- clone_original 的 flow 主循环 >25ms 间隔 92 次，其中 86 次与
  `anime.json` 的 bgpic/bganim/bgpanel cue 对齐（±80ms）；
- 典型 SR08 掉帧 song_time 与 bgpic cue 完全一致（21.73/30.36/40.18…）；
- 原版对比：`Anime_xx.txt` 用 `[Load]` 预先声明全部 BGPIC/BGANIM/ECHAR，
  `[Perform]` 只按索引切换 BGA 槽；D3D9 日志运行期没有 per-image
  create_texture。但原版每 cue 仍创建 2×1280×450 GDI DIB + 全屏
  `blit.ring` 软件过渡，故也有较轻的 cue 对齐卡顿（flow 非启动 >25ms
  50 次，其中 36 次对齐；远少于 clone 的 86/92）。

## 2. 实现（`src/reader/main.cpp`）

在 view 初始化后、judge/play 前，对
`!fixtureMode && !screenshotMode && !calibrateMode && preloadBga` 预热：

- `song.backgroundBase`；
- 所有 BGPIC cue 图片（与 `backgroundImageForCue` 相同的路径解析/回退
  `bg/<name>`）；
- 所有 BGANIM group 的全部帧图片；
- 所有 character mouth 动画文件（`transparentGreen=true`）；
- 路径去重；输出 `preload: bga=N character=M in X ms`；
- 新增 `--no-preload-bga` 便于 A/B；fixture/截图/校准路径跳过预热以保持
  确定性和既有像素基线。

实测预热耗时：SR01 bga=31 约 872ms；SR08 bga=17 约 342ms。

## 3. 结果

### 3.1 掉帧根因验证

- SR08 clone_original 单曲：
  - 修复前 matrix_v3：15 次掉帧，302 Perfect / 8 Great；
  - 预热后：1 次掉帧，309 Perfect / 1 Great。
- 全 11 曲 `matrix_v6_preload_clone_original`（仍用旧 lead=-22.7）：
  - 总视觉掉帧 **71 → 7**；
  - 但 Great 19 个（多为 +15..+26ms early）+ Miss 1：掉帧消除后，
    clone legacy 的 30Hz 视觉量化早向尾部暴露出来，固定 lead 偏早。

### 3.2 clone_original 固定 profile 调整

固定 `srvision_clone_original.json`（不按曲目覆盖）：

```json
"lead_ms": -35.7
```

`matrix_v7_preload_lead35_7_clone_original`（11 曲）：

| 指标 | matrix_v3（修前） | matrix_v7（预热+lead -35.7） |
|---|---:|---:|
| 全 Perfect 曲目 | 5/11 | **8/11** |
| Perfect | 3129/3147 | **3144/3147** |
| Great | 17 | **2** |
| Miss | 1 | 1 |
| 总视觉掉帧 | 71 | **6** |

剩余 2 个 Great 均在晚向边界：SR05 note 9978548 lane14 -44.54ms
（窗口30ms）、SR10 note 1478645 lane15 -65.32ms；SR03 的 1 Miss 是
275 个 trigger 对应 276 notes 的偶发漏触发，与 lead/BGA 无关。

### 3.3 precise 说明

preload 后短测正常（SR01 35s 30/30 Perfect、SR02 35s 15/15 Perfect），
但 `matrix_v8_preload_precise` 在宿主机时序明显退化期间录得
3004 Perfect / 142 Great / 1 Miss；同期 `--no-preload-bga` 的 SR02 全曲
也从历史 247/247 退化为 240/247（7 Great）。因此 matrix_v8 不作为
clean baseline；`srvision_clone_precise.json` 保持
`lead_ms=-19`/`horizon22`，待安静宿主重跑全 11 曲 precise 矩阵确认。

## 4. 原版对照结论

原版没有 clone 式的懒加载 PNG/GL 上传问题；它的 `[Load]` 是声明式预加载
阶段，运行时 D3D9 只有少数全局纹理。原版仍存在的少量 cue 卡顿来自
BGPIC 转场的 GDI DIB/软件 blit，属于另一类较轻问题，不应与 clone 的
懒加载混淆。

## 5. 验证

- 16 个既有 C++ 测试通过；
- `srvision_tracker_test`、py_compile 通过；
- `fixture_verify.py --pixel` 需保持 OK（结果见提交前日志）；
- `--no-preload-bga` 保留旧懒加载路径用于对照。
