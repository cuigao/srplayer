# UI pack 资产矩阵

- 关联：`specs/09-ui-pack-format.md`、`specs/15-neutral-layout.md`、`reference/addresses.md`
- `default` 入库，项目自有；`original` 仅本地导入，`.gitignore` 排除
- 切换：`srreader --ui assets/ui/default` / `--ui assets/ui/original`

## 1. 精灵

| 逻辑名 | default | original | 来源 |
|---|---|---|---|
| `sheet` | 有 | 有 | SongSheet.png |
| `note` | 有 | 有 | SongNote.png |
| `hit_lamp` | 有 | 有 | SongHitLamp.bmp |
| `score_frame` | 有 | 有 | SongScoreFrame.png |
| `score_digits` | 有 | 有 | SongScore.png |
| `gauge_big` | 有 | 有 | SongPopLarge.png |
| `gauge_small` | 有 | 有 | SongPopSmall.png |
| `frame_top/left/right` | 有 | 有 | SongFrame*.png |
| `frame_bottom` | 有 | **无原图** | 原版为 panel；可回退自绘 |
| `clef` | 有 | 有 | SongGclef.png |
| `curtain` | 有 | 有 | SongCurtain.png |
| `caption_auto/demo` | 有 | 有 | SongCapAuto/Demo.png |
| `alphabet` | 有 | 有 | SongAlphabet.png |
| `continue_count` | 有 | **旧包缺** | SongCount.png 800×227×12 |
| `continue_info` | 有 | **旧包缺** | SongCountYN.png 816×426 |
| title/select 资产 | 有 | 有 | Title*/SSel* |

## 2. 当前行为

- `srimport --ui` 已补：
  - `continue_count ← SongCount.png`，`cell 800×227`，`grid 1×12`；
  - `continue_info ← SongCountYN.png`。
- 旧的本机 `assets/ui/original` 若是在补丁前导入，需要重新运行：

```powershell
srimport --ui --game <GAME_DIR> --out assets/ui/original
```

- `frame_bottom` 没有原版贴图；缺失时 `drawFrames` 用深色矩形回退。
- `continue_count` / `continue_info` 缺失时，`srreader` 用 ImGui 文本回退：
  - CONTINUE
  - 9..0
  - GAME OVER
  - (Y/N)

## 3. 不属于 UI pack 的视觉资产

以下由歌曲包/原版资源提供，没有自绘第二套：

- 歌曲 BGA / `SongBG*` / `Anime_xx.txt` cue
- 角色图、口型帧
- 歌词 CSV 与字体
- `curtain_<lang>.png` 歌曲专属标题图
- 水波/Halo/雪/雨素材

## 4. 校验

```powershell
srvalidate --ui assets/ui/default
srvalidate --ui assets/ui/original
```

- `default`：`errors=0 warnings=0`
- `original`：若未重新导入，会提示
  - `optional sprite 'frame_bottom' is missing`
  - `optional sprite 'continue_count' is missing`
  - `optional sprite 'continue_info' is missing`

这些是 warning，不阻塞运行。
