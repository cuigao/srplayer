# 资源清单

## 可玩槽位

| 槽位 | Song.pak | Key.pak | song.ogg | 唯一谱面 | 备注 |
|---|---|---|---|---|---|
| SR01 | 有 | 有 | 有 | 是 | 开场曲 |
| SR02 | 有 | 有 | 有 | 是 | ending |
| SR03 | 有 | 有 | 有 | 是 | 另有 Event*.pak |
| SR04 | 有 | 有 | 有 | 是 | |
| SR05 | 有 | 有 | 有 | 是 | 另有 Event*.pak |
| SR06 | 有 | 有 | 有 | 是 | |
| SR07 | 有 | 有 | 有 | 是 | 另有 Event*.pak |
| SR08 | 有 | 有 | 有 | 是 | |
| SR09 | 有 | 有 | 有 | 是 | 另有 Event*.pak |
| SR10 | 有 | 有 | 有 | 是 | 另有 Event.pak |
| SR12 | 有 | 有 | 有 | 否 | 与 SR02 的 song.txt 完全相同 |

合计：11 个可玩槽位，10 份唯一谱面。

### 样本与标题

| 槽位 | 样本数 | 缺失样本 | EN 标题 |
|---|---:|---:|---|
| SR01 | 124 | 0 | Beyond the Sky |
| SR02 | 74 | 0 | Even if Tears Run Down Your Cheeks |
| SR03 | 86 | 0 | Secret |
| SR04 | 82 | 0 | Always Smiling |
| SR05 | 113 | 0 | Musique of Rain |
| SR06 | 223 | 1 | Melody |
| SR07 | 131 | 0 | Lycéenne |
| SR08 | 134 | 0 | Hello! |
| SR09 | 98 | 0 | fay |
| SR10 | 125 | 0 | I'm always close to you |
| SR12 | 74 | 0 | Beyond the Sky -Phorni ver. |

> SR06 有一条异常谱面行：
> `11717993,132.857072,CZH,觉得我很无情吧,`
> 它缺少 `@CN` 前缀，样本 `CZH` 不存在，key 也不是 ASCII 键。
> 原版解析后应得到一个 sample=-1、lane=-1 的无效 Note；复刻时按“无效事件/跳过”处理，不应当作可弹音符。

## 纯事件目录

| 目录 | 内容 |
|---|---|
| SR13 | Event.pak, Key.pak, song.ogg |
| SR14 | Event.pak, Key.pak, song.ogg |
| SR15 | Event.pak, Event2.pak, Key.pak, song.ogg |
| SR16 | Event.pak, Key.pak, song.ogg |
| SR17 | Event.pak, Event2.pak, Key.pak, song.ogg |
| SR18 | Event.pak, Event2.pak, Key.pak, song.ogg |

无 `Song.pak` / `song.txt`，不是音游谱面。

## 每曲 Song.pak 内容

```text
song.txt          谱面
Song.ID           元数据（多语言标题/歌手/版权）
Anime_xx.txt      背景 BGPIC 时间轴
01.png..30.png    背景帧
songbg_xx.png     基础背景
songtitle_xx.png  曲目标题
songdata_xx.png   曲目信息图
songname_xx.png   曲名图
curtain_xx.png    本地化幕布
```

`xx` 为语言代码：`ja`、`en`、`zh`、`cn`。

## 音游 UI（Game.pak / Game_Cn.pak）

| 文件 | 尺寸 | 用途 |
|---|---|---|
| `SongSheet.png` | 1013×270 | 五线谱 |
| `SongNote.png` | 205×198 | 5×2 音符单元 |
| `SongHitLamp.bmp` | 39×45 | 判定灯 |
| `SongScoreFrame.png` | 267×270 | 分数/气槽面板 |
| `SongScore.png` | 18×290 | 10 个数字 |
| `SongPopLarge.png` | 34×266 | 7 帧大圆 |
| `SongPopSmall.png` | 15×34 | 2 帧小圆 |
| `SongFrameTop.png` | 1185×59 | 上边框 |
| `SongFrameLeft.png` | 46×459 | 左边框 |
| `SongFrameRight.png` | 49×459 | 右边框 |
| `SongGclef.png` | 84×232 | 谱号 |
| `SongCurtain.png` | 1280×72 | 3 帧幕布 |
| `SongCapAuto.png` | 256×144 | AUTO 提示 |
| `SongCapDemo.png` | 256×144 | DEMO 提示 |
| `SongAlphabet.png` | 410×105 | 键位字母（Game_Cn.pak） |

## 音频

```text
song.ogg: 44.1kHz stereo
Key.pak:  OGG 样本，按谱面 sample 字段命名
```

## 注意

- 本清单不包含剧情 CG/背景 pak。
- 原始资源版权归 Kogado Studio 所有；复刻程序运行时读取用户本地资源，不分发。
