---
status: verified
confidence: high
evidence: [D-2026-10-18-10]
---

# 09 UI Pack 格式

## 目标

把音游 UI 从代码里解耦出来：

- 原版 UI 作为本地“黄金参考”；
- default UI 作为可提交、可分发的自有素材；
- 两套包使用同一套 `ui.json` 契约和渲染器；
- 布局、sprite 帧数、锚点固定，只替换纹理。

## 目录结构

```text
assets/ui/<pack>/
├─ ui.json
└─ textures/
   ├─ sheet.png
   ├─ note.png
   ├─ hit_lamp.png
   ├─ score_frame.png
   ├─ score_digits.png
   ├─ gauge_big.png
   ├─ gauge_small.png
   ├─ frame_top.png
   ├─ frame_bottom.png
   ├─ frame_left.png
   ├─ frame_right.png
   ├─ clef.png
   ├─ curtain.png
   ├─ caption_auto.png
   ├─ caption_demo.png
   ├─ continue_count.png
   ├─ continue_info.png
   └─ alphabet.png
```

- `assets/ui/original/` 只保存在本地，不提交。
- `assets/ui/default/` 提交，使用项目自有素材。
- `ui.json` 的 schema：`schemas/ui.schema.json`。

## `ui.json`

```json
{
  "format": "sr-ui/1",
  "name": "original",
  "canvas": { "width": 1280, "height": 720 },
  "layout": {
    "sheet": { "x": 267, "y": 450, "w": 1013, "h": 270 },
    "hit_line_x": 124,
    "score_frame": { "x": 0, "y": 450, "w": 267, "h": 270 },
    "hit_lamp": { "x": 392, "y": 450, "w": 39, "h": 45 },
    "clef": { "x": 261, "y": 412, "w": 126, "h": 348 },
    "word_panel": { "x": 64, "y": 375, "w": 1152, "h": 38 },
    "title_panel": { "x": 361, "y": 137, "w": 562, "h": 220 },
    "caption_panel": { "x": 512, "y": 60, "w": 256, "h": 72 },
    "frame_top": { "x": 46, "y": 0, "w": 1185, "h": 59 },
    "frame_bottom": { "x": 46, "y": 434, "w": 1185, "h": 16 },
    "frame_left": { "x": 0, "y": 0, "w": 46, "h": 459 },
    "frame_right": { "x": 1231, "y": 0, "w": 49, "h": 459 }
  },
  "sprites": {
    "note": { "file": "textures/note.png", "cell": [41, 99], "grid": [5, 2] },
    "score_digits": { "file": "textures/score_digits.png", "cell": [18, 29], "grid": [1, 10] },
    "gauge_big": { "file": "textures/gauge_big.png", "cell": [34, 38], "grid": [1, 7] },
    "gauge_small": { "file": "textures/gauge_small.png", "cell": [15, 17], "grid": [1, 2] },
    "curtain": { "file": "textures/curtain.png", "cell": [1280, 24], "grid": [1, 3] }
  },
  "note_geometry": {
    "y_by_column": [130, 114, 98, 82, 96, 80, 64, 48, 82, 96],
    "sprite_by_column": [0, 1, 2, 3, 8, 7, 6, 5, 3, 8]
  },
  "score_layout": {
    "digits": [{ "x": 213, "y": 95 }],
    "gauge_big": [{ "x": 40, "y": 165 }],
    "gauge_small": [{ "x": 39, "y": 216 }]
  },
  "animations": {
    "hit_lamp_frames": 3,
    "gauge_big_frames": 7,
    "gauge_small_frames": 2,
    "curtain_frames": 3
  },
  "fonts": {
    "lyrics": { "family": "MS UI Gothic", "size": 18, "color": "#FFFFFF" }
  },
  "colors": {
    "auto_tint": "#808080",
    "active_tint": "#FFFFFF"
  }
}
```

## 固定约束

| 项 | 值 |
|---|---|
| 画布 | 1280×720 |
| 判定线 | SheetP 内 x=124 |
| 五线谱 | 267,450,1013,270 |
| 分数面板 | 0,450,267,270 |
| 判定灯 | 392,450,39,45 |
| 高音谱号 | 261,412,126,348；贴图 84×232，动态 0.76×~1.5× |
| 音符 | 41×99，5×2 |
| 分数数字 | 18×29，1×10 |
| 大圆 | 34×38，1×7 |
| 小圆 | 15×17，1×2 |
| 幕布 | 1280×24，1×3 |
| 遮罩（可选） | `fade_swirl` / `fade_windmill` 1280×720 8-bit 亮度图 |
| 加载卡（可选） | `now_loading` 240×72（或原版 240×352，取顶部 240×72） |
| 字母贴图 | 41×35，10×3，按轨道 0..29 排列 |

## 渲染器规则

- 不直接引用原版文件名，只按 `sprites.<name>` 加载。
- 所有坐标来自 `layout` / `score_layout`。
- 音符纵向位置来自 `note_geometry.y_by_column`。
- 音符 sprite 类型来自 `note_geometry.sprite_by_column`。
- 字母贴图按轨道索引取 41×35 单元，叠在音符符头上。
- 谱号是动态的：以 `(324,586)` 为中心，按判定反馈等级缩放；等级/尺寸表见 `specs/05`。
- 动画帧数来自 `animations`。
- 文本字体/颜色来自 `fonts`。
- 自动/可弹音符的 tint 来自 `colors`。

## Title / Song Select 屏幕（`screens`，可选）

`ui.json` 可以带一个可选的 `screens` 段，让 `srplayer` 也只消费 UI pack。
没有 `screens` 的包 = 纯演奏包，行为不变。

```jsonc
"screens": {
  "title": {
    "background": "title_back",
    "menu_x": 105,
    "frame_height": 47,
    "selected_frame": 1,
    "unselected_mod": 255,
    "items": [
      { "sprite": "title_start", "y": 46 },
      { "sprite": "title_load",  "y": 93 },
      { "sprite": "title_album", "y": 169 },
      { "sprite": "title_music", "y": 216 },
      { "sprite": "title_free",  "y": 295 },
      { "sprite": "title_score",  "y": 371 },
      { "sprite": "title_option", "y": 447 },
      { "sprite": "title_quit",   "y": 523 }
    ]
  },
  "select": {
    "background": "ssel_bg",
    "frame":     { "sprite": "ssel_frame", "x": 368, "y": 80,  "w": 543, "h": 229 },
    "song_card": { "x": 376, "y": 87,  "w": 528, "h": 216 },
    "song_data": { "x": 439, "y": 332, "w": 400, "h": 294 },
    "buttons": {
      "back": { "sprite": "ssel_btn_back", "x": 248,  "y": 588, "frame_height": 46 },
      "next": { "sprite": "ssel_btn_next", "x": 863,  "y": 588, "frame_height": 46 },
      "play": { "sprite": "ssel_btn_play", "x": 550,  "y": 647, "frame_height": 50 },
      "exit": { "sprite": "ssel_btn_exit", "x": 1065, "y": 680, "frame_height": 26 }
    }
  }
}
```

规则：

- 帧高由 `frame_height` 给出，帧数由纹理实际高度 / 帧高决定，代码不写死；
- `title.selected_frame` 指定焦点/悬停帧号（原版 1）；未选中项用 `unselected_mod`
  调制 RGB，原版实测为 **255**（全亮 frame0，D-2026-12-20-11；旧 110 推断作废）；
- Title 无默认高亮：悬停/键盘焦点画 frame1（蓝），鼠标左键按下 Title 项后该项
  在整个按住期间画 frame2（绿），即使光标移出该项仍保持绿色；在按下项上松开
  才触发该项动作并回到悬停/普通状态，在别处松开则取消；按下后不保留点击焦点。
  键盘 Up/Down 保留焦点，鼠标移动/悬停接管时清除旧焦点（`TitleFocusState`，
  D-2026-12-23-02；`TitlePressState`，D-2026-12-23-05）；`--menu-mouse-down`
  可保持绿色测试态，`--menu-click` 在一帧内完成按下+松开以保持截图确定性；
- Song Select 按钮状态帧（D-2026-12-20-11）：6 帧组（Back/Next/Play）0 普通、
  1..3 悬停扫光循环（`AnimeWait=4` 个 30Hz tick/帧）、4 按下、5 禁用；
  4 帧组（Exit）0 普通、1 焦点、2 按下、3 禁用；PLAY 在当前难度谱面缺失时禁用；
- `cursor` 为 64×32（2 帧 32×32）：菜单恒画 frame0（白色音符），不做时间交替
  （D-2026-12-20-11）；
- `select.frame` 是带透明中心的边框，**先画歌曲画，再画边框覆盖**；
- `screens.cursor` 用名为 `cursor` 的 sprite（可选），2 帧音符指针；
- Title/SongSelect 按钮文字烘焙在贴图里（`Title*.png` 3 帧 47px 白/蓝/绿；
  `SSelBtnBack/Next/Play` 6 帧，`SSelBtnExit` 4 帧），没有运行时文字层；
  `srplayer` 选中帧 1、未选中帧 0×110；`kTitleLabels` 仅作为缺 sprite 时文本回退；
  本地原版包截图 `final_title/orig_title_pack`、`final_sr03/orig_sr03_pack`
  逐像素 0 差异（D-2026-12-20-05）；
- 每首歌的 `songtitle/songdata/songname/songbg` 来自已解包歌曲包（`bg/` +
  `song.json.menu_art`）；运行时不再读取 `Song.pak` 或 `--game`；缺省时用文字回退。
  `--language zh`（原版 schinese）优先 `_cn` 资源，再 `zh/cn/en/ja`
  （`D-2026-12-20-14/21`）；菜单无额外 H/N/E 调试文字；
- 菜单输入/回退文字不依赖 ImGui（D-2026-12-21-01/02）：菜单直接处理 SDL
  事件，缺 sprite/曲目图文字与状态行经 `render::TextRenderer` 绘制；Windows
  用 GDI，非 Windows 用 stb_truetype（`SR_FONT`/`--font`、Noto/WenQuanYi/
  DejaVu/PingFang 候选）栅格化到 RGBA 纹理再经 Canvas 绘制；`--no-imgui` 下
  不初始化 ImGui 且菜单完整可用。
- 菜单交互（D-2026-12-20-19）：Title 菜单项单击即触发（按下帧仍为 frame2），
  不再需要双击；Song Select 的 `EXIT` 返回 Title 而非退出程序；菜单有 `cursor`
  sprite 时隐藏系统鼠标指针（`ImGuiConfigFlags_NoMouseCursorChange`），Reader
  恢复系统指针，返回菜单再次隐藏。
- 菜单 GL 后端/单窗口复用：已实现（D-2026-12-20-18）。`srplayer --renderer sdl|gl`
  在菜单与 Reader 共用同一个 SDL 窗口、同一后端和同一 ImGui 上下文；菜单绘制
  迁移到 `Canvas + TextureCache`，双后端菜单截屏原版对照 ≤2、SDL/GL 同帧 ≤1，
  窗口只在应用启动/退出时各创建/销毁一次。
- `default` 与 `original` 使用同一组坐标，只是纹理不同，换 `--ui` 即切换。

## Option / ConfigMenu（`screens.option`，可选）

`ui.json` 可声明：

```jsonc
"screens": {
  "option": {
    "background": "cfg_back",
    "parts": "cfg_parts",
    "mesbox": "cfg_mesbox"
  }
}
```

- `background`：1280×720 `CfgBack` 风格纸面（原版标签/滑轨烘焙其中）；
- `mesbox`：139×30 `CfgMesBox` 风格透明度预览图（按
  `(100 - window_transparency)/100` 叠加到 `(362,443,139,30)`，D-2026-12-20-16）；
- `parts`：576×340 `CfgParts` 风格 atlas，布局固定：
  - 按钮 96×40 单元（8 行 × 6 列；行 0..3 = 蓝/蓝hover/橙selected/灰，
    列 0..5 = Full/Window/Normal/Simple/ON/OFF；行 4..7 同状态，列 0..4 =
    Easy/Hard/Hi-Quality/Reset/Back）；
  - 数字 0..9：13×15，`x=480, y=160+18*d`；
  - 滑块 knob：16×24，`x=497, y=160+24*k`（k=0..3）；
  - 左右箭头：14×15，`x=517/533, y=160+16*k`；
- 控件坐标、状态与交互由 `src/app/option_state.*` 提供；`select_main.cpp`
  读取两个 sprite 渲染，并叠加动态透明度预览块 `(362,443,139,30)`；
- 原版 `cfg_back/cfg_parts` 由 `srimport --ui` 从 `Game.pak`/`Game_Cn.pak`
  导入；`default` 由 `tools/generate_default_ui.py` 生成同 atlas 布局的自有
  素材；两者截图均可通过 `srplayer --option-shot <bmp>` 输出；
- 缺少 `screens.option`/sprite 的旧 UI pack 仍可用（降级为提示文案，不阻塞
  菜单/Reader）。

## 原版 UI 导入

```powershell
srimport --ui --game <GAME_DIR> --out <UI_DIR>
```

- 从 `Game.pak` / `Game_Cn.pak` 提取纹理；
- 生成 `ui.json`（含 `screens`：`TitleBack/Title*/SSelBG/SSelFrame/SSelBtn*/Cursor`）；
- 原版 UI pack 只保存在本地，不提交；
- `continue_count` / `continue_info` 分别来自 `SongCount.png` / `SongCountYN.png`；`continue_count` 是 1×12 的 800×227 帧；
- `fade_swirl` / `fade_windmill` 分别来自 `FadeMask07_Swirl.bmp` / `FadeMask14_Windmill.bmp`（1280×720 8-bit 灰度 BMP，可选 sprite）；
- `now_loading` 来自 `Wait.BMP`（原版 240×352，运行时消费顶部 240×72 加载卡，可选 sprite）；本地 `original` 包导入后共 39 张纹理；
- `frame_bottom` 原版可能没有独立纹理，导入后允许缺失并给出 warning，等待视觉对比阶段确认。

## Free Play 全屏遮罩 / 加载卡 sprite（可选）

`ui.json.sprites` 可带 `fade_swirl`（入口 style `0x14` / 返回 Song Select
style `0x1B`）、`fade_windmill`（Windmill style `0x1B`）与 `now_loading`
（加载中右下角 `Now Loading` 卡片），均为可选：

- `fade_swirl` / `fade_windmill`：1280×720 亮度遮罩（PNG/BMP 均可，运行时经
  SDL_image 转 8-bit 灰度/亮度）：
  - `fade_swirl`：中心亮、向外变暗的旋涡场（原版范围 54..255）；
  - `fade_windmill`：围绕 `(640,360)` 的八叶径向锯齿，水平中线全亮
    （原版范围 0..255）；
  - 遮罩进度 `p=0..31` 时 `threshold=p*8`，`mask > 255 - threshold` 处显示
    新画面，`p>=32` 全显示新画面（原版 style 算法见 `specs/20` §12）；
- `now_loading`：原版 `Wait.BMP` 是 240×352 的 24-bit RGB 图，顶部 240×72
  为完整加载卡（黑底、白色 `Now Loading`、右侧吉祥物、下划线），其余行是
  备用条带；运行时只取左上 `(0,0,240,72)` 作为加载目标卡，绘制在逻辑坐标
  `(1024,632)`，其余画布为黑色。`default` 为自有 240×72 PNG 重绘；
  `original` 通过 `srimport --ui` 复制完整 `Wait.BMP` 为 `now_loading.BMP`；
- `default` 包的遮罩/加载卡由 `tools/generate_default_ui.py` 生成，不包含
  原版位图字节；`original` 包由 `srimport --ui` 导入本地原版资源，不入库；
- 三者均为可选：旧包缺失时跳过相应过场/加载卡过渡；存在时 `srvalidate`
  校验遮罩必须 1280×720、`now_loading` 必须宽 240 且高至少 72。
  `ui_pack_verify.py` 语义检查覆盖这三个 sprite。

## default UI

```powershell
python tools/generate_default_ui.py
srvalidate --ui assets/ui/default
```

- 项目自有素材，可提交；
- 保持与 `ui.json` 契约完全一致；
- 只替换纹理/颜色，不改变布局和判定行为；
- 遮罩纹理 `fade_swirl.png` / `fade_windmill.png` 为项目自有公式生成的
  1280×720 8-bit 灰度 PNG，语义等价于原版 Swirl/Windmill 揭示方向与亮度范围
  （54..255 / 0..255，中线全亮）；
- 加载卡 `now_loading.png` 为项目自有 240×72 PNG 重绘（黑底白字 + 自绘音符
  吉祥物 + 下划线），不嵌入原版 `Wait.BMP` 像素；
- 菜单确定性基线：`python tools/analysis/default_menu_verify.py`
  （Title neutral/hover/down、Song Select initial、Option fresh；SDL 与 GL 两后端
  各自同配置两次渲染字节一致，SHA-256 按后端存于
  `tools/analysis/default_menu_baseline.json`；两后端同帧像素差 ≤1；
  更新用 `--update-baseline`，由 `fixture_verify.py --pixel` 自动执行）。

## 校验

`srvalidate --ui <UI_DIR>` 检查：

- format / canvas；
- 必需 sprite 是否存在；
- sprite 图片尺寸与 cell/grid 是否匹配；
- 可选遮罩 sprite `fade_swirl` / `fade_windmill` 存在时必须为 1280×720；
- 可选加载卡 `now_loading` 存在时必须宽 240、高至少 72（原版 240×352 或默认
  240×72 均可）；
- note/score/gauge/curtain 的固定尺寸；
- 分数数字 9 位、大圆 5 个、小圆 10 个；
- layout 是否越界；
- `screens` 引用的 sprite 是否存在（缺失为 warning）；
- 可选 sprite 缺失 warning。

## 当前实现

`srplayer`（统一菜单+Reader 可执行文件）会扫描 `assets/ui/`、`build/ui/`、`local/ui/` 下的 `ui.json`，Reader 面板
提供运行时 UI pack 切换；切换会重新加载 pack 并清空纹理缓存。

## 精确对比

- 原版 1280×720、相同 FPSMode；
- 录制/截图对比静态布局、音符、判定灯、分数、气槽、背景、歌词；
- 纹理逐字节一致；
- 静态坐标 ≤1px；
- 动画帧序一致；
- 文本字体/字号/颜色一致，平台字形差异需记录；
- 状态：Reader 20 个原版捕获由 `fixture_pixel_verify.py --original` 覆盖，
  Title/SongSelect/Option 原版截屏由 `menu_pixel_verify.py` 覆盖；default UI
  菜单确定性基线由 `default_menu_verify.py` 覆盖（D-2026-12-20-14/16/17）。
