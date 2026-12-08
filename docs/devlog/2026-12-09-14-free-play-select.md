# D-2026-12-09-14 Free Play 最小流程：Title + Song Select

- 状态：完成（最小流程）
- 关联：`roadmap.md` Phase 4、`src/app/select_main.cpp`
- 结论标记：`[实测]` 为本地运行/截图

## 做了什么

新增 `srselect` 可执行文件，最小 Free Play 流程：

```text
Title（8 项菜单）
  -> Free Play
  -> Song Select（扫描 data/songs，H/N/E 选难度）
  -> 启动 srreader --song <dir> --difficulty <d>
```

### 曲目目录 `[实测]`

新增 `src/app/song_catalog.{h,cpp}`：

- 扫描 `<songs>/<id>/song.json`；
- 只解析 `id` / `title`（按语言回退）/ `artist`（composer→vocal→arranger）/
  `charts`（hard/normal/easy 是否存在）；
- 跳过坏包，按 id 排序。

`srselect --list --songs data/songs` 实测：

```text
DEMO  Demo Practice  H--
SR03  Secret         H--
SR09  fay            H--
```

### 菜单 `[实测]`

`Title` 复刻截图里的 8 项：

```text
Game Start
Data Load
Album
Music
> Free Play
Score
Option
Quit
```

- Up/Down 选择，Enter 确认；
- Free Play → Song Select；Quit → 退出；
- 其余项目显示 “not implemented”。

### Song Select `[实测]`

- Up/Down 选曲；
- H/N/E 或 Left/Right 选难度（只允许该曲存在的谱面）；
- Enter 启动 `srreader`，Esc 返回 Title；
- 启动用 `CreateProcessA`（Windows）/`std::system`（POSIX），参数带引号。

### 自动化入口

```text
srselect --list --songs data/songs     # 打印曲目
srselect --select --songs data/songs   # 直接进 Song Select
srselect --play SR03 --songs data/songs  # 直接启动并退出
```

`--play SR03` 实测会启动 `srreader`，日志：

```text
layout: ui.json
intro: 2.7 s pre-roll
audio: audio/song.ogg (44100 Hz, 155.992 s, 86 samples)
renderer: SDL
```

## 资源边界

- 菜单目前用 ImGui 文本（没有 `TitleFree.png` / `SSel*.png` 的贴图）；
- 原版 Title/SSel 资源仍只在本地 `Game.pak`，**未入库**；
- 后续要把 `Title*` / `SSel*` 导入本地 UI pack 或直接从 `Game.pak` 读，
  再按原版布局画。

## 顺手修的一个 bug

reader 的 Difficulty 下拉框顺序与 `sr::Difficulty` 枚举不一致：

```text
enum: Normal=0, Hard=1, Easy=2
旧 combo: {"Hard","Normal","Easy"}   -> 显示错位
新 combo: {"Normal","Hard","Easy"}   -> 一致
```

## 测试

- `tests/song_catalog_test.cpp`：合成 2 个 `song.json` + 1 个坏包，
  验证标题语言回退、artist 优先、charts、排序；
- 现有 7 个测试仍全过。

## 原版布局（第二轮）

按 `Game.pak` 的原版资源复刻：

- `TitleBack.png` 全屏 key art；
- 菜单用 `Title*.png`（每个 3 帧：白/蓝/绿，帧高 47px）：
  选中画 frame 1（蓝光），未选中画 frame 0 并调暗；
- `SSelBG.png` 已经包含 **FREE PLAY 标题、歌曲边框、program 卡**，
  所以只额外叠：
  - `songtitle_<lang>.png`（528x216，放进边框）；
  - `songdata_<lang>.png`（400x294，透明，叠在 program 卡上）；
  - `SSelBtnBack/Next/Play/Exit.png`（6 帧竖排，取 frame 0）；
- 歌曲贴图从本地 `Game.pak` / `Song/<id>/Song.pak` 读，**不入库**。

实测截图：

```text
out/select_orig_title2.png   Title（原版 key art + 菜单）
out/select_sr03_final.png    Free Play + SR03 卡（秘密 / credits）
```

## 截图精校（第三轮）`[实测]`

用 `PrintWindow` 抓原版客户区（`out/capclient.ps1`，offset 8,31），
再用 `cv2.matchTemplate` 把每个原版贴图在客户端坐标里定位。
最终写进 `Layout` 的像素坐标（1280x720 客户端，左上原点）：

```text
Title 菜单        x=105
  每项 frame 顶部 y = 46, 93, 169, 216, 295, 371, 447, 523
  （frame 47px；选中项画 frame1，文字相对 frame 顶部 0..45）
  未选中 = frame0 + colorMod 110（只压暗 RGB，不改 alpha）

Song Select
  歌曲边框 SSelFrame     (368, 80)   543x229
  歌曲画 songtitle       (379, 89)   528x216  ← 先画，边框后覆盖
  曲目卡 songdata        (439, 334)  400x294
  BEFORE                  (248, 588)  168x46
  NEXT                    (863, 588)  168x46
  PLAY                    (550, 647)  180x50
  EXIT                    (1067, 680) 106x26
```

关键修正：

- `SSelFrame.png` 是 **带透明中心的边框**；`SSelBG.png` 里已经烘焙了一份，
  但歌曲画比边框内框大，必须 **先画画、再画一遍 SSelFrame 覆盖**，
  否则画会盖住金边；
- `SSelBtnExit.png` 实际是 **4 帧 x26**（金/蓝/金/灰），不是 2 帧 x52；
  之前用 52 会一次画出两行 EXIT；
- `SSelBG` 的 program 卡区域是 `(439,332,400,299)`，
  `songdata` 顶对齐约 `y=334`；
- 原版鼠标指针 = `Cursor.png`（64x32，2 帧 32x32 音符动画）；
  `srselect` 已隐藏系统指针并在鼠标处画它。

复核截图：

```text
out/final_title.png   Title（菜单 y 已对齐）
out/final_sr03.png    Free Play + SR03（边框/按钮/卡片对齐）
```

## UI pack 化（第四轮）`[实测]`

把 Title / Song Select 也纳入 `sr-ui/1`，`srselect` 不再硬编码 `Game.pak`：

- `ui.json` 增加可选 `screens`（title/select），坐标与第三轮一致；
- 新 sprite 名：`title_back`、`title_start..title_quit`、
  `ssel_bg`、`ssel_frame`、`ssel_btn_back/next/play/exit`、`cursor`；
- 帧高从 `screens.*.frame_height` 读，帧数由纹理高度决定；
- `srselect --ui <pack>` 默认 `assets/ui/default`，`--ui` 同时转发给 reader；
- `--game` 变为可选：只有给出时才读 `<GAME_DIR>/Song/<id>/Song.pak`
  的 `songtitle/songdata`；否则文字回退。

### 自绘 default（入库）

`tools/generate_default_ui.py` 新增自绘素材，全部为项目自有：

```text
title_back/title_*      自绘背景 + 3 帧菜单文字（白/蓝/绿）
ssel_bg/ssel_frame      自绘舞台 + program 卡 + 透明中心边框
ssel_btn_*              自绘按钮
cursor                  自绘 2 帧音符指针
```

### 原版 original（本地，不入库）

```powershell
srimport --ui --game <GAME_DIR> --out assets/ui/original
```

现在一次导出演奏 + 选曲 chrome，并写入同一份 `screens`。
`assets/ui/original/` 仍在 `.gitignore`。

### 切换方式

```text
srselect --songs data/songs                 # 自绘 default，无需 Game.pak
srselect --songs data/songs --ui assets/ui/original --game "<GAME_DIR>"  # 原版
```

截图：

```text
out/default_title.png      自绘 Title
out/default_sr03.png       自绘 Song Select（文字回退）
out/orig_sr03_pack.png     原版 pack + SR03 卡
```

测试：新增 `srui_test`（解析 `screens` + 校验 default 无 error），
共 9 个测试全过。

## 交互

- Title：Up/Down + Enter；Free Play → Song Select；Quit 退出；
- Song Select：
  - BEFORE/NEXT 或 Left/Right/Up/Down 换曲；
  - **双击歌曲卡或 PLAY** 直接开始；
  - H/N/E 选难度；
  - Esc 回 Title；
- 开始后 `srreader` 走默认 **2.7s 幕布开屏**；
- `srreader --quit-on-end`：曲末直接退出，回到 Song Select；
  **不显示结果/结算**（按需求跳过）；
- 无解锁/进度：`data/songs` 里的可玩曲目全部可选。

## 未实现

- 原版结果/Continue（`SongCount.png` / `SongCountYN.png`）——按需求**跳过**；
- 本地最高分/Rank——按需求**跳过**；
- 解锁/进度——按需求**不做**；
- Title/SSel 的贴图坐标已按原版截图精校（见上），
  但原版有淡入/雨声等运行时效果，未逐一复刻。
