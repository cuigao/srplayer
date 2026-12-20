# D-2026-12-20-11 C8 菜单按钮状态帧、AnimeWait 与 Cursor 帧时序

- 状态：完成（Title / Song Select 按钮状态机与光标帧对齐原版实测）
- 关联阶段：Phase 3/4（C8 菜单/UI）
- 关联规格：`specs/09-ui-pack-format.md`、`specs/18-clock-loops.md`、`roadmap.md`
- 关联记录：`D-2026-12-20-05`（菜单文字/贴图；本条修正其 unselected_mod=110 推断）
- 结论标记：`[实测]` 原版窗口客户区截屏 + atlas 像素分类；`[静态]` DFM 属性

## 1. 原版截屏证据

启动原版 `SR.exe` 后按 Enter 跳过期前影片，再捕获 Title / Song Select：

| 状态 | 文件（本地） | 观察 |
|---|---|---|
| Title 无高亮 | `out/p1_title_neutral.png` | 全部菜单项 frame0 全亮；无默认选中项 |
| Title 悬停 Option | `out/p1_title_hover_option.png` | Option = `TitleOption.png` frame1（蓝光） |
| Title 按下 Option | `out/p1_title_down_option.png` | Option = frame2（绿光） |
| Song Select 初始 | `out/p1_select_initial.png` | BEFORE/NEXT/PLAY/EXIT 均为 frame0 |
| 悬停 BEFORE | `out/p1_select_back_hover.png` | `SSelBtnBack.png` frame3（扫光循环帧） |
| 按下 BEFORE | `out/p1_select_back_down.png` | frame4（按下位移图） |

逐像素分类：

```text
TitleStart/Load/Option frame0 vs neutral:
  mean diff 0.16..0.20, max 6（全亮 255）
  ×110 颜色调制对比 mean diff ≈144.8（旧 unselected_mod=110 错误）
Title pressed Option vs frame2: mean diff 9.0（光标遮挡文字）
SSelBtnBack hover vs frame3: 3.8；down vs frame4: 3.9
```

## 2. DFM 属性与帧布局

| 按钮 | NumBlock | PatFocus | PatDown | PatDisable | AnimeWait |
|---|---:|---:|---:|---:|---:|
| `TitleStart..Quit` | 3 | 1 | 1 | — | 8 |
| `SSelBtnBack/Next/Play` | 6 | 3 | 1 | 1 | 4 |
| `SSelBtnExit` | 4 | 1 | 1 | 1 | 4 |

对应帧（已由截屏/贴图验证）：

```text
frame 0                         normal
frame 1 .. focusFrames          focus/hover：1 帧静态或 >1 帧扫光循环
frame 1 + focusFrames           down/pressed
frame NumBlock - 1              disabled（grey）
```

- Title：0 普通 / 1 悬停蓝光 / 2 按下绿光；
- Song Select 6 帧组：0 普通 / 1..3 扫光循环（每 `AnimeWait=4` 个 30Hz
  tick 换 1 帧，周期 12 tick=0.4s）/ 4 按下 / 5 禁用；
- Exit 4 帧组：0 普通 / 1 蓝色焦点 / 2 按下 / 3 禁用。

## 3. Cursor 帧

`Cursor.png` 为 64×32（两帧 32×32）：frame0 白色音符，frame1 彩色三连音。
对全部原版菜单截屏，光标位置与帧做不透明像素精确比较：

```text
frame 0 = 265/265 匹配，frame 1 = 3/265 匹配
```

即菜单期间光标恒为 frame0，不存在按时间 0/1 交替。克隆此前用
`SDL_GetTicks()/250 % 2` 交替显示 frame1 是错误的；已改为 static frame0。

## 4. 实现

- 新增 `src/app/menu_button_state.h`：
  - `menuButtonFrame(frameCount, spec, hovered, pressed, disabled, uiTick30)`；
  - `menuUiTick30(ms)`；三组常量 spec：Title / Song 6帧 / Song Exit 4帧；
  - focusFrames>1 时 `1 + (tick / animeWaitTicks) % focusFrames` 循环。
- `src/app/select_main.cpp`：
  - Title 默认 `titleIndex=-1`（无高亮）；鼠标悬停用 frame1；鼠标按下用
    frame2；键盘 Up/Down 建立焦点并用 frame1；鼠标离开恢复无高亮；
  - Song Select 按按钮 h=46/50/26 的帧数自动区分 6 帧组与 4 帧组，悬停循环、
    按下/禁用帧；当前难度谱面不存在时 PLAY 显示禁用帧且 launch 仍拒绝；
  - 菜单光标固定 frame0；
  - 未选中标题项颜色调制改为 255（`ScreenLayout` / `screens.title.unselected_mod`
    默认 255）。
- `ui_pack.cpp` / `ui_import.cpp` / `generate_default_ui.py`：
  `unselected_mod` 默认/导入/生成值由 110 改为 255；`ui_pack_test` 增加断言。
- 新 devlog 记录本条；旧 `D-2026-12-20-05` 的 `unselected_mod=110` 推断由本条
  supersede（不重写旧记录）。

## 5. 验证

```text
srconfig_test.exe（新增 menu button frame 矩阵单测）
  普通/悬停/按下/禁用；Title、Song 6 帧、Exit 4 帧；AnimeWait 循环；
  tick 30Hz 换算
srui_test.exe
  ui_pack_test: ok（unselected_mod==255）
player_selftest.py
  player_selftest: ok
fixture_verify.py --pixel
  overall: OK
```

证据文件：`docs/evidence/logs/2026-12-20-menu-button-frames.txt`。
