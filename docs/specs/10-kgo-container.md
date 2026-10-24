---
status: verified
confidence: high
evidence: [D-2026-10-25-08]
---

# 10 KGO 脚本容器格式

适用范围：Steam `SR.exe` 1.0.0.3 的 `<GAME_DIR>/Script_Cn.pak`（185 个 `.kgo`）、`Scene.tbl`。

标记说明：`[实测]` 由真实数据统计确认；`[文档]` 来自 TLWiki 技术文档；`[推测]` 只有间接证据。

## 头部

固定头 `0x40` 字节，后面接场景记录区，整体对齐到 16 字节。

| 偏移 | 类型 | 字段 | 状态 |
|---|---|---|---|
| `0x00` | char[4] | `SR10` | [实测] |
| `0x04` | u32 | 文件大小 | [实测] |
| `0x08` | u32 | 脚本号 | [实测] |
| `0x0C` | u32 | 编译时间（Unix 秒） | [实测] |
| `0x10` | u32 | 固定头长度 = `0x40` | [实测] |
| `0x14` | u32 | 场景记录区未对齐长度 | [实测] |
| `0x18` | u32 | 场景数 | [实测] |
| `0x1C` | u32 | 头总长度（16 对齐） | [实测] |
| `0x20` | u32 | 函数数据区长度（16 对齐） | [实测] |
| `0x24` | u32 | 函数数 | [实测] |
| `0x28` | u32 | 特殊字符串区偏移 | [实测] |
| `0x2C` | u32 | 特殊字符串区长度 | [实测] |
| `0x30` | u32 | 特殊字符串条数 | [实测] |
| `0x34` | u32 | 文本段偏移 | [实测] |
| `0x38` | u32 | 文本段长度 | [实测] |
| `0x3C` | u32 | 消息条数 | [实测] |

### 与 TLWiki 文档的差异

| 文档 | 实测 |
|---|---|
| SR 用 `0x34` 固定头 | Steam 版用 `0x40`，即文档的 DP20 布局 |
| `0x0C` 为 `??CRC?` | 编译时间戳（10 个取值全部落在 2017-11 ~ 2018-12） |
| `0x14` 为 `KgoVariableHeaderSize` | 场景记录区未对齐字节数 |
| `0x30` 为消息条数 | 特殊字符串条数；消息条数在 `0x3C` |
| `KgoData` 有 `ZeroFieldIgnored` + `extra=2` | 没有该字段，`codeSize` 直接位于 `0x06` |

## 布局

```text
0x00  fixed header            0x40
0x40  scene records           0x14 bytes, padded to 16
0x1C  function blocks         0x20 bytes, 16-byte aligned each
0x28  special strings         0x2C bytes
0x34  message table           0x38 bytes
```

必须成立：

```text
0x1C == 0x40 + align16(0x14)
0x28 == 0x1C + 0x20
0x34 >= 0x28 + 0x2C
```

## 场景记录

固定 22 字节 + 名字。

```text
0x00 u16 recordSize      == 22 + nameAlloc
0x02 u16 scriptNumber    等于头部脚本号
0x04 u16 0
0x06 u16 nameAlloc       名字槽长度（word 对齐）
0x08 u32 handle          [推测] 编译器分配的全局场景句柄
0x0C u16 0
0x0E u16 sceneId
0x10 u16 sceneGroup      同一脚本内恒定
0x12 u16 sceneIdAlt      0，或等于 sceneId
0x14 u16 sceneExtra      0，或 2200
0x16 char name[nameAlloc]  NUL 结尾，补零到 nameAlloc
```

- 场景记录区总长等于 `0x14`；其后补零到 `0x1C`，补零长度 < 16。
- `handle` 在单个脚本内 +1，跨脚本不连续；文档称其为 `OffsetInData`，实测不符。
- `0x12/0x14` 只在 35 个脚本里非零（成对出现）。

## 函数块

```text
0x00 u32 blockSize       16 字节对齐，含尾部补零
0x04 u16 nameAlloc
0x06 u32 codeSize        字节码长度（未对齐 DWORD），不含尾部补零
0x0A char name[nameAlloc]
     ....  bytecode[codeSize]
     ....  0 填充
```

不变量：

```text
10 + nameAlloc + codeSize + pad == blockSize
pad ∈ [0,14]，偶数，内容全 0
blockSize % 16 == 0
```

多函数脚本在当前语料里只有 `scr0138`、`scr0174`（各 2 个）。场景到函数的映射按名字：场景名去掉尾部 `_N` 后对应 `Func_<base>`（6/6 场景成立，样本有限，详见 `specs/11-kgo-mnemonics.md`）。

## 特殊字符串

```text
u16 blockSize
u16 kind          2 = function id, 3 = scene name
char text[blockSize - 4]   NUL 结尾
```

- 0 基索引，供 `AVGSCENE` / `CALLFUNC` 之类指令引用（待节点 2 验证）。
- 当前语料 315 条：`kind=3` 300 条、`kind=2` 15 条。

## 消息表

```text
u16 blockSize
char text[blockSize - 2]   NUL 结尾，UTF-8
```

- 1 基索引。
- 允许空消息（`blockSize == 3`）。
- 当前语料 50956 条。

## Scene.tbl

```text
0x00 char[4] "SR10"
0x04 u32 dataSize        == 文件大小 - 0x1C
0x08 u32 entryCount
0x0C u32 unknown[4]      语义未定：0x5270 0x69 0xd478 0x512
0x1C      records[]
```

- 每条记录与 `.kgo` 内的场景记录逐字节相同。
- 记录顺序按脚本号升序排列。
- 当前语料：228 条，与 185 个脚本的场景总数、逐字段完全一致。

## 未决

- 场景记录 `handle` 的消费方；
- 场景记录 `0x12/0x14` 的含义；
- `Scene.tbl` 头部 16 字节；
- 是否存在 `kind` 之外的取值（当前只有 2/3）。
