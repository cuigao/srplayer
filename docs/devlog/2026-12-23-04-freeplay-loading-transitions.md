# D-2026-12-23-04 Free Play 加载卡（Now Loading）与主菜单往返过场

- 状态：完成（Title→Song Select、Song Select→Title 与 Song Select→Reader
  的 `Wait.bmp` 加载卡 crossfade + 黑场 + Windmill/Swirl 过场已复刻；Reader
  返回 Song Select 的 Windmill 与入口 Swirl 保持）
- 关联：`specs/09-ui-pack-format.md`、`specs/18-clock-loops.md`、
  `specs/20-render-layers.md`、`specs/21-freeplay-flow.md`、
  `tasks/freeplay-flow.md`、`roadmap.md`
- 证据：`docs/evidence/logs/2026-12-23-freeplay-loading-transitions.txt`

## 1. 原版分析

### 1.1 主菜单与 Free Play 页往返

用本地原版 `SR.exe` + 现有 hook launcher 重新捕获完整菜单路径（gitignored
`out/probe_title_exit/frames/`，约 30fps 抓取窗口，时间戳随帧记录；已有
`out/fade_probe*` 复用）：

1. **Title → Song Select（点击 Free Play）**：
   - 点击前 Title 稳定；随后约 32 tick（1.07s）把 Title 线性交叉淡变到
     黑底 + 右下角 `Now Loading` 加载卡；
   - 完整加载卡显示 1 tick 后转纯黑等待约 4 tick；
   - 最后以 `Windmill`（`FadeMask14`，style `0x1B`）从黑底揭示 Song Select，
     约 32 tick（1.07s）完成。
2. **Song Select → Title（EXIT；Esc 同一菜单退出路径）**：
   - 同样先交叉淡变到 `Now Loading` 加载卡，但速度约为正向的 2 倍：
     16 tick（0.53s）完成，随后纯黑等待约 3 tick；
   - `Windmill` 同样以 2× 进度（16 tick / 0.53s）从黑底揭示 Title。
3. **Song Select → Reader（PLAY）**：
   - 32 tick 交叉淡变到加载卡，纯黑等待约 19 tick（加载时间实测），再以
     `Swirl`（`FadeMask07`，style `0x14`）32 tick 揭示 Reader。
4. **Reader → Song Select（flow Done / Esc 退出）**：
   - 不显示 `Now Loading`；state 5 关闭幕布完成后直接以 `Windmill`
     （旧画面为最终关闭幕布帧）32 tick 揭示 Song Select。

交叉淡变回归（截图逐帧拟合）：`out = (1-f)*old_scene + f*WaitFrame`，
`f=progress/N`；旧场景/卡/黑底系数和 ≈1.00。`WaitFrame` 是黑底 1280×720
图像，左上在逻辑 `(1024,632)` 绘制 240×72 加载卡；卡片外全黑。

### 1.2 原版加载卡资源

- `Game.pak` 条目 `Wait.BMP`：未压缩 253,496 字节，解码后 240×352、24-bit
  RGB。顶部 240×72 是完整加载卡：黑底、白色 `Now Loading` 文字、右侧
  吉祥物、下划线；其余 10 条 28px 高条带在本次菜单过场截图中未被使用（抓取
  的所有过渡帧均为顶部卡）。
- `SR.exe` 静态引用：字符串 `Wait.bmp` 位于 `0x681b48`，在
  `0x41cb70` 初始化流程的 `0x41cd69` 作为文件名压栈，经 `0x492fa0` 载入
  对象 `[app+0x138]`（对象创建见 `0x4151a0`）。加载淡变/卡绘制属于菜单
  外层切页（Title/Song Select 的按钮与 `EXIT`/`PLAY` 流程，Reader 入口
  `0x4032F0`/`0x40352E` style `0x14` 与 Song Select 进入/返回
  `0x467F10`/`0x46802F` style `0x1B` 已在 D-2026-12-23-03 记录）。
- 资源隔离：`original` 包仍只保存在本地且 gitignored，由
  `srimport --ui` 一次性导入；`default` 包由 `generate_default_ui.py`
  重绘所有贴图，不嵌入原版位图字节。

## 2. 实现

### 2.1 UI pack / 资源

- `src/import/ui_import.cpp`：新增 optional `now_loading = Wait.BMP`；
  重新 `srimport --ui` 后本地 `assets/ui/original` 为 39 张纹理。
- `tools/generate_default_ui.py::make_now_loading()`：自绘 240×72 RGB
  `now_loading.png`（黑底、白字 `Now Loading`、自绘音符吉祥物、下划线），
  `assets/ui/default/ui.json` 增加 `sprites.now_loading`；不复制原版像素。
- `src/ui/ui_pack.cpp`：`validateUiPack` 对存在 `now_loading` 校验宽 240、
  高 ≥72（允许原版完整 240×352 BMP 或默认 240×72 PNG）；`srui_test` 覆盖。
- `ui_pack_verify.py` 语义检查/生成器一致性覆盖 `now_loading`。

### 2.2 加载卡渲染与时间参数

- 新增 `src/render/loading_overlay.{h,cpp}`：
  - `loadLoadingOverlay` 用 SDL_image 解码 `now_loading` 图，取顶部
    240×72（源图更大时裁顶部），合成到 1280×720 全黑不透明目标帧的
    `(1024,632)`；
  - `loadingFadeAlpha(progress,duration)` 输出 0..255 线性混合 alpha。
- `src/app/app_session.{h,cpp}`：
  - `beginLoadingOverlay` 创建目标帧纹理；
  - `drawLoadingOverlay(canvas, progress, duration)` 以 `alpha=f*255`
    正常混合绘制整帧目标（等价于 `out=(1-f)*old+f*WaitFrame`）；
  - `beginMaskTransition` 增加 `durationTicks`（默认 32；返回 Title 路径
    16），`updateMaskTransition` 用 `elapsed*30*32/(1000*duration)` 计算
    进度 `0..32`。
- `src/app/select_main.cpp` 菜单状态机：
  - `Title→Select` 使用 `fade32 + black4 + Windmill32`；
  - `Select→Title`（EXIT/Esc）使用 `fade16 + black3 + Windmill16`；
  - `Select→Reader`（PLAY/Enter/双击）使用 `fade32 + black19 + 提交 Reader`，
    Reader 自身继续 `Swirl32` 与返回 `Windmill32`；
  - 过场期间锁定菜单输入，加载卡阶段绘制 `Now Loading`；纯黑阶段覆盖全屏；
    Windmill 阶段在目标场景上叠加 `AppSession` 遮罩；trace 记录
    `loading.start/tick/phase/end`，与已有 `mask.start/tick/end` 对应；
  - `--menu-shot`、`--menu-auto-quit`、`--menu-tick`、`--auto-launch` 绕过或
    禁用加载过场，保持截图/fixture 确定性；Option 页面往返未改动。
- `tests/mask_transition_test.cpp`：新增 `loadingFadeAlpha` 边界、默认卡
  240×72 目标帧黑底/卡内容/尺寸拒绝等断言。

## 3. 验证

- 16 个 C++ 测试全部通过（`srmask_test` 新增 loading overlay 断言，
  `srui_test` 覆盖 `now_loading`）。
- `tools/analysis/menu_transition_verify.py`（新增，接入
  `fixture_verify.py --pixel`）：SDL/GL 双后端验证 Title→Select、
  Select→Title、Select→Reader→Select 三路径的 `loading.start/tick/phase/end`
  与 `mask.start/tick/end`、单窗口 create/destroy 句柄一致、Reader flow
  result 0 与 resumed；全过。
- `tools/analysis/mask_transition_verify.py`、`ui_pack_verify.py`
  （default 41 文件匹配；original 39 纹理/语义通过）、`player_selftest.py`、
  `continuous_app_verify.py`、`fixture_verify.py --pixel`（overall OK）全过。
- `menu_pixel_verify.py`（Title/Select/Option 双后端 ≤2、跨后端 ≤1）、
  `fixture_pixel_verify.py --original --jobs 4`（20 个原版捕获全过，
  diff_pixels=0，tolerance=1，指定用例 x=1279 单列 ≤2）全过；
- 本地 gitignored `assets/ui/original`（39 纹理）动态跑
  Title→Free Play（`--ui assets/ui/original`）trace 得到
  `loading.end title_to_select` 与 `mask.end fade_windmill`，确认原版导入包可用。
