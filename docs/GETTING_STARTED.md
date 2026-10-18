# Getting Started

## 只使用标准化歌曲包

复刻程序运行时只依赖标准化歌曲包：

```text
<SONG_DIR>/
  song.json
  chart/*.csv
  audio/
  samples/
  bg/
```

仓库自带 `data/songs/demo/`，不需要原版游戏即可运行。

## 可选：导入原版曲目

如果你合法拥有原版游戏，可以用 `srimport` 把原版资源转换成本项目的标准化格式：

```powershell
srimport --game <GAME_DIR> --song SR01 --out <OUT_DIR>/SR01
```

建议：

- `<GAME_DIR>`、`<OUT_DIR>` 由使用者自行提供，不写进仓库；
- 导入结果通常包含版权音频/图片，**不要提交到仓库**；
- 把导入目录放在仓库外，或加入本地的 `.gitignore`；
- 没有原版游戏也可以使用 demo 和 `templates/song/` 创作新曲。

## 可选：导入原版 UI

```powershell
srimport --game <GAME_DIR> --ui --out <UI_PACK_DIR>
```

- 不导入时使用项目自带的默认 UI：判定行为一致，视觉为通用样式。
- 导入原版 UI 后可获得更接近原版的画面；导入结果仅保存在本地。
- UI pack 是全局的，不需要为每首歌复制一份。

## 创作新曲

1. 复制 `templates/song/` 到 `data/songs/<你的曲目>/`。
2. 放入 `audio/song.ogg`（或 wav）和 `samples/`。
3. 编辑 `song.json` 与 `chart/hard.csv`。
4. 运行：

```powershell
srvalidate <SONG_DIR>
srplay --song <SONG_DIR>
```

## 时间格式

- 规范时间是整数 `tick`，88,200 ticks/秒。
- `time` 字段是秒，方便人阅读；校验时会检查它与 `tick` 一致。
- 同一 `tick` 多行表示和弦。

## 资产与版权

- 仓库只提交代码、文档、schema、模板和自带的 demo。
- 原版游戏、导入的音频/图片、UI pack 都不要提交。
- 新曲若使用第三方素材，请确认授权。
