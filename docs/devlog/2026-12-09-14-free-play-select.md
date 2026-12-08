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

## 未实现

- 原版 Title / Song Select 贴图与布局；
- 解锁/进度、哪些曲目可用；
- Free Play 规则（无限重试/计分/气槽失败）；
- 原版结果/Continue（`SongCount.png` / `SongCountYN.png`）；
- 本地最高分/Rank。
