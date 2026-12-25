# Symphonic Rain 音游复刻项目文档

本目录是项目的长期记忆，记录：

- 原版引擎、资源格式、谱面、判定、音频、渲染的探索过程与结论；
- 复刻程序的架构、阶段计划和关键决策；
- 与原版做差分验证的证据；
- 后续训练器的设计。

## 阅读顺序

1. `roadmap.md`：当前阶段、下一步任务。
2. `GETTING_STARTED.md`：数据准备与可选导入说明。
3. `specs/00-overview.md`：项目目标与范围。
4. `specs/01-engine-and-resources.md` 起：按主题阅读当前事实。
5. 核心音游机制 / 多时钟时序 / 关键判定：`specs/23-core-rhythm-mechanics.md`、
   `specs/22-timing-model.md`、`specs/03-rhythm-rules.md`；
   各曲目理论最高分见 `specs/25-theoretical-max-score.md`。
6. Vision 验证问题与修正摘要：`specs/24-vision-verification-summary.md`；
   时序图见 `diagrams/timing-model.svg`。
7. `adr/`：为什么这样选。
8. `devlog/INDEX.md`：按时间查看探索过程。
9. `reference/`：键位、公式、地址、资源清单速查。
10. `final/`：阶段完成后整理的成稿（当前为空）。

## 文档分层

| 目录 | 职责 | 规则 |
|---|---|---|
| `devlog/` | 按时间追加的开发日记 | 只追加，不改历史；纠错另开一条并标注 `supersedes` |
| `specs/` | 当前确认的事实，单一事实来源 | 可更新；每个结论标注确认级别和证据 |
| `adr/` | 关键技术决策 | 一个决策一篇，记录备选方案与取舍 |
| `reference/` | 速查表 | 短、可检索，不写长论述 |
| `evidence/` | 日志、截图、录制索引 | 大文件只放索引或说明 |
| `final/` | 面向读者的完整文档 | 阶段完成后再整理 |

## 状态标记

```text
[已确认] 静态二进制、数据或动态调试直接证实
[已推导] 由已确认的常数/数据计算得出，逻辑自洽
[待实测] 静态代码显示如此，但尚未在原版中动态验证
[推测] 目前只有间接证据
```

`specs/*.md` 顶部使用：

```yaml
status: draft | verified | deprecated
confidence: high | medium | low
evidence: [D-2026-10-18-01]
```

## 当前基线

| 项 | 值 |
|---|---|
| 游戏 | Symphonic Rain (Steam) |
| 可执行文件 | `<GAME_DIR>/SR.exe` |
| 版本 | 1.0.0.3 |
| 大小 | 3,196,928 bytes |
| SHA-256 | `AF6884E8790D52F9830B5F28D690F579C785ECB26DE969BC4B72BD015F92B01B` |
| 引擎 | 32 位 Borland C++Builder / VCL 风格，Direct3D9 + DirectInput8 + DirectSound |
| 资源包 | Kogado HyPack，Cocotte 压缩 |
| 脚本 | `.kgo` 字节码 |
| 音游类 | `TMusicUnit` |
| 资源根 | `<GAME_DIR>/` |

> 地址类结论都以本 build 为准。换 build 后必须重新核对。

## 写作约定

- 叙事用中文；代码标识、函数名、字段名、命令保持英文。
- 文件路径使用项目内相对路径，或 `<GAME_DIR>` / `<SONG_DIR>` 等占位符；不写本机原版目录或工具目录。
- 文档必须自包含：读者不需要知道贡献者的本地目录结构。
- 引用二进制地址时同时写函数/字段含义，不单独写裸地址。
- 结论必须能追溯到 `devlog` 或 `evidence`。
- 没有记录的探索视为未发生；任务结束时必须更新 `devlog` 和相关 `specs`。
- 不把游戏原始资源批量提交进文档目录；截图只保留必要的小图。
