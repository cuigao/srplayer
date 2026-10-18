# Song Template

1. 复制本目录到 `data/songs/<your-id>/`。
2. 放入 `audio/song.ogg`（或 `.wav`）。
3. 放入 `samples/`，样本名对应谱面的 `sample` 字段。
4. 编辑 `chart/hard.csv`。
5. 编辑 `lyrics/en.csv`（可选）。
6. 运行：

```powershell
srvalidate <SONG_DIR>
```

## 时间

- `tick` 是规范时间，88,200 ticks/秒。
- `time` 是秒，必须与 `tick` 一致（允许 ±1 tick）。
- 同一 `tick` 多行 = 和弦。
- `key` 使用原版键位：A S D F G H J K L ; / Q W E R T Y U I O P / Z X C V B N M , . /
- 也可以不写 `key`，直接写 `lane` 0~29。
- `auto` 可选：1 强制自动演奏。

## 声音

- `sample` 为空 = 无样本，但仍有可视/判定音符。
- 缺样本会被 `srvalidate` 报错。
- 支持 `.ogg`、`.wav`、`.flac`、`.mp3`。
