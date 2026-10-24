# D-2026-10-25-08 KGO 容器解析

- 状态：完成（节点 1/5）
- 关联阶段：Phase 4 前置（KGO 静态解析）
- 关联规格：`specs/10-kgo-container.md`
- 关联参考：`reference/kgo-sources.md`
- 关联决策：`adr/0006-kgo-parser-scope.md`

## 目标

在写反汇编器之前，先把 `.kgo` 的容器结构用真实数据锁定，产出一个能自校验的解析器：

```text
srkgo info / strings / sym / scenetbl / verify
```

## 结论：Steam 版用的是 0x40 字节头

TLWiki 文档（2007）描述两种布局：

- SR/SRTE/ACE：固定头 `0x34`
- DP01/DP20：固定头 `0x40`

Steam `SR.exe` 1.0.0.3 的 `Script_Cn.pak` 里 **185 个 `.kgo` 全部是 `0x40` 头**，且带 `0x34/0x38/0x3C` 三个扩展字段。也就是说 Steam 版用的是文档里 "DP20 风格" 的布局，而不是文档标注的 SR 布局。

`0x40` 头逐字段（全部 `[实测]`）：

| 偏移 | 类型 | 含义 | 证据 |
|---|---|---|---|
| `0x00` | char[4] | `SR10` | 185/185 |
| `0x04` | u32 | 文件大小 | 185/185 等于实际字节数 |
| `0x08` | u32 | 脚本号 | 与 `scrNNNN.kgo` 一致 |
| `0x0C` | u32 | 编译时间（Unix 秒） | 见下 |
| `0x10` | u32 | 固定头长度 `0x40` | 185/185 |
| `0x14` | u32 | 场景记录区未对齐长度 | 见下 |
| `0x18` | u32 | 场景数 | 与遍历结果一致 |
| `0x1C` | u32 | 头总长度（16 字节对齐） | 185/185 |
| `0x20` | u32 | 函数数据区长度（16 对齐） | 185/185 |
| `0x24` | u32 | 函数数 | 183 个为 1，2 个为 2 |
| `0x28` | u32 | 特殊字符串区偏移 | 恒等于 `0x1C + 0x20` |
| `0x2C` | u32 | 特殊字符串区长度 | 与块遍历一致 |
| `0x30` | u32 | 特殊字符串条数 | 与块遍历一致 |
| `0x34` | u32 | 文本段偏移 | 见下 |
| `0x38` | u32 | 文本段长度 | 与块遍历一致 |
| `0x3C` | u32 | 消息条数 | 与块遍历一致 |

### 关键发现 1：`0x0C` 是编译时间，不是 CRC

TLWiki 标为 `??CRC?`。实测 185 个文件只有 10 个不同取值，且全部落在 2017-11 到 2018-12：

```text
0x5a13fd83  2017-11-21T10:18:43Z   2 files
0x5a13fd84  2017-11-21T10:18:44Z   2 files
0x5a7cfbcc  2018-02-09T01:39:24Z  19 files
0x5a7cfbcd  2018-02-09T01:39:25Z  13 files
0x5a8a5a08  2018-02-19T05:00:56Z   1 file
0x5ac1a9f9  2018-04-02T03:56:41Z  91 files
0x5ac1a9fa  2018-04-02T03:56:42Z  54 files
0x5ad848a7  2018-04-19T07:43:35Z   1 file
0x5c1c7b52  2018-12-21T05:34:10Z   1 file
0x5c235230  2018-12-26T10:04:32Z   1 file
```

同一批次脚本时间戳相差 1 秒，符合"一次编译多个脚本"的行为。因此判为编译时间戳。

### 关键发现 2：`0x14` 是未对齐的场景记录字节数

不是文档写的 "VariableHeaderSize"。实测：

```text
scr0001  1 个场景  0x14 = 26    记录 22+4
scr0003  4 个场景  0x14 = 120   记录 4×30
scr0004  5 个场景  0x14 = 150   记录 5×30
```

`0x1C`（头总长）则对齐到 16：

```text
0x40 + 26  = 0x5A -> 0x60
0x40 + 120 = 0xB8 -> 0xC0
0x40 + 150 = 0xD6 -> 0xE0
```

### 关键发现 3：`0x30` 是特殊字符串条数，`0x3C` 才是消息条数

文档的 SR 布局里 `0x30` 写作 `MessageEntriesCount`。实测：

```text
scr0001  0x30 = 1     0x3C = 187     实际：1 条场景引用，187 条消息
scr0002  0x30 = 4     0x3C = 1153
scr0003  0x30 = 5     0x3C = 585
```

`0x30` 与特殊字符串块遍历条数一致，`0x3C` 与消息块遍历条数一致。

## 场景记录

固定 22 字节 + 名字，长度必然是 `22 + nameAlloc`，名字 NUL 结尾并按 word 补零。

```text
0x00 u16 recordSize      == 22 + nameAlloc
0x02 u16 scriptNumber    == 头部 scriptNumber
0x04 u16 0
0x06 u16 nameAlloc
0x08 u32 handle          语义未定，见下
0x0C u16 0
0x0E u16 sceneId
0x10 u16 sceneGroup      每个脚本内恒定
0x12 u16 sceneIdAlt      0，或等于 sceneId
0x14 u16 sceneExtra      0，或 2200
0x16 char name[nameAlloc]
```

185 个文件、228 条记录全部满足 `recordSize == 22 + nameAlloc`，且 `0x04`、`0x0C` 恒为 0。

`[推测]` `handle`（`0x08`）在单个脚本内单调 +1，跨脚本不连续（`a01=0xE327`、`a02=0xE328`、`at01_1=0x6EEA`），像是编译器分配的全局场景句柄，但没有找到消费方。文档称该字段为 `OffsetInData`，实测不符（`scr0003` 为 `0x6EEA`，而函数数据区只有 `0x2700` 字节），因此不采用文档说法。

`[推测]` `0x12/0x14` 只在 35 个脚本里非零，且总是成对出现（`sceneIdAlt == sceneId`、`sceneExtra == 2200`），像是"第二套 ID"。暂按原样保存。

## 函数块

```text
0x00 u32 blockSize       16 字节对齐，含尾部补零
0x04 u16 nameAlloc
0x06 u32 codeSize        字节码长度，不含尾部补零（注意：不是 4 字节对齐字段）
0x0A char name[nameAlloc]
     ....  bytecode[codeSize]
     ....  0 填充到 blockSize
```

与文档的差异：文档说 `[06] WORD ZeroFieldIgnored` + `extra = 2`，即 `codeSize` 在 `0x08`。实测 `codeSize` 就在 `0x06`，是一个**未对齐的 DWORD**，`name` 紧接在 `0x0A`。

验证：`10 + nameAlloc + codeSize + pad == blockSize`，`pad ∈ {0,2,4,6,8,10,12,14}` 且全为 0，185 个脚本 187 个函数块全部成立。

多函数脚本只有两个：

```text
scr0138  Func_Ttaend / Func_Ttaend_2     2 个场景
scr0174  Func_da07 / Func_da07b          4 个场景
```

场景到函数的映射尚未确定（`handle` 不是字节码偏移）。留给节点 3 用反汇编里的 `JMPPLUS` / 场景入口来判定。

## 特殊字符串

```text
u16 blockSize
u16 kind
char text[blockSize - 4]      NUL 结尾
```

`kind` 实测只有两个值：

```text
2  func     "SCR0183::Func_GrandEnd"
3  scene    "a02" / "at01_1"
```

全库统计：315 条，其中 `kind=3` 300 条、`kind=2` 15 条。这是 `AVGSCENE` / `CALLFUNC` 的字符串索引空间（0 基），节点 2 会用指令里的索引值验证这一点。

## 消息表

```text
u16 blockSize
char text[blockSize - 2]      NUL 结尾，UTF-8
```

索引从 1 开始（与文档一致）。全库 50956 条，全部能精确走到文本段末尾，尾部补零。

存在 1 条空消息（`blockSize = 3`，内容为单个 NUL），所以解析器不能把空串当错误。

## Scene.tbl

```text
0x00 char[4] "SR10"
0x04 u32 dataSize         == 文件大小 - 28
0x08 u32 entryCount
0x0C u32 unknown[4]       16 字节，语义未定
0x1C      records[entryCount]
```

记录格式与 `.kgo` 内的场景记录**逐字节相同**（同一个 22 字节布局 + 名字）。

实测：

```text
Scene.tbl: 228 条，dataSize 6418，文件 6446
185 个脚本的场景总数：228
两条路径遍历结果 228/228 完全一致（名字、脚本号、handle、sceneId、sceneGroup、alt、extra）
```

说明 `Scene.tbl` 就是所有脚本场景记录的拼接，不是文档暗示的"哈希桶"。

`unknown[4]`（`0x5270 0x69 0xd478 0x512`）没有找到消费方，暂列为未决。

## 全库校验结果

```text
entries      187      (185 个 .kgo + Scene.tbl + Build.inf)
scripts      185
scenes       228
special      315
messages     50956
scene.tbl    228 entries
tbl matches  228
errors       0
```

解析器强制的不变量（任一不满足即报错，不静默接受）：

```text
tag == "SR10"
0x04 == 实际文件大小
0x10 == 0x40
0x1C、0x20 均 16 字节对齐
0x28 == 0x1C + 0x20
场景记录区遍历后剩余 < 16 字节且全 0
场景记录 scriptNumber == 头 scriptNumber
0x14 == 场景记录长度之和
函数块按 blockSize 遍历恰好填满函数数据区，尾部补零全 0
特殊字符串块、消息块均恰好填满各自区间
```

## 工具

```text
srkgo info     <script.kgo|pak> [entry]
srkgo strings  <script.kgo|pak> [entry] [--limit N]
srkgo sym      <script.kgo|pak> [entry]
srkgo scenetbl <Scene.tbl|pak> [entry]
srkgo verify   <pak>
```

`-o/--out` 可把 UTF-8 结果写入文件，避免 Windows 控制台代码页问题。

## 测试

```text
srkgo_test            合成 1 场景 + 1 函数 + 2 特殊字符串 + 2 消息的完整脚本
                      校验字段、偏移、块边界
                      校验 4 类损坏输入必须抛错
srkgo verify <pak>    对真实 185 脚本 + Scene.tbl 做全库不变量与交叉校验
```

## 遗留问题

- 场景记录 `handle` 的消费方；
- 场景记录 `0x12/0x14` 的含义；
- 场景到函数的映射规则；
- `Scene.tbl` 头部 16 字节未知字段；
- `kind` 是否还有其他取值（当前样本只有 2/3）。
