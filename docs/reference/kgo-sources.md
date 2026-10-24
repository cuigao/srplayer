# KGO / .kgo 参考资料

本文件记录 `.kgo` 脚本格式的外部资料来源、可用范围和局限。原始网页不进入仓库（许可不明），只保留结构化整理与必要短引用。

## 1. TLWiki 技术文档

- 标题：`Symphonic_Rain:Technical_Documentation`
- 快照：`https://web.archive.org/web/20150317014049/http://tlwiki.org/index.php?title=Symphonic_Rain:Technical_Documentation`
- 内部文档：`File Format: KOGADO .kgo`，Revision 1.0-RC2（2007-10-09），作者 RasqualTwilight
- 抓取日期：2026-10-25

### 提供的内容

| 部分 | 可用性 |
|---|---|
| `KgoScriptHeader` 两种布局（0x34 / 0x40） | 结构正确，字段含义部分过时 |
| `KgoSceneDescriptor` | 结构正确，字段命名部分不符 |
| `KgoData`（函数块） | 结构基本正确，`codeSize` 位置有偏差 |
| 文本段 / 字符串块 | 正确 |
| `Scene.tbl` | 结构正确，但文档暗示是哈希桶，实测是记录拼接 |
| **mnemonics / opcode 表（0x00–0xA4）** | 本项目最重要的资产，但需按 SR.exe 修正：实际实现 0x00–0x98 共 133 个 |
| 参数个数、栈行为（`Repush`） | 用于反汇编器的注解，已通过栈平衡校验；`INCVARALT` 的 Repush 有误 |

### 文档自带的警告

文档明确说明 "may be out of sync with the actual interpretation"。实测确认了多处不一致，详见 `specs/10-kgo-container.md` 与 `specs/11-kgo-mnemonics.md` 的差异表。因此任何来自文档的结论都必须经过真实数据或 SR.exe 交叉验证后才能标 `[实测]`。

### 已知矛盾

- 文档正文举例 `05 00 06 00 00 00` 为 JMP(+6)，但同文档的指令表里 `0x05` 是 `JT`、`0x03` 才是 `JMP`。
- 文档把 `0x06 JMPPLUS` 标为 read-ahead DWORD，实测该指令没有内联操作数（SR.exe `0x427A51` 的长度判定代码确认）。
- 文档有 `0x07 CALLFUNC`，SR.exe 没有该 handler；文档缺 `0x2C/0x2D/0x2E/0x3F`，SR.exe 有。
- 文档的 `0x99–0xA4` 在 SR.exe 里没有 handler（后续引擎才有）。
- 结论：不能只信文档，必须用"反汇编恰好消耗 `codeSize` 字节 + 跳转落在指令边界 + 不出现 NOP"来验证，并最终与 `SR.exe` dispatch 对表。

## 2. KGO-RE（GitHub）

- 仓库：`https://github.com/Zaikatana/KGO-RE`
- 内容（全部为 Python 脚本 + IDA 笔记，无 opcode 表、无反汇编器）：

```text
kgoDecompression.py      Huffman 解码（压缩层）
kgoDecryption1.py        第一遍解密
kgoDecryption2.py        第二遍解密（0x2002 分块 + 频率表）
kgoDecryption.py         组合入口
readKgoArchive.py        pak 遍历
KGO Decryption 1/2 Notes.txt   IDA 反汇编片段
```

### 对本项目的价值

这些脚本解决的是"压缩 + 加密"层。本项目已经通过 `HyPack` + `Cocotte` 实现同族解压，`srchart cat` 可以直接导出明文 `.kgo`，因此**不再需要移植这些脚本**。

IDAPython 笔记里的地址（`0x1A7CF0` 等）对应的是无 SteamStub 的构建，不能直接用于 Steam `SR.exe`（image base `0x400000`，但代码布局不同），只能作为算法参考。

## 3. GBAtemp 翻译帖

- `https://gbatemp.net/threads/symphonic-rain-translation.538038/`

提供的关键信息：老版 "Kogado Assembly Tools" 无法处理新版本 `.kgo`（头部结构变了）。与本项目实测"Steam 版是 0x40 头"一致，可解释为什么公开工具都停在解压层。

## 4. 结论

- 容器层：TLWiki + 实测已足够，已实现 `srkgo`。
- 指令表：TLWiki 提供完整表，但需要节点 2 用"字节精确消耗"验证，节点 4 用 `SR.exe` dispatch 交叉验证。
- 完整反编译器：公开资料中没有，需要自己从 dispatch 表 + 栈分析重建，不在当前范围（见 `adr/0006`）。
