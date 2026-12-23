# D-2026-12-23-03 Free Play 开始 Swirl / 退出 Windmill 全屏遮罩过场

- 状态：完成（入口 `FadeMask07_Swirl` 黑底揭示 Reader；退出
  `FadeMask14_Windmill` 从最终关闭幕布帧揭示 Song Select）
- 关联：`specs/09-ui-pack-format.md`、`specs/18-clock-loops.md`、
  `specs/20-render-layers.md`、`specs/21-freeplay-flow.md`、
  `tasks/freeplay-flow.md`、`roadmap.md`
- 证据：`docs/evidence/logs/2026-12-23-freeplay-fade-masks.txt`

## 1. 原版事实（静态 + 动态捕获）

### 1.1 调用链与资源映射

- Free Play 入口 `0x4032F0` 内 `0x40352E` `push 0x14; call 0x433340`；
  `0x433010` 跳表 `0x4332F4` 将 style `0x0D..0x1F` 映射到
  `FadeMask00..18` 共 19 张 BMP。style `0x14` =
  `FadeMask07_Swirl.bmp`（入口 `Swirl`）。
- 返回 Song Select 的外层 state 7 `0x467F10` 内 `0x46802F`
  `push 0x1B; call 0x433340`；style `0x1B` =
  `FadeMask14_Windmill.bmp`（退出 `Windmill`，风车/扇叶）。
- `0x433340` → `0x414240`/`0x422AA0`/`0x422C00`/`0x497E90`/`0x4998F0`
  → `0x433010(style, from, to)` → `0x422D30`/`0x4230F0`；动态循环 mode 9
  下 `0x414430` → 类型 `0x0E` `0x4150F0` → `0x413DD0`。
- 进度控制器由 `0x4231B0` 维护：`controller+0x14 = (+0x0C * +0x10) / 100`；
  `0x433010` 传入的 duration/speed 通常为 `100`，`+0x10` 按 delta 累加。

### 1.2 遮罩算法与格式

- 进度 `p` 每 30Hz tick 递增；`p=0..31` 时 `threshold = p * 8`，新画面条件为
  `mask > 255 - threshold`（即 `mask + threshold > 255`）；`p>=32` 全显示
  新画面。约 32 tick ≈ 1.07 s。
- `FadeMask07_Swirl.bmp`、`FadeMask14_Windmill.bmp` 均为 1280×720 8-bit
  grayscale (`L`) BMP。Swirl 亮度范围 54..255，中心最亮，呈旋涡/双旋臂；
  Windmill 亮度范围 0..255，水平中线（y=360）全 255，围绕中心
  `(640,360)` 的八叶径向锯齿（按角度每 45° 从 255 线性降到 0）。
  原版遮罩仅放在本地 `out/ui_mask_probe`/gitignored 资源与本地
  `assets/ui/original`（由 `srimport --ui` 导入），不入库。
- 动态捕获（本地 gitignored `out/fade_probe/`、`out/fade_probe_exit/`）：
  - 入口：Song Select 先约 1 s 变暗到黑屏（右下 `Now Loading`），随后
    Swirl 从黑屏按阈值揭示 Reader（约 1.0 s，先见闭幕后开）；
  - 退出：Reader state 5 已有 21 tick 幕布关闭后，Windmill 从关闭幕布/旧
    Reader 帧揭示 Song Select（约 1.0 s）；退出帧按 mask 阈值分类误差约
    0.15%（JPEG 近似），支持二值阈值揭示公式（新画面/旧画面）。

## 2. 实现

### 2.1 资源与导入

- `src/import/ui_import.cpp`：新增 optional `TextureSpec`
  `fade_swirl = FadeMask07_Swirl.bmp` 与
  `fade_windmill = FadeMask14_Windmill.bmp`；重新 `srimport --ui` 后本地
    `assets/ui/original` 共 38 张纹理，`ui.json` 含两个新 sprite。
- `tools/generate_default_ui.py`：新增 `make_fade_masks()`，生成项目自有、
  等价语义的 1280×720 8-bit 灰度 PNG（不包含任何原版 BMP 像素）：
  - `fade_swirl.png`：`clamp(round(255 - 0.22r + 0.15r*cos(2θ + 0.07r - 1.8)),
    54, 255)`，中心 255，亮度范围 54..255；
  - `fade_windmill.png`：围绕 `(640,360)` 的八叶径向锯齿
    `clamp(floor(255 * (1 - frac(atan2(dy,dx)/(2π) * 8))), 0, 255)`，
    水平中线全 255，范围 0..255。
  - `assets/ui/default/ui.json` 与两张 PNG 已重新生成并提交；
    `ui_pack_verify.py` 的生成器一致性/语义对照通过。
- `src/ui/ui_pack.cpp`：`validateUiPack` 对存在的遮罩 sprite 校验 1280×720；
  旧包缺少遮罩 sprite 仍合法（运行时跳过过场）。

### 2.2 遮罩状态与渲染

- 新增 `src/render/mask_transition.{h,cpp}`：
  - `loadFadeMask()` 用 SDL_image 读取任意 pack 图像（PNG/BMP）转 8-bit
    亮度，校验 1280×720；不依赖 `bmp.cpp` 的原 24/32bpp 解码；
  - `MaskTransition`：`progress` 0..32，`pixelRevealed(mask,p)` 实现
    `p<32 ? mask > 255 - p*8 : true`；`buildOverlay()` 生成旧画面 RGBA，
    新画面已揭示处 `alpha=0`、保留旧画面处 `alpha=255`，RGB 始终复制旧帧；
    `begin(mask, fromRgba|nullable, blackFrom)` 支持黑底旧帧或捕获帧；
    `setProgress(32)` 结束。
- `src/app/app_session.{h,cpp}`：复用唯一窗口/Canvas 增加
  `beginMaskTransition/updateMaskTransition/drawMaskTransition/clear` 及
  `captureFrameRgba()`（SDL/GL 均读回逻辑 1280×720 顶向下 RGBA8）。进度
  由 `SDL_GetTicks64()` 按 30Hz 取 `floor(elapsed*30/1000)` 映射 0..32；首次
  实际绘制时启动计时以避免场景初始化吞掉 `p=0`；每个变化 tick 重建叠加
  纹理（RGBA，背景混合），`begin/end/tick` 写入 `--app-trace`
  （`mask.start <name> black|frame`、`mask.tick <name> <p>`、
  `mask.end <name>`）。
- `src/reader/main.cpp`：
  - 入口：交互式视频会话（非 fixture/screenshot/calibrate）在 Reader
    首帧前用 `fade_swirl` 从黑底开始 `Swirl`，叠加在 Reader 场景上揭示；
  - 退出：从菜单启动的共享窗口 Reader 在 flow `Done` 时让最后一帧保留
    state-5 关闭幕布（`fadeTicks=22`），present 前捕获该帧，present 后以
    `fade_windmill` 从捕获帧启动退出遮罩；Esc 直接退出同样捕获当前帧启动；
  - 菜单 `src/app/select_main.cpp` 在场景/光标之后调用
    `drawMaskTransition()`，使 Windmill 在 Song Select 上叠加旧 Reader
    关闭幕布帧完成揭示；
  - 菜单 `makeReaderArgs` 补充 `--play`，使 Song Select 的 PLAY 进入 Reader
    后从 Intro/开场幕布自动推进到 Play（动态过场验证发现此前菜单启动缺该
    标志）。
  - `--fixture`、`--screenshot`、`--calibrate` 不启动遮罩，保持确定性；
    整个菜单/Reader/过场不依赖 ImGui，`--no-imgui` 正常。
- 范围说明：原版捕获中 Song Select 进入前约 1 s 变暗/`Now Loading` 外框
  属菜单 loading 画面，本任务只实现两张 FadeMask 遮罩过场；入口 Swirl 的
  旧画面直接为黑底，不新增菜单 loading 场景。既有 state-5 纵向关闭幕布
  `drawFadeCurtain` 是独立层，保留不变。

## 3. 验证

- `srmask_test`（新增）：阈值边界 p=0/1/31/32、默认两张遮罩尺寸/亮度范围/
  中心与中线、黑底/捕获帧 overlay RGB/alpha、单调揭示、非法输入；16 个
  C++ 测试全部通过（含 `srui_test` 遮罩 sprite 校验）。
- `mask_transition_verify.py`（新增，接入 `fixture_verify.py --pixel`）：
  SDL/GL 双后端连续单窗口菜单→Reader→菜单实测 `mask.tick` 各 32 个 tick
  （0..31），Swirl 先于退出 Windmill，Windmill 在菜单场景前启动，仅一次
  window create/destroy 且句柄一致；`--no-imgui` 下通过。
- `player_selftest.py`、`ui_pack_verify.py`（default 生成器 40 文件匹配，
  original 语义/本地 current 通过）、`fixture_verify.py --pixel` overall OK
  （smoke 11、reader_compare 24、render_compare 12、path_matrix 40、
  pixel/default_menu/reader_backend/continuous_app/mask_transition/ui_pack/
  song_import/no_imgui 全过）。
- `menu_pixel_verify.py` 全过（Title/Select/Option 双后端 max<=2、SDL/GL<=1）；
  `fixture_pixel_verify.py --original --jobs 4` 20 个原版捕获全过
  （tolerance=1，仅指定用例 x=1279 单列<=2，diff_pixels=0）。
