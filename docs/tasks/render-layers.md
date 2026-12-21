# 渲染层任务（Free Play）

- 关联：`specs/20-render-layers.md`、`specs/19`、`reference/addresses.md`
- 状态：完成（阶段 B；像素捕获对照达文档化容差，离线像素基准入库）
- 图例：`[x]` 完成 / `[~]` 部分 / `[ ]` 待办

## A. 层与资源

- [x] 节点绘制委托 `[node+0x84h]`：`0x497E00` 设置、`0x497B80` 调用
- [x] music unit 三个回调：`0x450850` / `0x44F2B0` / `0x4511E0`
- [x] 资源名：`SongSheet.png`、`SongNote.png`、`SongAlphabet.png`、
      `SongHitLamp.bmp`、`SongGclef.png`、`SongPopLarge.png`、
      `SongScoreFrame.png`、`WordP`、`Curtain00..10`
- [x] 数字资源：`PopBig01..10`、`PopSmall01..10`、`Score00..09`
- [x] 图集尺寸：note 205×198、alphabet 410×105、clef 84×232、
      gauge_big 34×266、gauge_small 15×34、score_digits 18×290
- [x] 节点树 z 序：谱号 < 音符 < HitLamp；光标最后合成（`clef.log`/`hitlamp.log`）
- [x] 歌词与音符垂直不重叠（375..413 vs 450..720），无需相对 z 序
- [x] 音符透明色：`0x490A00` idx 4 → `0x4827A0`，key=0（零键色拷贝）
- [x] blitter 表无 alpha：idx 1/2/3/4 键色拷贝，6/7/8/9 反向拷贝

## B. 元素

- [x] 音符条：`type%5` 列、`type/5` 行，41×99
- [x] 字母：`lane%10` 列、`lane/10` 行，41×35；行 0..4 y=59，行 5..9 y=0
- [x] HitLamp：`[+220h]=3`，高亮显示 3 tick 后隐藏（灯座在 SongSheet）
- [x] 气槽：5 大段（7 帧）+ 10 小段（2 帧），`0x451670`
- [x] 分数：`Score00..09`，10 个 18×29，9 位，`0x4517D0`
- [x] 谱号：`0x44EF10`，宽 `2*(63-k*42/8)`，高 `2*(174-k*116/8)`
- [x] 歌词：WordP 1152×38，GDI 文本 + `0x4938B0`（sub）→ `0x4936C0`（add）
- [x] `[+54]` = MMX 支持标志（`[0x703994]>>23&1`），MMX 机器走减/加表
- [x] 歌词四邻域平移 `(0,1)/(1,0)/(2,1)/(1,2)` 共 4 次；描边值 `0x44`
- [x] BGA：4 槽/资源选择已知；绘制走 `0x492B20` → key=0 零键色

## C. 动态校验

- [x] 现有 trace 复核：`clef.log`/`hitlamp.log`/`blit.log` 的 z 序与裁剪
- [x] `0x497B80` 新断点：记录节点指针、层顺序
- [x] `0x44F2B0` 新断点：记录 rect/type/lane
- [x] `0x44EF10` 新断点：记录 level、scale、目标对象
- [x] `0x451F64` 新断点：记录 lamp 计数与显隐
- [x] 参考帧对照：原版 6 组 framebuffer 捕获（hit/trans/lyrics/lyricend/clear/fail）
      与离线 default UI 像素基准

## D. 验收

- [x] 每个元素都能给出：资源名、帧公式、源矩形、目标矩形、
      锚点、alpha、层序、更新时钟
- [x] 用替代资源复刻时布局/时序一致
- [x] `specs/20` 无 `[未决]` 结构项
- [x] 像素级实现细节：音符左视口 11px、HitLamp 双 tick 快照与显隐顺序、
      气槽大段循环、谱号缩放采样、Caption 1×2 与闪烁相位、空歌词 `@,,`、
      Auto 模式首帧、SDL/GL 原生歌词合成（D-2026-12-19-01）
- [x] 像素回归：`fixture_pixel_verify.py` 离线 A/B+基线、`--original` 原版对照；
      `fixture_verify.py --pixel` 接入
- [x] 第二轮像素收尾（D-2026-12-19-02）：
  - 背景转场 transition 1..4 改为 16 步 / delta tick 驱动
    （`step=min(16, ticks/kind)`，激活帧 delta 不计）；新增 `trans12_full2`
    （64 帧）与 `trans4`（24 帧）原版捕获，均 0 差异；
  - 切片 fixture 起点按已耗时估算 tick，修复 clear/retry 曲末背景误从第 0 步开始；
  - Fade 幕布不截 bottom 到 450，由 canvas clip 裁剪；render compare 可见
    bottom 对齐 `min(450, ry+rh)`；
  - hook `SRHOOK_AUTOFREE=2` 进入 Demo，Caption 预置相位修正为 82 ticks →
    timer=7/frame=1；`capdemo` 91 帧全过；
  - FAIL Continue 覆盖层 12 帧全覆盖（fixture 60..783，`fail_overlay`）；
  - 自动 Miss 走 `updateWithClock`（delta>0 + committed loWords），新增单测；
  - 13 个 `--original` 原版捕获用例全部 0 差异；`fixture_verify.py --pixel`
    与 12 个 C++ 测试全过。
- [x] 第三轮动态视觉与 Word 模式（D-2026-12-19-03）：
  - BGANIM `extra` 实测为每帧 30Hz delta tick 时长（SR09 group3
    `bg06=40, bg07=30`），组内帧循环与切组 transition0/1 均按捕获对齐；
  - 新增 `sr09_bganim`(70 帧)、`sr09_bganim_early`(30 帧)、
    `sr09_bganim_end`(21 帧) 原版捕获，全部 0 差异；coarse 53 帧同通过；
  - WordNormal 36px 非抗锯齿 32bpp DIB + `#444444` 四邻域描边与
    WordHiQuality 72px 抗锯齿 2x mask/2x2 box 双管线分离，各 10 帧捕获 0 差异；
  - 音符 x 改整数毫秒快照公式，修复 exact-ms 音符 1px 偏差；离线基线更新；
  - `srimport` 按原版行顺序修正乱序事件时间，重导本地 SR09 后补到 99.0s
    全局空歌词；Kuchi 绿幕 `(0,200,0)` 透明与角色 cue 严格时序修正；
  - 新发现待办：无 note 时 keydown 原版会使气槽 -1（当前 clone 尚未实现，
    见 D-03 §6）；后续进入时钟/判定阶段处理。
- [x] 第四轮判定规则（D-2026-12-20-01）：空按/错 lane/未入窗/已判 Note/
      Auto 轨道的 keydown 实现为 `0x45208A` Miss（gauge-1、连击清零、谱号
      Miss，不消费 Note/不加分）；同扫描同 lane 只消费一次，不同 lane 独立；
      难度过滤键不扣槽。新增 `sr09_empty_press` 原版像素捕获 30 帧 0 差异，
      SR09 trace2 输入 75/75 hit 与 6597 帧状态 0 mismatch；`srjudge_test`
      覆盖全部边界，`fixture_smoke` 多重按键期望按新规则更新。
- [x] 第五轮动态视觉全周期（D-2026-12-20-02）：
  - 新增 `sr09_cycle` 225 帧覆盖全部 BGANIM/CHAR00 事件，`sr03_echar`
    172 帧覆盖 SR03 口型循环与 BGANIM transition4/1；
  - BGANIM transition!=0 门控改为当前原始音频时间（transitions 1..4 的
    16 步 delta tick 阶梯不变）；CHAR00 组选择用上一帧已存音频时间，
    口型相位用上一帧量化 30Hz 时间；
  - `drawNotes` 改为两遍绘制（全部 note 后全部 alphabet），修复重叠和弦
    4px 差异；
  - Kuchi 透明键同时覆盖左上角像素色（SR03 `(255,250,228)`）与绿幕阈值；
  - alpha=254 覆盖度按 255 处理，`x=1279` 残差降到 ≤2（默认容差不变）；
  - 新增 SR03 空歌词 WordNormal/HQ 捕获各 24 帧；20 个原版像素用例、
    离线 A/B+更新后基线、fixture 全套与 12 个 C++ 测试全部通过。
- [x] 第六轮 AVG 特效/歌词/菜单文字（D-2026-12-20-05）：
  - AVG 水波/Halo/雪/雨归属 `TStageUnit`（AVG），不接入 `reader_scene`；
  - `song.txt` 歌词内嵌逗号长句解析修复并单测；原版无多行/淡入淡出（N/A）；
  - Title/SSel 按钮文字烘焙贴图，本地原版截图 `final_title`/`final_sr03`
    逐像素 0 差异；`ui_pack_test` 补齐 sprite 名称断言；20 原版像素用例全过。
- [x] 第七轮训练器/FIXED60 自检（D-2026-12-20-06）：
  - `--loop-a/--loop-b/--max-loops` 非交互 A-B 循环（fixture 与非 fixture）；
  - `trainer_selftest.py` 30/60/144 × write/play × fixed60 12 组合；
  - `sraudio_test` 覆盖 submitted/audible；14 个 C++ 测试全过。
- [x] 第八轮开场左上角「♪ 曲名」归属（D-2026-12-20-08）：
  - 核对原版 `Song.pak` 四语言 `songbg_{cn,zh,ja,en}.png`，左上角均烘焙
    「♪ 秘密」/「♪ Secret」文字；克隆 `out/sr03_clone_15.bmp` 对应 ROI 与
    `songbg_zh.png` 逐像素 0 差异；无需运行时文本层。
- [x] 第九轮 C8 菜单按钮状态帧与光标（D-2026-12-20-11）：
  - 原版截屏实测 Title 0/1/2、SSel 6 帧组 0/1..3/4/5、Exit 4 帧组 0/1/2/3；
  - `menu_button_state.h` 状态机 + 30Hz AnimeWait 扫光循环；Title 无默认高亮、
    未选中 `unselected_mod=255`；`srplayer` 照此绘制并支持 PLAY 禁用帧；
  - 菜单 Cursor 固定 frame0（移除 250ms 0/1 交替）；`srconfig_test` 帧矩阵通过。
- [x] 第十轮原版像素回归并行化（D-2026-12-20-12）：
  - `fixture_pixel_verify.py` 抽出 `run_original_case` + `--jobs N`（默认 4）；
  - `--original --jobs 4` 20 个捕获全量 118.6s，全部 diff_pixels=0 max<=2；
    离线 default UI A/B=0 保持通过。
- [x] 第十一轮菜单截图回归（D-2026-12-20-14）：
  - `srplayer --menu-shot <title|select|option> <bmp>` 与 `--menu-mouse`/
    `--menu-mouse-down`/`--menu-tick`/`--menu-song`/`--menu-difficulty` 测试钩子；
  - `menu_pixel_verify.py` 对照原版本地 Title/SongSelect/Option 截屏全部通过
    （Title/Select <=2，Option 仅透明度预览块 <=10）；
  - 修正 Song Select `_cn` 语言图优先、song_card (376,87)/song_data (439,332)/
    EXIT x=1065、移除 clone 调试文字；`fixture_verify --pixel-original` 接入。

- [x] 第十二轮 GL/SDL 后端一致性与 default UI 菜单基线（D-2026-12-20-17）：
  - `GlCanvas` 清屏色改为与 SDL 共用的 `(12,12,18)`（`kReaderClearR/G/B`）；
    `reader_backend_verify.py` 6 用例 SDL vs OpenGL 全帧 max=1（gt1=0）；
  - `default_menu_verify.py` 渲染 default UI Title 三态/Select initial/Option
    fresh 两次并比对 SHA-256 基线 `default_menu_baseline.json`，接入
    `fixture_verify.py --pixel`；
  - C8 Song Select 扫光逐 tick 边界（0/3/4/7/8/11/12）与 30Hz 换算边界
    （33/34/999/1000ms）单测补齐；文档过时的“难度折叠 UI 未做/精确对比待做”
    描述清理。

- [x] 第十三轮单窗口连续应用与双后端菜单（D-2026-12-20-18）：
  - 新增 `src/app/app_session.*`：进程内唯一 SDL 窗口 + SDL/GL 后端 + Canvas +
    ImGui 上下文，`srplayer_main` 在 Title/Select/Option/Reader 间复用；
  - 菜单渲染迁移到 `render::Canvas + render::Texture`（新增 `Texture::loadFromMemory`），
    `--renderer gl` 下菜单与原版截屏 ≤2、SDL vs GL 同帧 max=1；
  - 新增 `tools/analysis/continuous_app_verify.py`：`--app-trace` 断言
    menu→reader→menu 仅一次 `window.create`/`window.destroy`、句柄不变；
    fixture 与真实渲染路径双后端全过，并验证 headless one-shot 不建窗口；
  - `default_menu_verify.py`/`menu_pixel_verify.py`/`reader_backend_verify.py`
    扩展双后端；统一回归 `fixture_verify.py --pixel` 与 20 个原版捕获全过。

- [x] 第十四轮菜单交互修正（D-2026-12-20-19）：
  - `AppSession` 设置 `ImGuiConfigFlags_NoMouseCursorChange`，菜单隐藏系统指针、
    Reader 恢复、返回菜单重新隐藏；`--app-trace` 记录 `cursor.visible=0/1`；
  - Title 菜单项改为单击触发（`singleClicked`）；新增 `--menu-click` 测试钩子；
  - Song Select `EXIT` 改为返回 Title 而非 push `SDL_QUIT`；
  - `continuous_app_verify.py` 双后端覆盖光标顺序、Title 单击 Free Play/Option、
    Select EXIT→Title 单窗口断言，全部通过。

- [x] 第十五轮完整 UI 解包与 default 语义对齐（D-2026-12-20-20）：
  - `srimport --ui` 36 贴图 + ui.json（caption cell/grid、continue/frame_bottom
    layout rect）+ SR.exe MusicUnit layout.json 一次输出；
  - default UI `auto_tint` 对齐 `#808080`，生成器支持 `--out`；
  - 新增 `tools/analysis/ui_pack_verify.py` 并接入 `fixture_verify --pixel`，
    校验 default 提交包可复现及 original/default 语义一致；
  - 本地 `assets/ui/original` 已重新解包并与新工具输出一致。

- [x] 第十六轮乐曲完整解包与运行时去 PAK（D-2026-12-20-21）：
  - `srimport --song` 支持 ID/直接曲目目录、`--list-songs`，完整解包 Song.pak
    全部图片到 `bg/`、非图片原始条目到 `source/`、Key.pak 全部条目到
    `samples/`、`song.ogg` 到 `audio/`，并生成 `song.json.menu_art`；
  - `srplayer` 移除 `--game`/`HyPack` 运行时引用，Song Select 从歌曲包
    `menu_art` 或 `bg/songtitle_*` 等文件加载；无 `--game` 对比原版截屏 ≤2；
  - 新增 `song_import_verify.py` 接入 `fixture_verify --pixel`，本地 SR01/SR03/
    SR09 已重新导出完整包。

- [x] 第十七轮 ImGui 降级为可选叠层（D-2026-12-21-01）：
  - 菜单输入改为直接 `SDL_PollEvent` 状态机，移除全部 ImGui 调用；
  - 新增 `render::TextRenderer`（GDI RGBA alpha 纹理 + `Texture::loadFromRgba`）
    绘制菜单回退/状态文字及 Reader 歌词/Continue 回退，均走 Canvas；
  - `AppSession` ImGui 懒初始化 + `setImGuiAllowed`/`ensureImGui`；
    `--no-imgui` 全程无 `imgui.init`，默认交互训练循环按需初始化；
  - 补齐 `--music-volume`/`--sample-volume`/`--show-notes`/`--draw-score`
    CLI 控制参数；
  - 新增 `no_imgui_verify.py` 接入 `fixture_verify --pixel`，default UI
    select_initial 文字栅格化基线更新，统一回归全过。

- [x] 第十八轮跨平台文字回退（D-2026-12-21-02）：
  - `TextRenderer` 增加 stb_truetype 路径（STBTT_STATIC + `imstb_truetype.h`），
    非 Windows 自动使用；Windows 保留 GDI，并支持 `SR_TEXT_RENDERER=stb` 强制
    验证；
  - UTF-8 码点解码、字宽/字距/基线、coverage alpha → RGBA 纹理 → Canvas；
  - 字体候选覆盖 Linux/macOS，支持 `--font` 与 `SR_FONT`；CMake 检测
    `imstb_truetype.h` 并定义 `SR_HAVE_STB_TRUETYPE`；
  - `no_imgui_verify.py` 增加 `text_stb_fallback` 字形像素检查。
