# ADR-0008：分析工具与运行时隔离、版权数据边界

- 状态：Accepted
- 日期：2026-12-08
- 关联：`specs/17-mechanisms.md`、`adr/0009-text-rendering-tiers.md`

## 背景

要做到"机理级接近"，必须对原版做运行时分析（代理 DLL、API hook、逐 draw trace）。
这些分析天然依赖 Windows（D3D9/GDI/DirectSound）。同时最终运行时要求
Windows/Linux/macOS 都能构建运行，且仓库不能包含原版游戏素材或由其衍生的
受版权保护数据（贴图、歌词 trace、专有字体字形等）。

## 决策

### 1. 两套代码，物理隔离

```text
tools/win32/   开发期分析工具（允许 windows.h / d3d9 / gdi32 / dsound）
               不链接进 srreader，不参与非 Windows 构建
src/           最终运行时（禁止 windows.h / gdi32 / d3d9 / dsound）
```

约束：

- `src/` 的 CMake 目标不得依赖 `tools/win32`；
- `tools/win32` 用独立的 `CMakeLists.txt` 和 `build-win32/` 构建；
- CI/本地加一条检查：`src/` 出现平台专有头文件即失败；
- 分析工具不进入发布包。

### 2. 分析产物是"中立事实"，不是平台实现

分析工具输出：

```text
trace JSONL     每帧绘制/音频/输入调用（本地保存）
mechanism spec  地址、常量、公式、时间轴（可入库）
font profile    字体名、字号、字重、charset、描边参数（元数据可入库）
glyph atlas     专有字体渲染结果（不入库）
```

运行时只读中立数据（`sr-layout/1`、UI pack、字体 profile），不依赖分析工具。

### 3. 数据边界

| 内容 | 入库 | 说明 |
|---|---|---|
| 工具源码、schema、规格、地址/常量 | 是 | 我们自己的代码与事实记录 |
| 合成测试样例（假资源/假文本） | 是 | CI 可用 |
| 原版 PAK / 解包资源 / UI pack | 否 | 已有 gitignore |
| 参考视频 / 参考帧 / 截图 | 否 | 本地 |
| 含歌词/曲名/贴图的 trace | 否 | 本地 |
| 专有字体（YaHei/NSimSun）及其字形图集 | 否 | 本机生成 |
| 自有 default UI、demo 曲、开源字体（按许可证） | 是 | 需附许可证 |

### 4. 双轨验收

```text
Reference parity   本机 Windows + 原版资源 + 本机字形图集
                   目标：无损帧像素级
Portable parity    仓库/CI/其它平台
                   目标：结构/时序/混合一致；字形用回退字体，差异量化记录
```

不得用 Reference parity 的结果宣称 Portable parity 也逐像素一致。

## 备选方案

| 方案 | 否决理由 |
|---|---|
| 运行时直接用 GDI/D3D9 | 违反跨平台目标，且把引擎实现绑死 |
| 把分析工具链接进 reader | 发布包携带 Windows 依赖与注入代码 |
| 把原版素材/字体图集入库 | 版权风险 |
| 只做静态分析 | 文本字体、混合模式、时钟语义无法确证 |

## 后果

- 文本的"完美"只能在本机通过 Tier A 达到，其它平台是 Tier B/C（见 ADR-0009）；
- trace/参考帧不可在 CI 复现，CI 只跑 schema/合成样例/单元测试；
- 每个机理决策必须附证据等级（`[实测]` / `[静态]` / `[推测]`）与取舍理由；
- 分析工具本身可以公开（不含游戏数据），便于复核方法。
