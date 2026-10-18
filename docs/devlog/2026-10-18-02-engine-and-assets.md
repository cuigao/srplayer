# D-2026-10-18-02 引擎、资源格式与音游类定位

- 状态：完成
- 关联阶段：Phase 0
- 关联规格：`specs/01-engine-and-resources.md`、`specs/05-rendering-and-layout.md`

## 目标

确认 `SR.exe` 的引擎、资源包格式、脚本格式，以及音游部分的实现位置。

## 操作与观察

### 可执行文件

```text
文件：<GAME_DIR>/SR.exe
版本：1.0.0.3
大小：3,196,928 bytes
SHA-256：AF6884E8790D52F9830B5F28D690F579C785ECB26DE969BC4B72BD015F92B01B
架构：PE32 / i386
```

导入表关键项：

```text
d3d9.dll          Direct3DCreate9 / Direct3DCreate9Ex
DINPUT8.dll       DirectInput8Create
DSOUND.dll        DirectSound
WINMM.dll         timeGetTime / timeSetEvent / timeBeginPeriod
gdiplus.dll       GDI+
```

字符串与 RTTI 显示为 Borland C++Builder / VCL 风格，含 `TMusicUnit`、`THyRGBPanel`、`Ks*` 等类。

### 资源包

文件头：

```text
"HyPack" + version(0x0300)
u32 index_offset
u32 entry_count
data 从 0x10 开始
```

索引项 48 字节：

```text
name[0x15], ext[3], offset(u32, 相对 0x10), unpacked_size(u32),
size(u32), compression(u8), has_checksum(u8), checksum(u16), filetime(i64)
```

`compression`：

```text
0 = store
1 = Mariel
2 = Cocotte
3 = XOR 0xFF
```

GARbro 的 `Hypatia/ArcKogado.cs` 与 `KogadoCocotte.cs` 提供了格式定义和 Cocotte 解码实现。已用本地代理拉取并移植为 Python 原型。

### Cocotte

流程：

```text
block header (u16 src_size, u16 dest_size)
  -> range decode (QSModel 257, 12, 2000)
  -> MTF decode
  -> BWT decode
  -> 原始数据
```

Python 原型成功解出：

- `<GAME_DIR>/Song/SR01/Song.pak:song.txt`（10889 bytes，UTF-8 BOM）
- `<GAME_DIR>/Song/SR01/Song.pak:Song.ID`
- `<GAME_DIR>/Song/SR01/Song.pak:Anime_en.txt`
- `Script_Cn.pak` 中的 `.kgo` 脚本

### 引擎结构

- 脚本：`.kgo`，头部含 `SR10`、`Func_xxx` 符号；当前未做完整 VM 反编译。
- 音游类：`TMusicUnit`，DFM 资源 `MUSICUNIT` 保存在 exe 的 `.rsrc` 中。
- 音游命令：脚本命令表包含 `MusicGame`、`MusicGameEnable`、`SongPlay`、`SongPlayF`、`SongStop` 等。
- 音频：`song.ogg` 为 44.1kHz 立体声；`Key.pak` 为按键样本 OGG；Ogg 解码器静态链接。

## 结果

- HyPack/Cocotte 可完全离线解码，不依赖 GUI。
- 音游数据和 UI 都能从 `Song.pak` / `Game.pak` / `Game_Cn.pak` 取得。
- `TMusicUnit` 是音游主体；DFM 提供全部控件坐标。

## 证据

- `<GAME_DIR>/SR.exe` 字符串与导入表。
- GARbro 源码（外部参考）。
- Python 原型输出（临时目录，未纳入版本库）。

## 结论

- 资源格式已打通。
- 后续 C++ 实现可以直接移植 HyPack/Cocotte。
- 不需要修改原版 exe；复刻程序运行时读取原版资源即可。

## 未决

- `.kgo` 脚本 VM 是否需要完整反编译（目前音游规则可直接从 exe 静态分析获得）。
- Ogg 解码器的具体实现与输出格式（单/双声道、位深）。

## 下一步

- 统计曲目与资源清单。
- 解析 `song.txt` 并确认时间基。
