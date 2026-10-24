---
status: verified
confidence: high
evidence: [D-2026-10-18-02]
---

# 01 引擎与资源格式

## 可执行文件

```text
<GAME_DIR>/SR.exe
版本 1.0.0.3
PE32 / i386
SHA-256 AF6884E8790D52F9830B5F28D690F579C785ECB26DE969BC4B72BD015F92B01B
```

引擎特征：

- Borland C++Builder / VCL 风格；
- Direct3D9、DirectInput8、DirectSound、GDI+；
- 静态链接 Ogg 解码器；
- 自定义 `Ks` 事件/回调框架；
- 音游类 `TMusicUnit`。

## HyPack

文件头：

```text
0x00  char[6] "HyPack"
0x06  u16     version (0x0300)
0x08  u32     index_offset
0x0C  u32     entry_count
0x10  data
```

索引项固定 48 字节：

```text
0x00 char[0x15] name
0x15 char[3]    ext
0x18 u32        offset（相对 0x10）
0x1C u32        unpacked_size
0x20 u32        size
0x24 u8         compression
0x25 u8         has_checksum
0x26 u16        checksum
0x28 i64        filetime
```

压缩类型：

```text
0 = store
1 = Mariel
2 = Cocotte
3 = XOR 0xFF
```

## Cocotte

块结构：

```text
u16 src_block_size
u16 dest_block_size
src_block_size - 4 bytes payload
```

解码：

1. range decoder（QSModel 257, lg_totf=12, rescale=2000, init freq 表）；
2. MTF；
3. BWT（前 2 字节为 top）。

`comp == dest+2` 时是 store 块。

GARbro 参考实现（外部工具）。

## 脚本

- `.kgo`，头部 `SR10`，含 `Func_xxx` 符号。
- Steam 版使用 `0x40` 字节固定头，详见 `specs/10-kgo-container.md`。
- `srkgo` 已能解析头部、场景、函数、特殊字符串、消息表和 `Scene.tbl`。
- 指令编码与验证方法见 `specs/11-kgo-mnemonics.md`；`JMPPLUS` 没有内联操作数。
- 脚本命令表包含 `MusicGame`、`MusicGameEnable`、`SongPlay`、`SongPlayF`、`SongStop` 等。
- 剧情/菜单脚本暂不需要完整反编译；音游规则可直接从 `TMusicUnit` 静态分析（见 `adr/0006-kgo-parser-scope.md`）。

## 资源分布

| 包/目录 | 内容 |
|---|---|
| `Game.pak` | 通用 UI：分数面板、音符、五线谱、背景、按钮 |
| `Game_Cn.pak` | 中文版补充 UI，如 `SongAlphabet.png` |
| `EvBG.pak` / `EvCG.pak` | 剧情背景/CG，与音游无关 |
| `EvSE.pak` | 剧情 SE |
| `<GAME_DIR>/Song/SRxx/Key.pak` | 该曲按键样本 OGG |
| `<GAME_DIR>/Song/SRxx/Song.pak` | 谱面、元数据、背景帧、标题、本地化图片 |
| `<GAME_DIR>/Song/SRxx/song.ogg` | 44.1kHz 立体声歌曲/伴奏 |

## 音游 UI 资源

```text
SongSheet.png       1013×270  五线谱
SongNote.png        205×198   5×2 音符单元，41×99
SongHitLamp.bmp     39×45     判定灯
SongScoreFrame.png  267×270   分数/气槽面板
SongScore.png       18×290    10 个数字，18×29
SongPopLarge.png    34×266    7 帧，34×38
SongPopSmall.png    15×34     2 帧，15×17
SongFrameTop.png    1185×59
SongFrameLeft.png   46×459
SongFrameRight.png  49×459
SongGclef.png       84×232
SongCurtain.png     1280×72   3 帧，1280×24
SongCapAuto.png     256×144
SongCapDemo.png     256×144
```

## 运行时加载路径

从字符串与 DFM 可见：

```text
Song\
  SRxx\
    Song.pak  -> song.txt / Song.ID / Anime_xx.txt / *.png
    Key.pak   -> *.ogg
    song.ogg
```

`Song.ID` 含多语言标题/歌手/版权信息；`Anime_xx.txt` 含 `BGPIC` 背景时间轴，
以及 `BGANIM` 背景帧动画和 `ECHAR00` 角色/口型指令。`srimport` 现在会导出：

- `BGANIM` 帧组和开始时间；
- `ECHAR00` 口型帧组（`Kuchi*.txt` / `Kuchi*.bmp`）；
- `POS00` 人物位置；
- `CHAR00` 口型状态时间轴。

## 未决

- Ogg 解码器输出格式与声道处理。
- `.kgo` VM 是否需要用于流程复刻。
- `Game.pak` 与 `Game_Cn.pak` 的加载优先级。
