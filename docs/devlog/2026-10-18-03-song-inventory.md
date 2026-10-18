# D-2026-10-18-03 曲目清单与唯一谱面修正

- 状态：完成
- 关联阶段：Phase 0
- 关联规格：`specs/02-chart-format.md`
- 关联速查：`reference/asset-manifest.md`

## 目标

确认 `<GAME_DIR>/Song/` 下 17 个目录中哪些是可玩音游曲目。

## 操作与观察

列出每个目录的文件：

```text
SR01  Key.pak, song.ogg, Song.pak
SR02  Key.pak, song.ogg, Song.pak
SR03  Event*.pak, Key.pak, song.ogg, Song.pak
...
SR10  Event.pak, Key.pak, song.ogg, Song.pak
SR12  Key.pak, song.ogg, Song.pak
SR13  Event.pak, Key.pak, song.ogg
...
SR18  Event.pak, Event2.pak, Key.pak, song.ogg
```

解包并比较 `song.txt`：

```text
SR02 song.txt 11774 bytes MD5 02b5e12af1078f8a9b56b67843a647b5
SR12 song.txt 11774 bytes MD5 02b5e12af1078f8a9b56b67843a647b5
```

`Song.ID` 不同。

## 结果

- 17 个目录 = 11 个含 `Song.pak` 的可玩槽位 + 6 个纯事件目录。
- 可玩槽位：SR01–SR10（10 个）+ SR12（1 个）。
- SR11 不存在。
- SR13–SR18 只有 `Event.pak`，没有 `song.txt` 谱面。
- SR02 与 SR12 的 `song.txt` 完全相同，因此唯一谱面为 10 份。
- 部分可玩目录还带 `Event*.pak`，属于剧情事件，不影响可玩性。

## 证据

- `<GAME_DIR>/Song/` 目录列表。
- 解包后的 `song.txt` / `Song.ID` 长度与 MD5。

## 结论

之前“SR01–SR12 共 12 首”的表述不准确。正确说法：

```text
11 个可玩槽位
10 份唯一谱面
6 个纯事件目录
```

## 影响

- 曲目选择界面按 11 个槽位显示。
- 统计/最高分按槽位保存；SR02 与 SR12 可共享谱面但保留各自元数据。
- 训练器的曲目清单以 `Song.pak` 为准。

## 未决

- SR12 在剧情中的解锁条件与 SR02 的差异。
- 是否存在隐藏曲目或未使用的 `Song.pak`。

## 下一步

- 解析 `song.txt` 格式与时间基。
