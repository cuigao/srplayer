# ADR-0009：文本渲染的三层策略

- 状态：Accepted
- 日期：2026-12-08
- 关联：`specs/05-rendering-and-layout.md`、`adr/0008-analysis-runtime-separation.md`

## 背景

原版文本走 Windows GDI（`CreateFontIndirectW` + `ExtTextOutW`，中文 charset
`GB2312=0x86`，字体至少包含 `Microsoft YaHei` 与 `NSimSun`）。最终运行时要求
跨平台，且不能把专有字体或其字形图集放进仓库。当前 reader 用 ImGui +
`AddFontFromFileTTF`（stb_truetype），字形与 GDI 不可能天然逐像素一致。

## 决策

分三层，运行时可选：

### Tier A：本机精确（Reference parity）

```text
导入期 srfontbake（Windows，仅本机）
  读取真实 LOGFONT（字体名/height/weight/charset/quality）
  -> GDI 渲染字形图集（PNG + metrics JSON）
  -> 保存在本地 fontprofiles/（gitignore）
运行时 Canvas 绘制图集
```

- 目标：与参考帧逐像素接近；
- 图集、字体文件、渲染结果**不入库**；
- 生成器源码入库，方法写进 `specs/17`。

### Tier B：可移植字体（Portable parity）

```text
运行时 stb_truetype/FreeType
  字体来源优先级：
    1. --font <path>（用户指定）
    2. 平台字体目录中按 family 名查找
    3. Tier C
```

- 使用与原版相同的字号/字重/描边参数；
- 字形差异记录为容差，不宣称逐像素一致。

### Tier C：开源回退（默认）

```text
Noto Sans CJK SC（SIL OFL）
```

- 由 `tools/fetch_deps.ps1` 下载，**不入库**；
- 缺字体时保证中文可读，布局不崩；
- 风格接近 YaHei，但字宽/字形不同，属于已知差异。

## 参数

- 字体选择：Tier A 存在时优先；否则 Tier B；最后 Tier C；
- 字号/行高/描边：以 `srfontbake` 读出的 LOGFONT 与参考帧测量为准，不凭感觉；
- 渲染参数：灰度抗锯齿、无 ClearType、`PixelSnapH`，避免子像素依赖平台；
- 文本位置：以 `ExtTextOutW` trace 的 dst 为准，不以猜测的控件坐标为准。

## 备选方案

| 方案 | 否决理由 |
|---|---|
| 运行时链接 GDI | 跨平台不可行，违反 ADR-0008 |
| 把 YaHei 子集随包分发 | 许可证不允许 |
| 只用系统字体名查找 | Linux/macOS 没有 YaHei，结果不可控 |
| 直接用 ImGui 默认字体 | 中文不可读，布局差异大 |

## 后果

- Windows 本机可以通过 Tier A 达到接近原版的字形；
- 其它平台默认 Tier C，差异可量化、可替换；
- 字体授权与数据边界由 ADR-0008 统一约束；
- 若未来找到 OFL 且字形高度接近的字体，可把它提升为 Tier C 的默认项。
