# Roadmap

## 总目标

以 **完美复刻原版音游行为** 为第一目标，在此基础上实现训练器。

优先级：

1. 判定、音频时钟、分数/气槽、难度/键位、自动演奏与原版一致；
2. 画面、布局、动画、歌词、背景与原版一致；
3. 流程、结算、重试、存档；
4. 训练器：慢放、循环、偏差统计、分段练习。

## 技术路线

- 最终实现：**C++20 + CMake + SDL2/SDL3 + OpenGL 3.3 + miniaudio + Dear ImGui**。
- 平台兼容层：窗口、输入、音频、文件路径、线程/时钟分别抽象。
- Python 仅用于原型、数据分析和测试向量生成，不作为最终时序核心。
- 音频主时钟使用整数 word 计数（88,200 words/s）。
- ImGui 只用于调试面板和训练器，不用于正式 HUD。

## 阶段

### Phase 0：文档与数据层（当前）

- [x] 建立 `docs/` 结构与记录规则
- [x] 记录已完成的引擎/资源/判定探索
- [x] 修正曲目清单：11 个可玩槽位，10 份唯一谱面
- [x] 文档路径脱敏与数据准备说明
- [x] Git 仓库初始化
- [x] C++ HyPack/Cocotte 解码器
- [x] C++ 谱面解析
- [x] `srchart` CLI（list/cat/chart/manifest）
- [x] `asset-manifest` 初版
- [x] CMake + MSVC 正式构建验证
- [x] `Song.ID` / `Anime_xx.txt` 解析
- [x] `Key.pak` 样本索引解析
- [x] 标准化歌曲包格式（`song.json` + CSV + 资源目录）
- [x] `srimport` 原版资源导入
- [x] `srvalidate` 歌曲包校验
- [x] `data/songs/demo` 自生成示例曲
- [x] `templates/song` 创作模板
- [x] UI pack 格式与校验（`ui.json` + `srvalidate --ui`）
- [x] 原版 UI 导入（`srimport --ui`，本地）
- [x] default UI 素材包与生成脚本
- [x] SR03 录屏客户区/布局分析
- [x] 字母贴图网格/顺序、歌词 y 修正
- [x] 全屏截图坐标/静态像素核对
- [x] 谱号动态缩放等级/尺寸/衰减/锚点还原
- [x] `ClefAnimation` 参考实现
- [x] 谱号 update tick 与 FPSMode 对应关系（30Hz 反馈 + 60Hz 渲染）
- [x] 原版 UI 逐像素/逐帧精确对比（20 原版捕获 + 菜单 7 截屏，D-2026-12-20-12/14）
- [x] ImGui 读谱器（初版，SDL_Renderer）

### Phase 1：判定/音频内核

- [x] 音频播放与 `song.ogg` 解码（miniaudio + stb_vorbis，初版）
- [x] 整数 word 时钟（音频光标）
- [x] 音符滚动与可见裁剪
- [x] 输入扫描与键位映射（Hard，初版）
- [x] Perfect/Great/Good/Miss（初版）
- [x] 分数、Perfect 连击、气槽（初版）
- [x] 30Hz 判定/自动 Miss update tick
- [x] 标准包 `samples/` 命中样本混音（初版）
- [~] 直接解析 `Key.pak`（运行时按中立歌曲包原则只读导入后的 `samples/`；原版 `Key.pak` 解析仅离线工具）
- [x] Hard/Normal/Easy、Auto（初版）
- [x] 曲末 CLEAR/FAILED 与 R 重试（初版）
- [x] 可配置输入延迟补偿（初版）
- [x] 标定模式：120 BPM + 中位数（初版）
- [x] 输入偏移配置持久化
- [x] 用户配置目录、难度、UI pack、音量/限幅
- [~] 实际延迟验证：输入/缓冲/30-60-144 已测；输出延迟回环阻塞（D-2026-12-20-04）
- [x] Continue/原版结算画面（F2/F3：14s 倒计时 + continue_count/info）
- [x] headless replay 与测试向量（初版）
- [x] 时钟链闭环：audibleTime、输入事件时间、30/60/144Hz 审计（见 `docs/tasks/clock-chain.md`、`docs/specs/18-clock-loops.md`；输出延迟绝对值仍受硬件/回环限制，D-2026-12-20-03/04）

### Phase 2：动态验证原版

- [x] 运行原版并确认配置文件位置（`%LOCALAPPDATA%\KOGADO\SRIntl\SR.ini` `[Game]`，`0x40E3C0` loader；D-2026-12-20-09/16）
- [x] 用反汇编与实测确认字段偏移（`0x40E3C0` loader、`0x6C3CD0` 起 option 全局、`0x43ECE0/0x43ED40` 滑块公式；D-2026-12-20-16）
- [~] 测出音频缓冲/输入延迟（缓冲 4×1 s、输入中位 15ms 已测；输出回环阻塞，见 `docs/tasks/clock-chain.md`）
- [x] 确认气槽归零、Continue、Auto 计分（D-2026-12-09-11、D-2026-12-15-01/03）
- [x] 对比判定边界与分数日志（D-2026-12-15-06、D-2026-12-16-01/03）

### Phase 3：视觉复刻

- [x] 窗体（DFM）解析：`srdfm list/dump`（16 个窗体）
- [x] 中立布局 `sr-layout/1` 导出（`srdfm export`）
- [x] reader 接入中立布局（`layout.json` + `--no-layout`）
- [x] 五线谱、音符、HitLamp（原版像素捕获 0 差异，D-2026-12-19-01/02/03/20-02）
- [x] 9 位分数、5+10 气槽（同上；气槽大段 7 帧循环已对齐）
- [x] 背景静态底图（初版）
- [x] BGANIM / ECHAR00 导入与静态帧播放（初版）
- [x] BGANIM 组内帧循环（`extra` 为每帧 30Hz delta tick 时长，SR09 [40,30]）与切组淡入
- [x] 背景转场/标题/幕布/字卡（转场/幕布/TitleP 已闭合；左上角 ♪ 曲名烘焙在
  `songbg_xx.png`，D-2026-12-20-08）
- [x] 背景转场（按 transition 表：1 = 0.5s 连续，4 = 2.13s 16 级）
- [x] 开场幕布/标题（`--intro`，默认 1.0s pre-roll）
- [x] 歌词文本渲染（WordNormal/HQ；长句内嵌逗号解析修复；原版无多行/淡入淡出，D-2026-12-20-05）
- [x] WordNormal / WordHiQuality 双 GDI 管线像素对齐（36px/72px，D-2026-12-19-03）
- [x] 运行时 UI pack 切换
- [x] OpenGL 3.3 后端（`--renderer gl`，默认仍为 SDL）
- [x] 逐帧像素对照（原版 framebuffer 捕获 + 离线 default UI 基线，`D-2026-12-19-01`）
- [x] 原版像素回归并行化（`fixture_pixel_verify.py --jobs`；20 用例 118.6s 全 0 差异，D-2026-12-20-12）

### Phase 4 前置：KGO 静态解析

- [x] 节点 1：容器解析（头部/场景/函数/特殊字符串/消息/`Scene.tbl`）
- [x] 节点 2：线性反汇编（字节精确消耗校验）
- [x] 节点 3：符号化 + 栈效应注解 + `dump-json`（`srkgo/v1`）
- [x] 节点 4：与 `SR.exe` dispatch 交叉验证（read-ahead 集合、133 个操作码）
- [ ] 节点 5：最小 VM trace（做完 1–4 再决定）

### Phase 4 前置：KGO handler 语义（A 阶段）

- [x] VM 参数栈（`Push` 0x40D450 / `Pop` 0x40D510）与 handler 参数个数校验
- [x] AVG 系列 handler 语义（`AVGSCENE` / `AVGBGM` / `AVGBGEFFECT` / `AVGBGFADE*` / `AVGSONG`）
- [x] 场景图（B 阶段）：`srkgo graph`（539 边，422 带条件）

### Phase 4：流程与结算

- [x] 曲目选择（原版 SSel 布局：`SSelBG`/`songtitle`/`songdata`/按钮）
- [x] Title / Song Select 纳入 UI pack：`screens` + 自绘 default，换 `--ui` 即切换
- [x] Option / ConfigMenu（原版 `CfgBack.png` + `CfgParts.png` atlas；难度/Word/
  Anime/AutoFree/AutoAdv/音量/显示/效果等，持久化到 `config.json` 的 `option`
  块并接入 Reader 启动参数；`--option-shot` 截屏对照，D-2026-12-20-09）
- [x] Title / Song Select 按钮状态帧与光标（D-2026-12-20-11）：
  - Title 0 普通/1 悬停（蓝）/2 按下（绿），无默认高亮，未选中 frame0 全亮
    （`unselected_mod=255`，原版截屏逐像素核对）；
  - Song Select 6 帧组（Back/Next/Play）0 普通、1..3 扫光循环（AnimeWait=4
    个 30Hz tick）、4 按下、5 禁用；Exit 4 帧组 0/1/2/3；
  - `menu_button_state.h` 纯状态机函数 + `srconfig_test` 帧矩阵；
  - Cursor.png 菜单恒 frame0（原版所有菜单截屏 265/265 精确匹配），移除旧
    250ms 帧 0/1 交替；
- [x] Difficulty 选项（H/N/E 快捷键；Option 中 RankEasy/Normal/Hard 持久化；原版难度 UI 已做）
- [x] Free Play（Title → Song Select → 双击/PLAY → reader → 曲末回选曲）
- [x] 结果/重试/Continue（F2/F3：flow + continue_count/info）
- [x] Free Play 运行时状态机（F0–F7：时钟/flow/reader/overlay/选项/时间线 profile）
- [x] Free Play 全屏遮罩过场：进入 Reader 从黑底 `Swirl`（`fade_swirl`），
  返回 Song Select 从最终关闭幕布/Reader 帧 `Windmill`（`fade_windmill`）揭示；
  32×30Hz tick、`mask > 255 - p*8` 阈值，SDL/GL 与 `--no-imgui` 可用，
  default 自有等价遮罩 PNG / local original BMP（D-2026-12-23-03）
- [x] Free Play 加载卡与主菜单往返过场：Title→Free Play 与 Song Select
  EXIT/Esc→Title 使用 `now_loading`（原版 `Wait.BMP`）线性 crossfade（32/16
  tick）+ 黑场 + Windmill 揭示；Song Select→Reader 也先经过 Wait 卡 crossfade
  + 黑场再 Swirl；`loading.start/tick/phase/end` trace、输入锁定、default 自有
  240×72 PNG / local original Wait.BMP 入库隔离、双后端动态回归
  （D-2026-12-23-04）
- [x] Title 菜单按下绿色特效：按下项按住期间保持 frame2 绿色（移出仍绿色）、
  同项松开触发动作/别处松开取消、松开后回到 hover 再开始 loading 过场；
  `TitlePressState` 单测、`menu_transition_verify.py` 真实 SDL 鼠标 press/hold/
  release trace 双后端通过（D-2026-12-23-05）
- [ ] 本地最高分（按需求跳过；延后）

### Phase 5：训练器

- [x] A-B 循环（初版）
- [x] 0.25x~2.0x 播放速度（初版）
- [x] 保持音高的时间伸缩（Signalsmith Stretch）
- [x] 偏差直方图（初版）
- [x] Perfect/Great/Good/Miss 统计（初版）
- [x] A-B 循环分段统计（初版）
- [x] A-B 循环历史（初版）
- [x] 循环历史 CSV 导出
- [x] 逐次命中偏移明细 CSV 导出
- [x] A-B 循环偏移明细导出
- [x] 气槽曲线（初版）
- [x] `FIXED60` 模式（初版）
- [x] 键位/手位提示（初版）
- [x] 训练器/FIXED60 非交互自检（`--loop-a/--loop-b/--max-loops` + `trainer_selftest.py` 12 组合矩阵，D-2026-12-20-06）

## 当前决策

- `ADR-0001`：跨平台 C++ 栈。
- `ADR-0002`：多种帧率模式，默认 `FULL`，训练器提供 `FIXED60`。
- `ADR-0003`：`devlog + specs + adr + final` 文档工作流。
- `ADR-0006`：KGO 只做容器解析 + 反汇编 + 注解，不做完整反编译。
- `ADR-0007`：运行时只读中立布局 `sr-layout/1`，不读游戏窗体。

## 当前未决

- 输入延迟补偿的绝对值；音频缓冲已确定（4×1 s / 705600 B）。
- 原版绝对输出延迟：本机当前无有效 loopback 信号（其余时钟链已闭合；
  clone 提供 submitted/audible/buffer 估算与默认0补偿）。
- 歌词字体/颜色（WordNormal/HQ 双管线已复刻）、淡入淡出/多行布局（原版无，
  N/A，D-2026-12-20-05）；`D-2026-12-20-06` 训练器/FIXED60 自检闭合。
- `MusicTimingMode` 已闭合；AVG 水波/Halo/雪/雨归属已闭合（`TStageUnit`，
  不接入 `reader_scene`）。
- 非 US 键盘布局行为已闭合（原版 DirectInput 扫描码 + 复刻 SDL 物理
  scancode，同一 `0x670A10` 表；`D-2026-12-20-10`）。

## 最近闭合

- P2 收口：B4 flow_compare 已闭合；菜单 GL 后端/单窗口复用当时按范围延后
  （D-2026-12-20-15），已由 D-2026-12-20-18 收口：菜单与 Reader 共用单窗口
  并支持 `--renderer sdl|gl` 双后端。
- Option 出厂默认与 CfgMesBox 预览修正：无 SR.ini 重跑确认 speed100/
  transparency25/autoplay2000/AutoAdv OFF/Normal Normal；`cfg_mesbox` 加入
  UI pack，fresh/saved Option 截屏含预览块全 ≤2；滑块统一公式/速度反转；
  配置损坏/未知字段保留/越界边界闭合；仅有 hard 包的 Normal/Easy 强制回退
  已由 D-2026-12-23-01 的派生可用性取代（D-2026-12-20-16）；
- GL/SDL 后端一致性与 default UI 菜单基线闭合：GL 清屏色对齐 SDL（共用常量），
  6 用例 Reader SDL/GL 全帧 max=1；default UI Title/Select/Option 确定性
  SHA-256 基线入库；C8 扫光逐 tick 边界单测与过时文档清理（D-2026-12-20-17）；
- ImGui 降级为可选训练器/调试叠层：菜单输入与回退文字、Reader 游戏内容与
  回退全部走 SDL/GL Canvas；`--no-imgui` 纯游戏流程/CLI 训练参数闭合
  （D-2026-12-21-01）；
- 输入路径探针闭合：Interception 驱动注入实测 SDL2 vs DirectInput 驱动→API
  可读延时（spin 中位 0.74ms vs 0.69ms；30/60/144Hz 轮询一致）、A+S 和弦与
  30 键映射一致（D-2026-12-21-03）；
- Option 行为接线闭合：hard-only 包 Normal/Easy 派生可用并由菜单/一次性
  `--play`/Reader 配置难度实际采用；Main Sound→歌曲流、KeyBoard→样本增益，
  仅持久化项保持无效果；Window/Full 执行真实 SDL 窗口/全屏切换
  （D-2026-12-23-01）；
- Title 菜单焦点修正：鼠标悬停离开清空高亮、点击/模式返回不保留焦点，仅
  键盘 Up/Down 保留焦点，鼠标活动清除旧键盘焦点（D-2026-12-23-02）；
- Free Play 全屏遮罩过场：入口 style `0x14` Swirl 从黑底揭示 Reader、
  退出 style `0x1B` Windmill 从最终关闭幕布/Reader 帧揭示 Song Select；
  32×30Hz tick 阈值遮罩，default 自有公式等价 PNG + local original BMP，
  SDL/GL/`--no-imgui` 单窗口连续实测、`mask_transition_verify.py` 接入回归
  （D-2026-12-23-03）；
- Free Play 加载卡与主菜单往返过场：补测 Title→Free Play 与 Song Select
  EXIT/Esc→Title；原版 `Wait.bmp` 顶部 240×72 `Now Loading` 卡在黑底
  `(1024,632)`，线性 crossfade（Title→Select 32 tick、Select→Title 16 tick、
  Select→Reader 32 tick），随后黑场 + Windmill/Swirl 揭示；default 自有 240×72
  重绘 PNG，original 仅本地导入；`menu_transition_verify.py` 双后端三路径与
  loading trace 接入回归（D-2026-12-23-04）；
- Title 菜单按下绿色特效：动态捕获确认按下后 frame2 绿色持续整个按住（拖出
  仍保持），同项松开才触发动作/别处松开取消，松开后回 hover 再 loading；
  `TitlePressState` + SDL 按下/松开/失焦接线，`menu_transition_verify.py`
  新增 `title_press_hold` 双后端真实鼠标事件回归（D-2026-12-23-05）；
- Demo 音频 EOF 卡死修复：`data/songs/demo/audio/song.wav` 8.0s 补到 12.0s
  覆盖 9s/10s 音符；Reader 有音频时以音频流时长为曲长，EOF 不再重播，正常
  `Play→Track3→Fade→Done`；`demo_audio_verify.py` 真实音频回归通过
  （D-2026-12-24-01）；
- 全屏/放大呈现改双线性：SDL 输出尺寸不等于 1280×720 时逐帧切换纹理线性
  过滤（含歌词 overlay），1:1 窗口保持最近邻；GL 歌词 overlay 放大时改
  `GL_LINEAR`；新增 `--window-size` 截屏钩子与 `window.scale` trace；
  `fullscreen_scale_verify.py`（放大 SDL/GL parity max=1、双线性/最近邻
  对比、1920×1080 真实桌面全屏 trace）接入回归（D-2026-12-24-02）；
- 原版全屏机制确认与放大评估：hook 新增 `d3d9.reset.before/after` 日志，
  实测原版 Full 为 D3D9 `Reset(Windowed=0)` 独占 1280×720 显示模式
  （桌面/窗口切为 1280×720、无边框 topmost），游戏内 MINFILTER/MIPFILTER
  为 POINT 但 1:1 输出，最终缩放由 GPU/显示器完成且软件截屏不可见；
  `upscale_algorithm_compare.py` 对比 nearest/bilinear/bicubic/lanczos
  （nearest 39% 相邻行列重复、155k 像素 >8 差异），决定保留 clone 桌面
  原生全屏 + 双线性算法放大（D-2026-12-24-03）；
- 软缩放滤镜管线：GL 新增 1280×720 离屏 FBO 后缩放与
  `--scale-filter bilinear|sharp|fsr1|bicubic`（默认 bilinear 直绘不变）；
  sharp（整数 prescale，分数倍等同整帧双线性、2×/3× 清晰）、FSR1 EASU
  12-tap 边缘自适应、Catmull-Rom bicubic；Iris Xe 1080p 基准：
  bilinear 2.87ms / sharp 3.02ms / fsr1 5.86ms / bicubic 5.97ms，
  默认保持 bilinear，fsr1/bicubic 作为高画质可选（D-2026-12-24-04）；
- 非 Windows 文字回退闭合：`TextRenderer` 增加 stb_truetype 栅格化路径
  （系统/指定字体，Canvas 输出；Windows 保持 GDI），`SR_TEXT_RENDERER=stb`
  交叉验证通过（D-2026-12-21-02）；
- 乐曲完整解包与运行时去 PAK 闭合：`srimport --song` 全量提取 Song/Key/
  audio/原始条目并生成 menu_art，`srplayer` 不再接受 `--game` 或读取 `.pak`；
  `song_import_verify.py` 接入回归（D-2026-12-20-21）；
- UI 完整解包与 default 语义对齐闭合：`srimport --ui` 一次输出
  textures+ui.json+layout.json，default 生成器可复现且语义校验通过
  （D-2026-12-20-20）；
- 菜单交互修正闭合：Title 单击触发、系统光标隐藏/Reader 恢复、Song Select
  EXIT 返回 Title；双后端 trace/点击回归通过（D-2026-12-20-19）；
- 单窗口连续应用与菜单 GL 后端闭合：`AppSession` 复用唯一窗口/后端/ImGui，
  menu→reader→menu `--app-trace` 仅一次 create/destroy；菜单原版截屏双后端 ≤2、
  SDL/GL 同帧 max=1（D-2026-12-20-18）；
- 菜单截图回归闭合：`--menu-shot` 钩子 + `menu_pixel_verify.py`；Title 三态/
  Song Select 三态/Option 默认与原版截屏对齐（<=2，含 CfgMesBox 预览块），并修正
  `_cn` 卡片语言、song_card/song_data/EXIT 坐标与调试文字（D-2026-12-20-14）；
- 多键/和弦同 tick 队列闭合：到达顺序入队、同扫描 lane 只消费一次、不同 lane
  独立；`fixture_smoke` 新增同 lane 重复与多 lane 重复用例（D-2026-12-20-13）；
- 气槽 7 帧爆闪与分数数字复核闭合：`0x44EF10` 动画 tick/帧公式、`0x4517D0`
  9 位直接重算无滚动，与 clone 实现及原版捕获一致（D-2026-12-20-13）。
- 气槽归零不立即失败（`D-2026-12-09-11`）。
- 原版 Free Play 失败路径 state/Continue/result 与 clone 对照通过
  （`D-2026-12-15-01`）。
- 原版 trace 的歌曲时钟停滞根因：DirectSound `GetCurrentPosition` 单全局
  hook，已改为逐 buffer 真实指针并默认关闭（`D-2026-12-15-02`）。
- Free Play CLEAR/ABORT 原版实测与 clone 对照通过；AutoFree 气槽 59/分数 0
  （`D-2026-12-15-03`）。Retry 输入注入待补。
- AutoFree 同曲动态对比（3 次重复）：按 `judge_words` 对齐后判定时钟在
  ±1 个 10ms quantum 内；`--audio-clock play` 把墙钟相位从 -22ms 收到
  -2~-6ms；原版也有一次 40ms hitch。见 `D-2026-12-15-04`。
- Continue 倒计时 14 s、可无限重试、结果码 0/1/2（`specs/21`）。
- Auto 音符不加分、不增加连击（`D-2026-12-09-11`）。
- 结算无 S/A/B 等级；`Rank*` 是成绩/最高分菜单（`specs/21`）。
- 背景转场 1..4 的 16 步 tick 公式、Caption 相位、FAIL Continue 12 帧与
  自动 Miss 时钟修正完成；原版像素捕获 0 差异（`D-2026-12-19-02`）。
- BGANIM 帧时长/切组、WordNormal/HiQuality 双管线、音符毫秒位置、角色
  绿幕与 SR09 空歌词清空完成；15 个原版像素捕获 0 差异（`D-2026-12-19-03`）。
- 空按扣气槽规则闭合：无候选 keydown 进入 `0x45208A` Miss，每扫描同 lane
  只消费一次、不同 lane 独立；SR09 75/75 hit 与 6597 帧状态对齐，
  `sr09_empty_press` 30 帧像素 0 差异（`D-2026-12-20-01`）。
- 动态视觉全周期闭合：SR09 全部 BGANIM/CHAR00 事件 225 帧、SR03 口型循环
  172 帧、SR03 空歌词 WordNormal/HQ 各24 帧全部 0 差异；BGANIM 门控/角色
  上一帧时钟/音符两遍层序/Kuchi 色键/alpha254 覆盖度修正（`D-2026-12-20-02`）。
- 真实运行时时钟链闭合：输入→判定中位 15ms（0/15/16/31/32ms 分布）、
  `now` 恒为 882k+2、30/60/144 fixture offset 与 grade 逐项0差、实时面板
  submitted/audible/buffer/jitter/last-judgment 与 FIXED60 复核
  （`D-2026-12-20-03`）。
- `MusicTimingMode` 静态闭环：默认 WAVE 读流位置；`TIMER` 使用 timer-ms
  累加 `[app+0x328]`×88.2；三处采样 Play 调用点与 clone TIMER 开关已记录
  （`D-2026-12-20-04`）。
- AVG 水波/Halo/雪/雨归属闭合：`TStageUnit`/AVG 场景 tick，`AVGBGEFFECT` 仅
  AVG 背景，雨无粒子；歌词长句内嵌逗号解析修复并单测，多行/淡入淡出确认 N/A；
  菜单按钮文字烘焙贴图本地原版对照 0 差异（`D-2026-12-20-05`）。
- 训练器/FIXED60 非交互自检闭合：`--loop-a/--loop-b/--max-loops`、12 组合
  30/60/144×write/play×fixed60 矩阵、`sraudio_test` 与 `trainer_selftest.py`
  （`D-2026-12-20-06`）。
- 单一游戏可执行文件合并闭合：`srplayer` 同时提供 Title/Song Select 菜单与
  Reader/训练器，PLAY 进程内启动 Reader 并返回选曲，删除 `CreateProcess/system`
  子进程路径；`player_selftest.py` 覆盖直接 Reader、菜单启动与返回恢复；
  14 单测、fixture 全套与原版像素 20 用例通过（`D-2026-12-20-07`）。
- 视觉演奏闭环基线（D-2026-12-24-05）：`tools/vision` 独立 C++ 子工程
  （LibTorch/模型/Interception 外部依赖，无 OpenCV），`srvision_verify.py`
  collect/compare/baseline/check；SR01 原版与 clone 235/235 命中 0 Miss，
  `baseline.json`（`play_ofs_px=10`）clone 235 Perfect score 68441，原版
  233/224 Perfect（score 66095/56228）；修复 clone legacy 实时按键在
  `deltaTicks==0` 帧被清空的问题；证据
  `docs/evidence/logs/2026-12-24-srvision-baseline.txt`。
- 跨曲目视觉演奏矩阵（D-2026-12-24-06）：全部 11 槽位导入；单分支 +
  QPC 定时触发三套固定 profile（原版/clone original/clone precise）；
  33 局整曲 9441 notes 全 0 Miss、clear；original 10/11 曲全 Perfect
  （3146/3147），clone_original 9/11（3145/3147，2 Great），clone_precise
  5/11（3134/3147，13 Great）；无单一跨曲目 profile 全 11 曲 0 Great，
  已记录失败归因与边界；证据
  `docs/evidence/logs/2026-12-24-srvision-all-songs-matrix.txt`。
- 多时钟时序模型与抖动仿真（D-2026-12-24-07；D-2026-12-24-08 修正）：
  `specs/22-timing-model.md` 给出原版/clone legacy/clone precise/srvision
  的多时钟事件图、抖动分类、最优/平均/最差。D-08 修正后原版与 legacy
  共用同一 30/40ms 窗口与 13.333ms 阈值（原版 26ms 有效阈值旧口径撤回），
  标称仿真 original 99.94%、legacy 99.93%、precise 99.58% Perfect；
  scale=2 时 legacy 98.37% vs original 98.52%（几乎一致），precise 81.42%；
  证据 `docs/evidence/logs/2026-12-24-srvision-timing-sim.txt/.json`。
- precise 时间戳映射测量与 audio-trigger 仿真（D-2026-12-24-09）：实测
  SDL event timestamp 基本是事件泵时刻，handle 比注入晚 1.5–16.3ms
  （std4.7ms），precise 额外抖动主要来自主循环泵延迟和锚点 clamp；高精度
  锚点外推实验无效已回退，修复需独立高频输入时间戳。audio-trigger 仿真
  显示理想音频触发 σ≤2–3ms 可全 Perfect，外部当前 precise 映射 444-note
  全 Perfect 仅约 78%。证据
  `docs/evidence/logs/2026-12-24-precise-mapping-probe.txt`。
- precise 高频输入时间戳 + 音频回调锚点修复（D-2026-12-24-10）：1kHz
  Win32 QPC poll 线程（检测延迟 1.17ms±0.59ms）+ audio callback
  cursor/steady_clock 锚点，消除 SDL 泵延迟与 441 帧/9.19ms 锚点锯齿。
  SR01 235/235 + SR08 310/310 全 Perfect（545/545，mean 1.90ms/std3.46ms/
  max |err|10.02ms）；默认 `--clock precise` 启用，
  `--no-precise-input-poll` 回退。仿真新增 D-10 模型：
  per-note Perfect 99.924%/Great 0.076%，444-note 全 Perfect ~71.4%；
  audio-trigger 表同时保留旧/新映射，外部 harness 仍受 0.15% 长尾限制
  （σ_audio=0 时 444-note 全 Perfect ~78%）。证据
  `docs/evidence/logs/2026-12-24-precise-input-poll-fix.txt` 与
  `docs/evidence/logs/2026-12-24-srvision-timing-sim.txt`。
- vision harness `LastPresentTime` 帧时钟（D-2026-12-24-11）：
  `trigger.use_present_qpc` 默认启用，用 DXGI 呈现时间替代 acquire 时刻
  做 tracker feed 与 `due_qpc` 预测（无效则回退）。实测 acquire-present
  原版 mean0.98ms/std1.65ms/max12.09ms、clone mean0.10/std0.11ms；原版
  整曲 SR01 235/235 Perfect（matrix_v2 前 234/235），三套 profile 的短
  前缀均 66/67 全 Perfect。证据
  `docs/evidence/logs/2026-12-24-vision-present-qpc.txt`。全 11 曲矩阵
  未重跑；更长程动态预测与异步推理仍待做。
- matrix_v3_precise 全 11 曲验证（D-2026-12-25-01）：D-10/D-11 默认配置
  得到 **10/11 曲全 Perfect、3146/3147 Perfect、1 Great、0 Miss**；
  长程动态重排实验 v4/v5 因掉帧/像素跳变退化（62G / 12G+2Miss）已全部
  回退，保留静态 horizon22/lead-19。同步修复 verify 焦点 IME，使
  clone original 恢复正常判定。证据
  `docs/evidence/logs/2026-12-24-matrix-v3-and-dynamic-experiment.txt`。
- 全 profile matrix_v3（D-2026-12-25-02）：precise 10/11、3146/3147、
  1G；original 10/11、3146/3147、1G；clone_original 5/11、3129/3147、
  17G、1M（宿主捕获掉帧高发，SR08 15 帧 dt>25ms）。clone_original
  `lead_ms=-36.7` 实验整曲 3131/16G，全部变晚向（跨扫描边界），已回退，
  官方 profile 保持 -22.7。证据
  `docs/evidence/logs/2026-12-25-matrix-v3-full-and-clone-original-lead.txt`。
- clone BGA 预热修复（D-2026-12-25-03）：`drawBackground` 懒加载
  PNG+GL 上传导致 bgpic cue 同步掉帧；启动预热全部 BGPIC/BGANIM/角色贴图
  后总掉帧 71→6，SR08 单曲 15→1。clone_original profile 更新为固定
  `lead_ms=-35.7`，matrix_v7 **8/11 曲全 Perfect、3144/3147 Perfect、
  2 Great/1 Miss**；证据 `docs/evidence/logs/2026-12-25-bga-preload.txt`。
  precise 预热短测正常但宿主时序退化期 matrix_v8 不作 clean baseline。
