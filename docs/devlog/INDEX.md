# Devlog Index

| 编号 | 日期 | 任务 | 状态 | 关联 |
|---|---|---|---|---|
| D-2026-10-18-01 | 2026-10-18 | 文档工作流与技术决策 | 完成 | ADR-0001/0002/0003 |
| D-2026-10-18-02 | 2026-10-18 | 引擎、资源格式与音游类定位 | 完成 | specs/01、specs/05 |
| D-2026-10-18-03 | 2026-10-18 | 曲目清单与唯一谱面修正 | 完成 | specs/02、reference/asset-manifest |
| D-2026-10-18-04 | 2026-10-18 | 谱面、判定、分数、气槽、难度 | 完成（部分待实测） | specs/02、specs/03、specs/06 |
| D-2026-10-18-05 | 2026-10-18 | 帧率模式与音频时钟 | 完成（部分待实测） | specs/04、ADR-0002 |
| D-2026-10-18-06 | 2026-10-18 | C++ 数据层与 srchart CLI | 完成 | specs/01、specs/02 |
| D-2026-10-18-07 | 2026-10-18 | 文档路径脱敏与仓库准备 | 完成 | docs/README、GETTING_STARTED |
| D-2026-10-18-08 | 2026-10-18 | Git 初始化与首次提交 | 完成 | v0.1.0-data |
| D-2026-10-18-09 | 2026-10-18 | 标准化歌曲包、导入与校验 | 完成 | specs/08、ADR-0004 |
| D-2026-10-18-10 | 2026-10-18 | UI pack、原版 UI 导入与 default UI | 完成（对比待做） | specs/09、ADR-0005 |
| D-2026-10-18-11 | 2026-10-18 | SR03 录屏分析 | 完成 | specs/05、specs/09 |
| D-2026-10-18-12 | 2026-10-18 | 全屏截图坐标/像素核对 | 完成 | specs/05、specs/09 |
| D-2026-10-18-13 | 2026-10-18 | 谱号动态缩放二进制/录屏验证 | 完成（FPS 见 D-14） | specs/05、src/game |
| D-2026-10-18-14 | 2026-10-18 | 谱号反馈动态确认 | 完成 | specs/05、evidence/logs |
| D-2026-10-18-15 | 2026-10-18 | 初版读谱器：SDL2 + SDL_Renderer + ImGui | 完成（初版） | README、GETTING_STARTED |
| D-2026-10-19-01 | 2026-10-19 | 读谱器：背景、歌词与 SR03 对比 | 完成（初版） | specs/01、specs/05 |
| D-2026-10-19-02 | 2026-10-19 | HitLamp 条件、音符方向与字母位置 | 完成 | specs/05、reference/addresses |
| D-2026-10-19-03 | 2026-10-19 | 分数的面板背景遮罩 | 完成 | specs/05 |
| D-2026-10-19-04 | 2026-10-19 | 双音符/和弦渲染验证 | 完成 | specs/05 |
| D-2026-10-19-05 | 2026-10-19 | BGANIM / ECHAR00 导入与播放 | 完成（初版） | specs/01、specs/08 |
| D-2026-10-19-06 | 2026-10-19 | 音频时钟接入 | 完成（初版） | specs/04、src/audio |
| D-2026-10-19-07 | 2026-10-19 | 输入与判定内核初版 | 完成（初版） | specs/03、specs/06 |
| D-2026-10-19-08 | 2026-10-19 | 判定更新固定到 30Hz | 完成 | specs/03 |
| D-2026-10-19-09 | 2026-10-19 | 命中样本混音 | 完成（初版） | specs/03、src/audio |
| D-2026-10-19-10 | 2026-10-19 | Normal / Easy / Auto | 完成（初版） | specs/06 |
| D-2026-10-19-11 | 2026-10-19 | 曲末结果与重试 | 完成（初版） | specs/03 |
| D-2026-10-19-12 | 2026-10-19 | 输入延迟补偿参数 | 完成（初版） | specs/03 |
| D-2026-10-19-13 | 2026-10-19 | 标定模式骨架 | 完成（骨架） | specs/03 |
| D-2026-10-20-01 | 2026-10-20 | 标定模式：120 BPM 与按键统计 | 完成（初版） | specs/03 |
| D-2026-10-20-02 | 2026-10-20 | 输入偏移配置持久化 | 完成 | specs/03 |
| D-2026-10-20-03 | 2026-10-20 | 用户配置与音量/限幅 | 完成 | specs/03 |
| D-2026-10-20-04 | 2026-10-20 | Headless Replay | 完成（初版） | specs/03 |
| D-2026-10-20-05 | 2026-10-20 | Reader 难度切换 | 完成 | specs/06 |
| D-2026-10-20-06 | 2026-10-20 | A-B 循环 | 完成（初版） | specs/03 |
| D-2026-10-20-07 | 2026-10-20 | 播放速度 / 慢放 | 完成（初版） | specs/03 |
| D-2026-10-20-08 | 2026-10-20 | 运行时 UI pack 切换 | 完成 | specs/09 |
| D-2026-10-20-09 | 2026-10-20 | 判定统计与偏移直方图 | 完成（初版） | specs/03 |
| D-2026-10-20-10 | 2026-10-20 | A-B 循环分段统计 | 完成（初版） | specs/03 |
| D-2026-10-20-11 | 2026-10-20 | A-B 循环历史 | 完成（初版） | specs/03 |
| D-2026-10-25-01 | 2026-10-25 | A-B 循环历史导出 | 完成 | specs/03 |
| D-2026-10-25-02 | 2026-10-25 | 逐次命中偏移导出 | 完成 | specs/03 |
| D-2026-10-25-03 | 2026-10-25 | 命中偏移明细导出 | 完成 | specs/03 |
| D-2026-10-25-04 | 2026-10-25 | A-B 循环偏移明细导出 | 完成 | specs/03 |
| D-2026-10-25-05 | 2026-10-25 | 气槽曲线 | 完成（初版） | specs/03 |
| D-2026-10-25-06 | 2026-10-25 | 键位/手位提示 | 完成（初版） | specs/03 |
| D-2026-10-25-07 | 2026-10-25 | FIXED60 模式 | 完成（初版） | specs/04、ADR-0002 |
| D-2026-10-25-08 | 2026-10-25 | KGO 容器解析 | 完成 | specs/10、ADR-0006 |
| D-2026-10-25-09 | 2026-10-25 | KGO 线性反汇编 | 完成 | specs/11 |
| D-2026-10-25-10 | 2026-10-25 | KGO 符号化与栈效应 | 完成 | specs/11 |
| D-2026-10-25-11 | 2026-10-25 | KGO 与 SR.exe 派发交叉验证 | 完成 | specs/11 |
| D-2026-10-25-12 | 2026-10-25 | KGO VM 参数栈与 handler 参数个数 | 完成 | specs/12 |
| D-2026-10-25-13 | 2026-10-25 | KGO AVG handler 语义与参数顺序 | 完成 | specs/12 |
| D-2026-10-25-14 | 2026-10-25 | KGO 场景图 | 完成 | specs/13 |
| D-2026-10-25-15 | 2026-10-25 | KGO 场景图条件边 | 完成 | specs/13 |
| D-2026-10-25-16 | 2026-10-25 | KGO 0x3F 与 0x42B720 | 完成 | specs/12 |
| D-2026-10-25-17 | 2026-10-25 | 保持音高的时间伸缩 | 完成 | specs/04 |
| D-2026-10-25-18 | 2026-10-25 | BGANIM 组内帧循环与切组淡入 | 完成（间隔待实测） | specs/05 |
| D-2026-10-25-19 | 2026-10-25 | 歌词字体校准 | 完成（字号待定） | specs/05 |
| D-2026-10-25-20 | 2026-10-25 | 背景转场与开场幕布测量 | 转场完成/幕布待实现 | specs/05 |
| D-2026-10-26-01 | 2026-10-26 | 渲染后端抽象 | 完成 | specs/05 |
| D-2026-10-26-02 | 2026-10-26 | OpenGL 3.3 后端 | 完成（可选后端） | ADR-0001 |
| D-2026-10-26-03 | 2026-10-26 | 窗体（DFM）解析 | 完成 | specs/14 |
| D-2026-10-26-04 | 2026-10-26 | 中立布局 sr-layout/1 | 完成 | specs/15、ADR-0007 |
| D-2026-10-26-05 | 2026-10-26 | reader 接入中立布局 | 完成 | specs/15 |
| D-2026-10-26-06 | 2026-10-26 | 布局数据校正与视觉审计 | 完成 | specs/14、specs/15 |
| D-2026-10-26-07 | 2026-10-26 | 开场幕布与 pre-roll | 完成（初版） | specs/05、specs/15 |
| D-2026-10-26-08 | 2026-10-26 | 逆向确认开场时序与曲名资源 | 完成 | specs/05 |
| D-2026-12-09-01 | 2026-12-09 | 渲染机理确认：软件合成 + D3D9 单 quad | 完成（主路径） | specs/17、ADR-0008/0009 |
| D-2026-12-09-02 | 2026-12-09 | 软件合成器 blitter 定位 | 完成（定位） | specs/17 |
| D-2026-12-09-03 | 2026-12-09 | blit detour：脏矩形与音符层 | 完成 | specs/17 |
| D-2026-12-09-04 | 2026-12-09 | 歌词条、clef 分段与 HUD blit | 完成 | specs/17 |
| D-2026-12-09-05 | 2026-12-09 | GDI 歌词路径与 reader 字体修正 | 完成 | specs/17 |
| D-2026-12-09-06 | 2026-12-09 | 歌词 2x mask 与 1920 scratch | 完成 | specs/17 |
| D-2026-12-09-07 | 2026-12-09 | 歌词合成：MMX 饱和加减与 2x2 下采样 | 完成（机理） | specs/17、D-06 |
| D-2026-12-09-08 | 2026-12-09 | HitLamp 触发窗口 = Perfect 判定边界 | 完成（静态） | specs/03、specs/05、addresses |
| D-2026-12-09-09 | 2026-12-09 | Clef 是单个最近邻缩放（更正 D-04 分段说） | 完成 | specs/05、specs/17、D-04 |
| D-2026-12-09-10 | 2026-12-09 | 输入路径与判定分级（Good/Miss 同档） | 完成（静态） | specs/03、specs/06、addresses |
| D-2026-12-09-11 | 2026-12-09 | 动态确认：气槽归零不失败、Auto 不加分 | 完成 | specs/03、D-10 |
| D-2026-12-09-12 | 2026-12-09 | 动态 trace：判定用时间窗 [lo,hi] | 完成（动态） | specs/03、D-10 |
| D-2026-12-09-13 | 2026-12-09 | 雨/水波/光晕：资源、水波算法与实现边界 | 完成（资源+算法） | specs/17 |
| D-2026-12-09-14 | 2026-12-09 | Free Play 最小流程：Title + Song Select | 完成（最小） | roadmap Phase 4 |
| D-2026-12-09-15 | 2026-12-09 | 原版时钟链：音频流位置 + 10ms 量子 | 完成（主时钟） | specs/04、specs/17 |
| D-2026-12-09-16 | 2026-12-09 | C2 更新循环：5ms 定时器 + delta tick | 完成（静态） | specs/04、specs/18 |
| D-2026-12-14-01 | 2026-12-14 | 场景图层：Free Play 与 ADV 共用 `0x49B190` | 完成（静态） | specs/18 |
| D-2026-12-14-02 | 2026-12-14 | 主循环函数地图（Free Play 交互/判定链） | 完成（静态） | specs/19 |
| D-2026-12-14-03 | 2026-12-14 | Free Play 判定与重绘：主循环闭合 | 完成（静态） | specs/19、specs/18 |
| D-2026-12-14-04 | 2026-12-14 | Free Play 渲染资源映射 | 完成（静态） | specs/20 |
| D-2026-12-14-05 | 2026-12-14 | 时间线总览与未决边界 | 完成（静态/已有实测） | specs/18 |
| D-2026-12-14-06 | 2026-12-14 | 音频时钟步进的动态确认 | 完成（动态） | specs/04、specs/18 |
| D-2026-12-14-07 | 2026-12-14 | Free Play 完整流程 | 完成（静态） | specs/21 |
| D-2026-12-14-08 | 2026-12-14 | 结果画面 UI 与倒计时时序 | 完成（静态+截图） | specs/21 |
| D-2026-12-14-09 | 2026-12-14 | 分数动画/Word/Anime 三项未决 | 完成（静态） | specs/21、specs/19 |
| D-2026-12-14-10 | 2026-12-14 | 结果码 0/1/2 的消费方 | 完成（静态/推导） | specs/21 |
| D-2026-12-14-11 | 2026-12-14 | Free Play 文档整理与实现契约 | 完成（文档） | specs/21、tasks/freeplay-flow |
| D-2026-12-14-12 | 2026-12-14 | Free Play 状态机 F0/F1 | 完成（核心+测试） | tasks/freeplay-flow |
| D-2026-12-14-13 | 2026-12-14 | Free Play reader 接入 F2 | 完成（无音频验证） | tasks/freeplay-flow |
| D-2026-12-14-14 | 2026-12-14 | 结果覆盖层与 caption F3 | 完成 | tasks/freeplay-flow |
| D-2026-12-14-15 | 2026-12-14 | Anime/Word 选项与 F4/F5 收尾 | 完成 | tasks/freeplay-flow |
| D-2026-12-14-16 | 2026-12-14 | 帧率回放与状态日志 | 完成（clone） | tasks/freeplay-flow |
| D-2026-12-14-17 | 2026-12-14 | Legacy/Precise 时间线 profile | 完成（核心+测试） | tasks/freeplay-flow |
| D-2026-12-14-18 | 2026-12-14 | UI pack 双套补齐与回退 | 完成 | reference/ui-pack-assets |
| D-2026-12-14-19 | 2026-12-14 | 原版 UI pack 重新导出 | 完成（本地资产） | reference/ui-pack-assets |
| D-2026-12-14-20 | 2026-12-14 | P0 原版 trace 工具 | 完成（工具/合成验证） | tasks/freeplay-flow |
| D-2026-12-15-01 | 2026-12-15 | P0 原版 Free Play 失败 trace | 完成（原版实跑+对照） | tasks/freeplay-flow |
| D-2026-12-15-02 | 2026-12-15 | DirectSound GetCurrentPosition hook 修正 | 完成（根因+修复+P0 重跑） | tools/win32、tasks/freeplay-flow |
| D-2026-12-15-03 | 2026-12-15 | Free Play CLEAR/ABORT/Retry 实测 | 部分完成（CLEAR/ABORT；retry 输入待补） | tasks/freeplay-flow |
| D-2026-12-15-04 | 2026-12-15 | AutoFree gauge 动态对比 legacy vs 原版 | 完成（3 次重复：judge ≤1 quantum；墙钟 -2~-6ms） | tools/analysis |
| D-2026-12-15-05 | 2026-12-15 | DInput vtable hook 破坏 CreateDevice；驱动注入 Retry/lane/Esc | 完成（根因修复+原版实测；grade A/B 待事件时间戳） | tools/win32、tools/analysis、tasks/freeplay-flow |
| D-2026-12-15-06 | 2026-12-15 | DInput 事件时间戳 trace 与 `[nowLo,now]` 判定窗口 | 完成（75/75 grade、score 6267/5541 一致） | tools/win32、src/game、src/cli、tasks/freeplay-flow |
| D-2026-12-16-01 | 2026-12-16 | Legacy `[lo,now]` 窗口的精确实现 | 完成（原版规则 0 例外；clone 窗口 0 words；150/150 grade） | src/game、src/reader、tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-02 | 2026-12-16 | Fixture POC：接管原版音频/输入/时钟并对比 clone | 完成（base 75 hit 0 mismatch；四路径） | tools/win32、tools/analysis、src/cli、tasks/freeplay-flow |
| D-2026-12-16-03 | 2026-12-16 | Fixture render-rate 扫描与两个 judge 修正 | 完成（30/60/144 逐 hit 0 mismatch；hi/delta0 drain 修正） | src/game、src/reader、tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-04 | 2026-12-16 | Fixture jitter 矩阵 | 完成（13 变体 0 mismatch） | tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-05 | 2026-12-16 | Reader headless fixture | 完成（20 用例 0 失败；Esc/Fade off-by-one 修正） | src/reader、src/core、src/game、tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-06 | 2026-12-16 | Fixture 尾帧、四路径矩阵与 headless smoke | 完成（jitter 17 变体 0 mismatch；路径矩阵 38 变体 0 失败；smoke 3/3） | tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-07 | 2026-12-16 | Headless drawReader 与 draw cue trace | 完成（draw trace 确定；render 5 用例 0 失败；smoke 3/3） | src/render、src/reader、tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-08 | 2026-12-16 | 原版 fixture 帧完整 blit render trace | 完成（4895/4895 note blit 匹配；render 6 用例 0 失败） | tools/win32、tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-09 | 2026-12-16 | ABORT 路径变体原版逐项验证 | 完成（10/10 变体原版一致；路径矩阵 38 变体回归 0 失败） | tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-10 | 2026-12-16 | 真实 144 FPS fixture（跳过 Present 阻塞） | 完成（实测 144.00 FPS；14 hits/score 830 与 reader 0 mismatch） | tools/win32、tools/analysis、tasks/freeplay-flow |
| D-2026-12-16-11 | 2026-12-16 | Fixture P0–P3 收尾：stream-end/相位/Fade 幕布/模式覆盖 | 完成（phase 12876/12876；路径矩阵 40 变体 0 失败；smoke 9/9） | tools/win32、src/game、src/render、src/reader、tools/analysis、tasks/freeplay-flow |
| D-2026-12-17-01 | 2026-12-17 | 原版短矩阵、导航修复与 render trace 扩展 | 完成（28 短变体原版一致；render 12 用例；整曲 144 FPS 43 hits/score2165） | tools/analysis、tools/win32、src/game、tasks/freeplay-flow |
| D-2026-12-19-01 | 2026-12-19 | 读谱器像素级收尾、原生歌词层与像素回归 | 完成（原版 6 组捕获容差内 0 差异；离线 default UI A/B 0；像素基线入库；12 单测/verify 全过） | tools/analysis、src/render、src/reader、src/import、src/ui、tasks/render-layers |
| D-2026-12-19-02 | 2026-12-19 | 背景转场 tick 化、Caption 相位、Continue 全帧与回归收尾 | 完成（13 原版捕获 0 差异；trans1/2/4、capdemo 91 帧、fail_overlay 12 帧接入；全量回归 OK） | specs/03、05、20、21、tasks/render-layers、tasks/freeplay-flow |
| D-2026-12-19-03 | 2026-12-19 | BGANIM 帧时长实测、WordNormal/HighQuality 区分与音符像素对齐 | 完成（SR09 BGANIM 121 帧 + WordNormal/HighQuality 各 10 帧 0 差异；离线基线更新） | specs/03、05、08、20、tasks/render-layers、roadmap |
| D-2026-12-20-01 | 2026-12-20 | 空按扣气槽规则：每扫描 lane 消费与 0x45208A Miss | 完成（反汇编+单测；SR09 75/75 hit、6597 帧状态 0 mismatch；`sr09_empty_press` 30 帧 0 差异） | specs/03、06、src/game、src/reader、src/cli、tools/analysis、roadmap |
| D-2026-12-20-02 | 2026-12-20 | 动态视觉全周期：BGANIM 切组门控、角色时钟、音符层序与 Kuchi 色键 | 完成（新增 sr09_cycle 225 / sr03_echar 172 / SR03 空歌词 WordNormal+HQ 各24 帧全 0 差异；20 个原版用例全过） | specs/05、20、src/render、src/reader、tools/analysis、roadmap |
| D-2026-12-20-03 | 2026-12-20 | 真实运行时时钟链：输入延迟、窗口量子、30/60/144 offset 与调试面板 | 完成（30/60/144 offset words 0 差；输入→判定中位15ms；实时面板 submitted/audible/buffer/jitter/last-judgment；FIXED60 复核） | specs/04、tasks/clock-chain、src/audio、src/reader、tools/analysis、roadmap |
| D-2026-12-20-04 | 2026-12-20 | MusicTimingMode WAVE/TIMER、采样 Play 调用点与输出延迟边界 | 完成（默认 WAVE/可选 TIMER 开关+单测；三处 0x451310 调用点定位；回环无信号明确记录） | specs/04、17、tasks/clock-chain、src/game、src/reader、tools/analysis、roadmap |
| D-2026-12-20-05 | 2026-12-20 | AVG 水波/Halo/雪/雨归属、歌词长句/多行/淡入淡出与菜单按钮文字 | 完成（AVG/TStageUnit 归属闭合；歌词内嵌逗号解析修复+单测、多行/淡入淡出 N/A；菜单文字烘焙贴图 0 差异；20 原版像素用例全过） | specs/02、05、09、17、18、tasks/clock-chain、tasks/freeplay-flow、src/core、tests、roadmap |
| D-2026-12-20-06 | 2026-12-20 | 训练器/FIXED60 非交互自检与 30/60/144 组合矩阵 | 完成（--loop-a/--loop-b/--max-loops；trainer_selftest 12 组合 OK；sraudio_test；14 单测全过） | specs/04、tasks/clock-chain、src/reader、src/audio、tests、tools/analysis、roadmap |
| D-2026-12-20-07 | 2026-12-20 | 合并为单一 srplayer（Title/Select + Reader 同进程） | 完成（唯一游戏可执行 srplayer；删除 CreateProcess；player_selftest + 全量 fixture/原版像素回归通过） | CMakeLists、src/app、src/reader、tools/analysis、README、specs/00、09、roadmap |
| D-2026-12-20-08 | 2026-12-20 | 开场左上角「♪ 曲名」归属：烘焙在 `songbg_xx.png` | 完成（原版 Song.pak 四语言资源含文字；克隆 ROI 与原图 0 差异；无需运行时文本层） | specs/05、tasks/render-layers、roadmap、evidence/logs |
| D-2026-12-20-09 | 2026-12-20 | 原版 Option / ConfigMenu UI、配置持久化与 Reader 启动接入 | 完成（CfgBack/CfgParts 控件逐像素对齐原版截屏；srconfig_test/15 测试/player_selftest/全套 fixture 通过） | specs/05、09、21、tasks/freeplay-flow、roadmap、src/app、src/ui、src/import、tools |
| D-2026-12-20-10 | 2026-12-20 | 非 US 键盘布局：原版扫描码→lane 与复刻 SDL scancode 对齐 | 完成（0x670A10 表=0,1,2,3,8,9,4,5,6,7；DIK 三行偏移；SDL scancode 物理映射一致，无需改码） | specs/06、18、roadmap |
| D-2026-12-20-11 | 2026-12-20 | C8 菜单按钮状态帧、AnimeWait 与 Cursor 帧时序 | 完成（Title 0/1/2、SSel 6帧组 0/1..3/4/5、Exit 4帧；未选中 255；菜单光标恒 frame0；单测/fixture OK） | specs/09、18、roadmap、evidence/logs、src/app、src/ui、src/import、tools |
| D-2026-12-20-12 | 2026-12-20 | 原版像素回归并行化（--jobs）与 20 用例全量复核 | 完成（jobs=4 118.6s；20 原版捕获 diff_pixels=0 max<=2；离线 A/B=0） | tools/analysis、tasks/render-layers、roadmap、evidence/logs |
| D-2026-12-20-13 | 2026-12-20 | 时钟链尾项：多键/和弦队列、气槽 7 帧爆闪与分数数字复核 | 完成（新增同扫描重复 lane fixture；11 smoke 用例 0 失败；静态/像素复核闭合） | specs/03、18、20、tasks/clock-chain、roadmap、tools/analysis、evidence/logs |
| D-2026-12-20-14 | 2026-12-20 | 菜单截图回归（Title/SongSelect/Option）与语言/坐标修正 | 完成（--menu-shot 钩子；6 菜单状态 <=2、Option 仅 swatch<=10；menu_pixel_verify 接入 --pixel-original） | specs/09、18、tasks/render-layers、roadmap、src/app、src/import、tools、evidence/logs |
| D-2026-12-20-15 | 2026-12-20 | P2 范围收口：回放对比、菜单渲染后端与窗口生命周期 | 完成（B4 flow_compare 闭合；菜单 GL/单窗口复用按范围延后；roadmap 清理） | specs/09、tasks/clock-chain、roadmap |
| D-2026-12-20-16 | 2026-12-20 | Option 出厂默认值、CfgMesBox 预览与滑块公式修正 | 完成（无 SR.ini 原版重跑；fresh/saved Option 截屏 swatch max=1；srconfig/menu_pixel 全过） | specs/09、21、tasks/freeplay-flow、roadmap、src/app、src/ui、src/import、tools |
| D-2026-12-20-17 | 2026-12-20 | GL/SDL 后端一致性、default UI 菜单基线与 C8 扫光逐 tick 边界 | 完成（SDL/GL 6 用例 max=1；default UI 菜单 SHA-256 基线入库；srconfig 边界/回归全过） | specs/03、05、09、18、21、tasks/render-layers、roadmap、src/render、src/reader、tools |
| D-2026-12-20-18 | 2026-12-20 | 单窗口连续应用与菜单 GL 后端（双后端 `--renderer sdl\|gl`） | 完成（AppSession 复用唯一窗口/后端/ImGui；菜单/Reader 双后端像素 ≤2/max=1；连续应用 trace 一次 create/destroy；全套回归通过） | specs/05、09、18、21、tasks/render-layers、roadmap、README、src/app、src/reader、src/render、tools |
| D-2026-12-20-19 | 2026-12-20 | 菜单交互修正：单击触发、系统光标隐藏与 EXIT 返回主菜单 | 完成（ImGui NoMouseCursorChange；Title 单击；Select EXIT→Title；双后端 trace/点击回归通过） | specs/09、18、21、tasks/render-layers、roadmap、src/app、tools |
| D-2026-12-20-20 | 2026-12-20 | 完整 UI 解包、layout.json 与 default UI 语义对齐 | 完成（srimport --ui 输出 textures+ui.json+layout.json；default 生成器可复现提交包；ui_pack_verify 语义校验通过） | specs/09、tasks/render-layers、roadmap、src/import、tools |
| D-2026-12-20-21 | 2026-12-20 | 乐曲完整解包与运行时去 PAK | 完成（srimport --song 全量提取 Song/Key/audio/raw+menu_art；srplayer 移除 --game/HyPack；song_import_verify 回归通过） | specs/08、09、21、schemas、tasks/render-layers、roadmap、src/app、src/import、tools |
| D-2026-12-21-01 | 2026-12-21 | ImGui 降级为可选叠层：游戏本体脱离 ImGui | 完成（SDL 菜单输入 + Canvas TextRenderer 回退；`--no-imgui` 无 imgui.init 完成菜单/Reader/训练循环；全套回归通过） | specs/09、18、21、tasks/render-layers、roadmap、README、GETTING_STARTED、src/app、src/reader、src/render、tools |
| D-2026-12-21-02 | 2026-12-21 | 非 Windows 跨平台文字回退（stb_truetype） | 完成（TextRenderer 非 Windows stb 路径、字体候选/SR_FONT/--font、SR_TEXT_RENDERER=stb 验证；回归通过） | specs/09、21、tasks/render-layers、roadmap、README、src/render、CMake、tools |
| D-2026-12-21-03 | 2026-12-21 | SDL2 vs DirectInput 键盘延时/行为探针（Interception） | 完成（spin/30/60/144Hz 分布、A+S 和弦、30 键 sweep；两路径延时同量级、顺序/映射一致） | specs/04、06、tasks/clock-chain、roadmap、tools/win32/input、tools/analysis |
| D-2026-12-23-01 | 2026-12-23 | Option 行为接线：派生难度可用性、Free Play 音量与窗口模式 | 完成（hard-only 派生 Normal/Easy 进入菜单/PLAY；Main→歌曲、Key→样本增益并统一配置优先级；Window/Full 真实 SDL 切换；ADV/无声源项仅保存；全套回归通过） | specs/03、06、08、21、tasks/freeplay-flow、roadmap、src/app、src/reader、tests、tools |
| D-2026-12-23-02 | 2026-12-23 | Title 菜单悬停焦点修正（鼠标离开清空高亮、点击/返回不残留） | 完成（`TitleFocusState` 纯状态机；悬停离开/点击/模式返回清空高亮，仅键盘 Up/Down 保留焦点；单测/菜单像素/连续应用/全套回归通过） | specs/09、18、tasks/freeplay-flow、roadmap、src/app、tests |
| D-2026-12-23-03 | 2026-12-23 | Free Play 开始 Swirl / 退出 Windmill 全屏遮罩过场 | 完成（入口 style 0x14 Swirl 黑底揭示 Reader；退出 style 0x1B Windmill 从最终关闭幕布帧揭示 Song Select；32×30Hz tick 阈值叠加；default 自有公式 PNG + local original BMP；SDL/GL/`--no-imgui` 单窗口动态验证，全套回归通过） | specs/09、18、20、21、tasks/freeplay-flow、roadmap、src/render、src/app、src/reader、src/ui、src/import、tests、tools |
| D-2026-12-23-04 | 2026-12-23 | Free Play 加载卡（Now Loading）与 Title↔Song Select 往返过场 | 完成（原版 Wait.BMP 顶部 240×72 卡在黑底 (1024,632)，线性 crossfade 32/16 tick + 黑场 + Windmill/Swirl；Song Select→Reader 同样先经过 Wait 卡；default 自绘 240×72 PNG + local original Wait.BMP；menu_transition_verify SDL/GL 三路径与全套回归通过） | specs/09、18、20、21、tasks/freeplay-flow、roadmap、src/render、src/app、src/ui、src/import、tests、tools |
| D-2026-12-23-05 | 2026-12-23 | Title 菜单按下绿色特效动态复刻 | 完成（原版动态捕获确认按下持续 frame2 绿色、移出仍保持、同项松开触发/别处松开取消；TitlePressState 状态机、SDL down/up 事件接线、srconfig 单测、menu_transition title_press_hold 双后端、像素与全套回归通过） | specs/09、18、21、tasks/freeplay-flow、roadmap、src/app、tests、tools |
| D-2026-12-24-01 | 2026-12-24 | Demo 音频 EOF 卡死修复 | 完成（demo song.wav 8s→12s 覆盖谱面；Reader 音频模式以音频流时长为准并加 EOF 不重播防护；真实音频 flow 正常 Play→Track3→Fade→Done result 0；demo_audio_verify 接入回归） | specs/21、tasks/freeplay-flow、roadmap、src/reader、data/songs/demo、tools/analysis |
| D-2026-12-24-02 | 2026-12-24 | 全屏/放大呈现双线性过滤 | 完成（输出尺寸≠1280×720 时 SDL 纹理含歌词 overlay 切 linear、GL 歌词 overlay 放大切 GL_LINEAR；1:1 保持 nearest；`--window-size` 钩子与 `window.scale` trace；fullscreen_scale_verify 接入回归；全套通过） | specs/17、21、tasks/freeplay-flow、roadmap、src/app、src/reader、src/render、tools/analysis |
| D-2026-12-24-03 | 2026-12-24 | 原版全屏机制动态确认与放大对比评估 | 完成（hook 增加 D3D9 Reset 日志；实测原版 Full Reset(Windowed=0) 切 1280×720 显示模式、桌面/窗口 1280×720 无边框 topmost、终显缩放由 GPU/显示器完成不可软件截屏；算法对比 nearest/bilinear/bicubic/lanczos，决定保留 clone 桌面全屏+双线性） | specs/17、21、tasks/freeplay-flow、roadmap、tools/win32、tools/analysis |
| D-2026-12-24-04 | 2026-12-24 | 软缩放滤镜管线与性能评估 | 完成（GL 1280×720 FBO + 后缩放 shader：bilinear/sharp/fsr1/bicubic；`--scale-filter`/`--scale-bench`；Iris Xe 1080p bilinear 2.87ms、sharp 3.02ms、fsr1 5.86ms、bicubic 5.97ms；默认 bilinear，滤镜可选；全套回归通过） | specs/17、21、tasks/freeplay-flow、roadmap、README、src/app、src/reader、src/render、tools/analysis |
| D-2026-12-24-05 | 2026-12-24 | C++ 视觉演奏器移植与闭环基线 | 完成（`tools/vision` 独立 C++ 子工程，LibTorch/模型/Interception 外部可配置；客户区 ROI 与 srplay 合成坐标对齐；原版/clone 闭环 SR01 复测，`play_ofs_px=10` 基线；修复 clone legacy delta0 帧丢失真实按键；基线 JSON 与 check；16 测试与 fixture --pixel 全过） | specs/07、tools/vision、tools/analysis/srvision_verify.py、src/reader、README、roadmap |
| D-2026-12-24-06 | 2026-12-24 | 全 SR 曲目闭环矩阵与跨曲目 profile 分析 | 完成（11 个可玩槽位全部导入并整曲测试；单触发线 + QPC 定时注入 + 三套跨曲目 profile；v2 矩阵 original 10/11 曲全 Perfect/1 Great，clone_original 9/11/2 Great，clone_precise 5/11/13 Great，0 Miss；无单 profile 全 11 曲 0 Great，已完成失败归因，不按曲目调参） | specs/07、tools/vision、tools/analysis/srvision_matrix.py、docs/devlog、README、roadmap |
| D-2026-12-24-07 | 2026-12-24 | 多时钟时序模型、抖动仿真与实测对拍 | 完成（specs/22 多时钟事件图 + 全部抖动来源 + 最优/平均/最差；`srvision_timing_sim.py` 抖动 sweep/敏感度/对拍；标称 precise 99.58% Perfect/0.424% Great vs 实测 99.59/0.413，legacy 99.93/0.067 vs 99.94/0.064，original 100/0.004 vs 99.97/0.032；结论：窗口容差解释 legacy 更稳，precise 无窗口最敏感） | specs/22、specs/07、tools/analysis、docs/evidence、src/reader日志列、roadmap |
| D-2026-12-24-08 | 2026-12-24 | 原版/legacy 统一判定模型修正 | 完成（supersedes D-07 原版 26ms 有效阈值/cached 窗口口径；统一 30/40ms 窗口 + 13.333ms 阈值，original bias6.1/legacy6.3 + cached-now 滞后6.1；重跑仿真：nominal original 99.94/0.057、legacy 99.93/0.067；scale2 original 98.52 vs legacy 98.37；撤回“原版明显更稳”结论） | specs/22、specs/07、tools/analysis、docs/evidence、docs/devlog、roadmap |
| D-2026-12-24-09 | 2026-12-24 | precise 时间戳映射测量与 audio-trigger 仿真 | 完成（live trace 增加 event_ts/handle_now/anchor/raw_words/handle_qpc 测试列；实测 SDL timestamp≈事件泵时刻、handle delay 1.5–16.3ms std4.7ms、anchor 刷新导致 clamp；旧锚点外推实验未降抖已回退；audio-trigger 仿真表明理想 σ≤2–3ms 可全 Perfect、外部当前映射 444-note 全 Perfect 仅~78%） | specs/22、specs/07、tools/analysis、docs/evidence、src/reader日志列、roadmap |
| D-2026-12-24-10 | 2026-12-24 | precise 高频输入时间戳与音频回调锚点 | 完成（默认 precise 启用 1kHz Win32 QPC 输入 poll + AudioClock 回调 cursor/steady_clock 锚点；检测延迟 1.17ms/std0.59ms；SR01 235/235 + SR08 310/310 全 Perfect（545/545，mean1.90/std3.46/max10.02ms）；`--no-precise-input-poll` 可回退；仿真新增 fixed precise 99.924% Perfect/约71% 444整曲全 Perfect） | specs/22、specs/07、src/reader、src/audio、tools/analysis、docs/evidence、docs/devlog、roadmap |
| D-2026-12-24-11 | 2026-12-24 | vision harness LastPresentTime 帧时钟 | 完成（`trigger.use_present_qpc` 默认 true，使用 DXGI LastPresentTime 做 tracker/due_qpc 时钟，非法回退 acquire；原版 acquire-present mean0.98/std1.65/max12.09ms、clone 0.10/0.11ms；原版整曲 SR01 235/235 Perfect（前 234/235），clone precise/original 短前缀全 Perfect；全矩阵未重跑） | tools/vision、profiles、specs/07、roadmap、docs/evidence、docs/devlog |
| D-2026-12-25-01 | 2026-12-25 | matrix_v3 precise 基线与长程动态调度负结果 | 完成（D-10/D-11 默认 clone_precise 全 11 曲 10/11 全 Perfect、3146/3147 Perfect/1 Great/0 Miss；长程动态重排 v4 3085/62G、v5 xFit+max_update8ms 3133/12G/2Miss，因掉帧/像素跳变退化已回退；保留静态 lead-19/horizon22；修复 verify focus IME `WM_INPUTLANGCHANGEREQUEST` 后 clone original 66/66） | specs/07、tools/analysis、tools/vision README、docs/evidence、docs/devlog、roadmap |
| D-2026-12-25-02 | 2026-12-25 | 全 profile matrix_v3 与 clone_original lead 实验 | 完成（matrix_v3：precise 10/11 3146/1G，original 10/11 3146/1G，clone_original 5/11 3129/17G/1M（宿主 SR08 掉帧15 vs 前2，多早按）；离线 lead 扫描 +12..16ms 看似 3145/1G，但实测 lead -36.7 全曲 3131/16G 且全部变晚向（跨扫描边界），回退保持 -22.7；官方 profile 不变） | specs/07、docs/evidence、docs/devlog、tools/vision README、roadmap |
| D-2026-12-25-03 | 2026-12-25 | clone BGA 纹理预热与 clone_original 稳定化 | 完成（根因 drawBackground 首次 TextureCache::get 同步 IMG_Load+GL上传；实现启动预热所有 BGPIC/BGANIM/角色 mouth，`--no-preload-bga` A/B，output `preload: ...ms`；SR08 掉帧15→1，全11曲掉帧71→6；profile lead -35.7 后 matrix_v7 clone_original 8/11 全 Perfect、3144/3147 Perfect、2 Great（晚向边界）/1 Miss；original 不变；precise matrix_v8 因宿主退化暂不作 clean baseline） | src/reader、tools/vision profile、specs/07、docs/evidence、docs/devlog、README、roadmap |
| D-2026-12-25-04 | 2026-12-25 | 掉帧续轨、late-commit 诊断与 clone_original horizon=30 | 完成（SR03 Miss 根因=50ms掉帧后旧nextX关联拆轨x0=56<60；最终仅在gap>1.5帧按经过时间OLS续轨，正常路径/旧OLS保留；稳健回归与fit_x实验因precise均值前移/早向尾部增多全部回退；日志加planned_due/late_commit/fit诊断，summary加late_commits；clone_original horizon 22→30；当前宿主时序退化，全矩阵待安静宿主复测） | tools/vision、tools/analysis、profiles、specs/07、specs/22、docs/evidence、docs/devlog、README、roadmap |
| D-2026-12-25-05 | 2026-12-25 | clean 误差分解与 h30+OLS fit_x 全 Perfect 突破 | 完成（重启 clean probe 恢复；恒等式 -offset=plan_err+key_err+poll_lat；precise h30+fit_x+lead-22 全矩阵 11/11曲、3147/3147 Perfect、std1.675/max5.82ms；original 11/11、3147/3147 Perfect；clone_original 有效 10/11、3146/3147、1G、0M、SR01 Great 为 legacy tick 相位0.3ms边界，SR06 失焦重跑444P；新增 error_budget 工具；fixture 主要套件通过，仅既有 menu_transition title_press_hold 与环境相关失败（未改 app/ui/reader）） | tools/vision/src、profiles、tests、tools/analysis、specs/07、specs/22、docs/evidence、docs/devlog、README |
| D-2026-12-25-06 | 2026-12-25 | 启动相位锁相/漂移诊断与可配置判定窗口 | 完成（clone `--start-phase-ms`/`--lock-start-phase` 一次性重锚定 heartbeat 到首个音频回调锚点；`--phase-trace` + phase_report 输出活跃漂移~-1.4..-1.95ppm/整首-0.3ms、delta 直方图、扫描窗口；SR01 SR10 phase 扫描全 Perfect，precise 默认锁相 SR01/SR10 全 Perfect，全矩阵10/11全P+SR06一次宿主39ms stall致1G/1M重跑444P；judge窗口阈值/scan pad CLI可配置默认不变+单测；lead_sweep工具+SR05 pilot：-25/-35两target全P，-45 clone_orig 36G vs orig 25G） | src/reader、src/game、tests、tools/analysis、specs/07、docs/evidence、docs/devlog、README |
| D-2026-12-26-01 | 2026-12-26 | 同版本三 profile 全册全 Perfect 与性能口径 stall 审计 | 完成（clone_original phase -10 全11曲3147/3147 P 0G/M/late0，13非致命gap含崩溃恢复SR01-03/SR04-12；clone_precise 默认锁相0 全11曲3147/3147 P mean+0.608/std1.694/minmargin5.68ms；original 全11曲3147/3147 P mean-4.533/std10.132/35gap，SR07启动崩溃后重试；总9441/9441；stall审计改性能口径仅影响Perfect才重试；新增 matrix phase arg、stall_audit、clean_matrix；SR05细化sweep：clone_orig phase-10 -40/45/50=1G/58G/122G，原版=0G/25G/84G） | tools/analysis、docs/evidence、docs/devlog、specs/07、README |
| D-2026-12-26-02 | 2026-12-26 | 修复 reader ImGui Gauge 控件 ID 冲突 | 完成（PlotLines 与 SliderInt 同标签 Gauge 导致 2 visible items conflicting ID；分别改为唯一 ID `Gauge curve##gauge_curve` / `Gauge##gauge_slider`；srplayer Release 构建通过） | src/reader、docs/devlog、INDEX |
| D-2026-12-26-03 | 2026-12-26 | UI pack 下拉重名去重 | 完成（assets/ui/original 与旧残留 build/ui/original 同名导致下拉两个 original；reader 按目录名去重并优先当前 uiPack.root/靠前根目录，跳过项记 stderr；删除旧 build/ui/original；srplayer Release 构建通过） | src/reader、docs/devlog、INDEX |
| D-2026-12-26-04 | 2026-12-26 | 统一 srplayer_ 启动/配置/构建脚本与 srplayer.env | 完成（srplayer.env.example 默认模板 + 本地 srplayer.env；srplayer_common/start/config/build .ps1 + .bat 薄入口；Quick 9项/Full 36项逐项当前值+默认值+校验；reader 参数自动 --reader-arg 包装，空值不传；LAYOUT=auto 兼容开发 build-cmake 与发布平坦 exe；UI original 自动导入且 GAME_DIR 缺失交互询问一次并写回 env；删除旧 start/build bat；dry-run/list/config/build/发布布局实测通过） | 根目录脚本、README、.gitignore、docs/devlog、INDEX |
| D-2026-12-26-05 | 2026-12-26 | srplayer_release 构建与发布打包脚本 | 完成（srplayer_release.ps1/.bat：默认构建后清空并重建 RELEASE_DIR=release，复制 7 正式工具 exe+SDL2 DLL+assets/ui/default+启动/配置脚本+env.example，不复制本地 env/original/测试/lib；拒绝清空仓库根/盘符根/工程目录；--no-build 重打包清理旧文件；release 目录实跑 --list 成功；.gitignore 加 release/；schema新增RELEASE_DIR） | 根目录脚本、srplayer.env.example、srplayer_common.ps1、README、.gitignore、docs/devlog、INDEX |
| D-2026-12-26-06 | 2026-12-26 | 歌曲导入脚本、release 带 demo 曲目与空歌曲提示 | 完成（新增 srplayer_import_songs.ps1/.bat：--list/--all/--songs/--force/--language/--no-prompt，读取 GAME_DIR/SONGS_DIR/SRIMPORT_EXE 并复用 GAME_DIR 询问写回，跳过已有包/清理不完整及 --force 目录，末尾 srplayer --list 验证；release 增加复制 data/songs/demo 与 import_songs 脚本；srplayer_start 空歌曲目录中文提示；实测 --list/导入SR02/跳过/错误曲目/临时发布包demo与脚本通过） | srplayer_import_songs.*、srplayer_release.ps1、srplayer_start.ps1、README、docs/devlog、INDEX |
| D-2026-12-26-07 | 2026-12-26 | srplayer_import_songs 无参数交互菜单 | 完成（无参数进入交互：先解析/询问并写回缺失 GAME_DIR，显示带编号曲目状态与本地 demo，菜单 1导入全部未导入/2选择导入/3强制重导/4改GAME_DIR/5改SONGS_DIR/0退出，操作后刷新；带参数非交互不变；管道输入实测选择导入SR02、改写GAME_DIR/SONGS_DIR写回env、发布目录首次询问GAME_DIR，语法/常规--list通过） | srplayer_import_songs.ps1、README、docs/devlog、INDEX |
| D-2026-12-26-08 | 2026-12-26 | Release 源对比/SR10 clone 复测；时序文档更新与 Vision 修正摘要 | 完成（Steam 源 UI 41/41 相同；songs 每曲+21 ko/ru/vi文件、zh/cn译文更新、SR10 hard少1音符255→254；clone_original/precise 在 release SR10 254notes 均254/254 Perfect audit clean，min margin3.68/8.14ms；specs22 最终口径/最终clean9441/lock/lead sweep、03 修正空按与10ms窗口误记、17/18/04过时项闭合；新增 timing-model.mmd/.svg 多时钟图、specs/23 核心音游机制详解、specs/24 vision验证修正摘要；render_diagrams自动枚举并重渲染7图；新增 evidence/devlog） | docs/specs、docs/diagrams、docs/evidence、docs/devlog、docs/README、tools/docs、tools/vision/README |
| D-2026-12-26-09 | 2026-12-26 | 曲目理论最高分文档与计算脚本 | 完成（新增 tools/analysis/srplayer_max_score.py：按 chart/rhythm_judge 规则模拟 lane/Auto/Perfect streak/满槽+96/gauge，输出每曲 Hard/Normal/Easy 理论最高分、Easy 手动/Auto、bonus 次数；新增 specs/25-theoretical-max-score.md，含公式/表/校验/Release源对比；脚本 Hard 最高分与 clone_original 全Perfect 实际 score 11/11 一致；Release SR10 254notes 74350/62628 对应实测 74350；docs README/23/formulas/devlog INDEX 更新） | tools/analysis、docs/specs、docs/reference、docs/README、docs/devlog、INDEX |
| D-2026-12-26-10 | 2026-12-26 | 界面名称 Reader → Trainer | 完成（窗口标题/ImGui 面板/菜单状态 `trainer exited`/帮助与 README/GETTING_STARTED 更新；新增 `--trainer-arg`，旧 `--reader-arg` 保留兼容别名；srplayer_start 改传新参数；内部文件名/符号与 `scene.enter reader` 保留；player_selftest 覆盖新旧参数与缺失值，continuous_app_verify 更新状态断言） | src/app、src/reader、tools/analysis、srplayer_start.ps1、srplayer_common.ps1、srplayer.env.example、README、docs/GETTING_STARTED、docs/specs/00-overview、tools/vision/README |
| D-2026-12-26-11 | 2026-12-26 | 训练器面板显示理论最高分 | 完成（`RhythmJudge::load` 计算全曲全 Perfect 理论最高分并提供 `theoreticalMaxScore()`；Trainer 面板顶部 Flow 下方显示 `Theoretical max: N`，随难度切换更新；`rhythm_judge_test` 新增 10/40 notes、满槽 +96、39 Auto + 1 手动、Easy 边界 Auto 用例；README/specs/25 更新） | src/game、src/reader、tests、README、docs/specs/25、docs/devlog、INDEX |
| D-2026-12-26-12 | 2026-12-26 | 离线捕获模式与 1080p60 展示视频 | 完成（`srplayer --capture-script/--capture-video` 隐藏窗口真实 SDL+ImGui 逐帧捕获；脚本动作/自动命中/滚动高亮/鼠标提示；`render_trace_audio.py` 按 trace 离线混音；`tools/video/showcase/` 10 段 HTML 场景 + Playwright 帧渲染 + ffmpeg 合成；成片 2:46.5 1920×1080@60；16 C++ 测试/tracker/player/continuous/trainer 自检通过，fixture --pixel 仅既有 menu_transition title_press_hold 环境失败；全量 11 曲×3 profile Vision clean matrix 为后续长时验证） | src/reader、src/app、tools/video、tools/analysis、docs/devlog、INDEX |
| D-2026-12-26-13 | 2026-12-26 | 视频后全量回归与 clone_original lead 微调 | 完成（旧 profile lead -35.7 回归 clone_precise 11/11 3147/3147 通过、clone_original SR02 1G real_nonperfect 13.435ms；数据分析推荐提前 5~7ms；候选 lead -30.7 SR02 247P 8.22ms clean，-28.7 247P 10.05ms late1；采用 -30.7；SR04 一次 host_stall 后 clean；全册 clone_original 11/11 3147/3147 min margin0.431 SR06，original 11/11 3147/3147 gaps40，clone_precise 11/11 3147/3147 min margin6.553；合计 9441/9441；profile/specs/22,24,23,07/tools vision README 更新） | tools/vision/profiles、docs/specs、docs/evidence、docs/devlog、INDEX |
| D-2026-12-26-14 | 2026-12-26 | 成片音轨续接与 4:3 封面 | 完成（移除合成 pad；build_showcase_audio.py 用 SR01 原曲：0–17s 8.017→25.017，17–70.5s 实机音频，70.5s 起 34.317s 续播至结尾，0.3s 淡入/0.8 增益/最后 4.5s 淡出；音轨 remux 不重编码视频；新增 cover.html 1600×1200 封面，训练器第52帧底图+渐变描边艺术字标题，导出 PNG/JPG；README/INDEX 更新） | tools/video、docs/devlog、INDEX |
| D-2026-12-26-15 | 2026-12-26 | Vision 校验页原理框图 | 完成（section2e 新增 5 节点原理框图：SR/srplayer → DXGI 抓屏 → AI 推理 → 过线预测 → Interception 注入，回路显示按键回到 DirectInput/SDL 判定；标注 srvision_player 独立进程只看画面/不读内存；结果数字更新为最新回归；section2e 16→19s，总片长 166.5→169.5s，音频淡出改为相对片尾并重新 remux；重新渲染拼接成片 2:49.5） | tools/video、docs/devlog、INDEX |
| D-2026-12-27-01 | 2026-12-27 | 16:9 封面 | 完成（新增 cover_16x9.html 1920×1080 全幅训练器画面 + 渐变描边艺术字 + 右侧三行要点；导出 out/video/cover_16x9.png/.jpg；README 更新） | tools/video、docs/devlog、INDEX |
| D-2026-12-27-02 | 2026-12-27 | 清理 out 与 build，归档本地快照 | 完成（out 有价值内容移入 archive/out-archive：video 精简归档、fixtures/traces/menu 参考图、20 个原版像素抓帧、关键日志、other-logs.zip、srv-vision-runs.zip；新增 out_paths.py 优先 out 缺失回退 archive，fixture/menu/audio 脚本接入并支持 --archive；render_frames 自动补齐 assets；删除整个 out 与旧 build/build-win32/build-input-probe/build-cmake/import） | tools/analysis、tools/video、docs/devlog、INDEX |
| D-2026-12-27-03 | 2026-12-27 | game-run 原始帧与冷日志 7z 压缩 | 完成（20 个 case 各打包 7z LZMA2 mx=5 + manifest，3933.8→189.5 MB；热日志/other-logs.zip 保持明文；out_paths.py 新增 ensure_from_7z 按需解压到 out/game-run；fixture_pixel_verify/pixel_compare 接入；--original-case hit 从干净 out 自动解压通过；game-run 4.2GB→453MB） | tools/analysis、docs/devlog、INDEX |
| D-2026-12-27-04 | 2026-12-27 | 归档 Symphonic Rain 目录 hook 调试 raw | 完成（5577 个原版 hook 调试 raw 4365.5MB→archive/symphonic-rain-hook-dumps.7z 217MB，附 manifest；删除游戏目录 raw；song_import_verify/ui_pack_verify 通过） | archive、docs/devlog、INDEX |
| D-2026-12-27-05 | 2026-12-27 | 原版游戏目录移出仓库 | 完成（archive/Symphonic Rain 移至 D:\BaiduNetdiskDownload\gm\Symphonic Rain；out_paths.game_dir()/PowerShell Find-SrplayerGameDir 按 环境变量/上级 Symphonic Rain/旧 archive 回退；srplayer.env 与 example、config/import 提示、5 个 Python 工具、README 更新；验证通过） | tools/analysis、srplayer_*.ps1、README、docs/devlog、INDEX |
| D-2026-12-27-06 | 2026-12-27 | Python 工具从 srplayer.env 读 GAME_DIR | 完成（out_paths.game_dir() 增加 srplayer.env GAME_DIR 候选，顺序 环境变量→srplayer.env→上级 Symphonic Rain→旧 archive；README 更新；song_import_verify/ui_pack_verify 通过） | tools/analysis、README、docs/devlog、INDEX |
| D-2026-12-28-01 | 2026-12-28 | 导入 LinOuyang editor 曲目与随机背景 | 完成（srimport --editor-song 支持目录/zip；miniz zip 读取；Song/Key/Bg/最小 Song.ID 转换；BGPIC random→anime.json random_background；运行时随机背景视觉层+启动预加载 random_bg 不碰时序；schemas/specs/验证脚本更新；editor_import_verify/16 C++ 测试/pixel/player_selftest 通过） | src/import、src/cli、src/format、src/render、src/reader、src/third_party、schemas、docs/specs、tools/analysis、docs/devlog、INDEX |
| D-2026-12-28-02 | 2026-12-28 | 原版主循环唤醒源与 FPSMode 门控复核 | 完成（静态反汇编：+314 是 CreateMutexA 主循环 mutex/WaitForSingleObject+ReleaseMutex，不是事件；+8C 是 auto-reset 心跳事件，30Hz 0x41E43A + 两处状态切换 pulse；FULL/NOSYNC 无事件等待仅 [0x6C2190]==2 时 Sleep(1)；30/15 等 +8C 100ms，gate 30→frames>0、15→frames>1；specs/04/18/19、addresses、main-loop 图更新） | docs/specs、docs/diagrams、docs/reference、docs/devlog、INDEX |
| D-2026-12-28-03 | 2026-12-28 | 原版 FPSMode 强制 patch 实测（FULL/30/15） | 完成（SRHOOK_FPSMODE 强制写 form+9C；30FPS 29.84 step/s rawDelta≈1，15FPS 15.01 step/s rawDelta≈2；judge 窗口中位 FULL/30=40ms、15=70ms；61-note 偏移矩阵 FULL/30 均 P14/G27/gd20/M0，15 P28/G20/gd13/M0，15 更宽松但输入量化约 66.7ms；make_fixture_fps tick 精度修正；fpsmode_probe.py、specs/04/19、tools/win32 README） | tools/win32、tools/analysis、docs/specs、docs/devlog、INDEX |
| D-2026-12-28-04 | 2026-12-28 | flavors/win31 趣味移植骨架与首版 Win16 Player | 完成首版（flavors/ 约定；win31 Open Watcom Win16 NE 32KB 编译通过；sr-song/1 导入器 demo/SR01 验证；640x480 16c 输出/320x240 4bpp 画布+固定 16 色+抖动预览；waveOut 流式音频/静音回退；文档 01-10+art-log；单元测试 3/3、check_exe MZ/NE；VM Win3.1 冒烟待本地安装后执行） | flavors、docs/devlog、INDEX |
| D-2026-12-28-05 | 2026-12-28 | Win3.1 虚拟机首次实机冒烟与关键修复 | 完成（DOSBox-X + 英文 Win3.1 3.10.103 Standard VGA 640x480 16c；免换盘合并软盘安装；修复 16 位 int 溢出背景花屏、640x461 client 限制/清屏残留、HUD GAUGE；demo 标题/演奏/命中 P5 G5 score8500/结果/重试/退出、SR01 45s 标题+23 lane Play 通过；静音回退验证；声卡实际出声与 86Box 待验收） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-06 | 2026-12-28 | Win3.1 waveOut 音频实机验收与 PCMWAVEFORMAT 修复 | 完成（Creative SB20SND.DRV/SBFM.DRV/VSBPD.386 + DOSBox-X sb2；内置 sndblst2 无 wave 设备；修复 WAVEFORMAT->PCMWAVEFORMAT wBitsPerSample=8 的 WAVERR_BADFORMAT(32)；实测 devs=1 open_rc=0 streaming started，12s demo 跑完 Result；驱动配置文档/模板/run 脚本更新；86Box 与 SR01 45s 全程待后续） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-07 | 2026-12-28 | Win3.1 SR 特色画面重构（CG/横向曲谱/左侧面板） | 完成首版（4:3 适配：CG 320×150/面板 67×90/横向曲谱 253×90；原版 note/clef/lamp 像素化导入+清晰重绘 BOTTOM；anime.json CG 时间线/过渡；横向滚动 10 音高行；击键注音/gauge/score/clef/lamp 动态；demo fallback 与 SR01 原版 UI 实机通过；3/3 测试） | flavors/win31、docs/devlog、docs/devlog/art-log、INDEX |
| D-2026-12-28-08 | 2026-12-28 | Win3.1 16 色 CG 导入管线优化 | 完成（win31_cg_style.py：保边预模糊/面积缩放/cover-contain+focus/CIELAB 最近色/选择性 Bayer0.22 边缘保护/可选 none/ordered/FS；CLI 参数+per-image overrides；art-log 05、测试 3/3） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-09 | 2026-12-28 | Win3.1 每图 CG 参数预设、vector 重绘与本地筛选矩阵 | 完成（vector 模式平涂+众数清理+Sobel 轮廓；presets/SR01.json 按图调优；cg_matrix.py 生成 12 变体矩阵/HTML/参数；art-log 06、测试 4/4） | flavors/win31、docs/devlog、INDEX |

## 追加规则

1. 新任务使用 `YYYY-MM-DD-NN-short-title.md`。
2. 同一天多个任务按 `NN` 递增。
3. 已完成的记录不重写；发现错误时新增一条，标注 `supersedes: D-...`。
4. 每条记录完成后更新本表。
| D-2026-12-28-10 | 2026-12-28 | vector 去轮廓线对照与 raster_sel22 复判 | 完成（矩阵新增 vector_o0/sel18/sel26；观察确认 raster_sel22 保留朦胧渐变最佳；SR01 预设改回全 raster_sel22；art-log 07） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-11 | 2026-12-28 | Win3.1 全曲库与曲目选择界面 | 完成（LIBRARY.INI+SONGS/<ID>；build_library 导入 12 首完整曲目/全 CG/CARD.DAT；Player STATE_SELECT 曲目列表/卡片/CARD/元数据/切歌路径；check_library 0 errors 25.8MB；VM 实机 Title→Select→SR01 Play→ESC Select 通过；文档/art-log 更新） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-12 | 2026-12-28 | Win3.1 Note/HitLamp 重绘、字符描边与 GAUGE 等距 | 完成（12x26 手绘 note+黑轮廓；字母 8 邻域黑描边；12x14 两帧 hitlamp 始终显示；gauge big 5x@12px / small 10x@6px 等距对齐；全曲库重导 0 errors，4/4 测试，VM 实机通过） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-13 | 2026-12-28 | Win3.1 依赖归档 archive/win31_deps 与离线恢复 | 完成（移动 dosbox-x.zip/open-watcom 安装包/SB 驱动 zip；复制当前英文 Win3.1 7z；打包 local/win31/c 为 win31-c.7z；SHA256SUMS+README；restore_deps.ps1 离线恢复并验证 5 checksum/组件路径；extract_images 优先 archive；简中镜像不归档） | flavors/win31、docs/devlog、INDEX、archive/win31_deps |
| D-2026-12-28-14 | 2026-12-28 | Win3.1 无素材发布包与发布脚本 | 完成（release.ps1：NE 校验/白名单复制/禁止资源扫描/SHA256/可选 zip；payload README+import_library/import_song/run 脚本+DOSBox-X 模板；15 文件约 110KB；脱离仓库 demo 导入/校验/生成配置通过） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-15 | 2026-12-28 | Win3.1 worktree 迁移与主线 release 子目录 | 完成（out/archive/release/local Win3.1 数据迁入主线；srplayer_release 默认 release\mainline 且只清空该子目录；--no-build 验证 66 文件并保留 release\win31；删除已合并 worktree/branch port/win31） | 主线 scripts/env/README、docs/devlog、INDEX |
| D-2026-12-28-16 | 2026-12-28 | Win3.1 演示视频管线与总分溢出修复 | 完成（record_win31.py DOSBox-X DX-CAPTURE 实机录制+按键注入/日志反馈；10 张 480x1080 幻灯片；build_video.py 合成 1920x1080 60fps 3:45；235/235 命中 score 200200；score WORD->DWORD；恢复 build.ps1 纳入 git） | flavors/win31、docs/devlog、INDEX、.gitignore |
| D-2026-12-28-17 | 2026-12-28 | Win3.1 分数显示修正与 SR01 全 CG 矩阵 | 完成（draw_panel 按首个非零位高亮，200 中间 0 不再当暗色前导零；SR.EXE 40218B 同步 deploy/release；cg_matrix --max-seconds 0 生成 31 张 SR01 矩阵并打开 index.html；暂不重导 CG/不重录视频） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-18 | 2026-12-28 | Win3.1 录制鼠标移出画面与时间校准 | 完成（Program Manager 空白区定位 Win3.1 光标后宿主鼠标移出 DOSBox-X 窗口；播放前 1.5s/5.5s 发送 VK 0x30 探测键校准 guest timeGetTime 速率 + hit diff 反馈；45s 局部 52/52 命中，抽帧无居中指针；成片待 CG 确定后重录） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-19 | 2026-12-28 | Win3.1 CG 特殊图算法扩展与专项矩阵 | 完成（cg_style 新增 unsharp/adaptive edge/raster_outline/调色板权重与禁用色/FS 变体；cg_matrix --only --variants focus 生成 06/17/25/28/29/30 六图各 25 变体到 out/win31/cg-matrix-special；测试 4/4；预设/成片未改） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-20 | 2026-12-28 | SR01 单图预设更新与 28 暗红映射定位 | 完成（预设写入 06 sel22_ol / 17 fs65 / 25 contain_sel22 / 29 fs65 / 30 fs65；28 暗红定位为 palette 1 maroon 而非 9 red；新增 focus28 矩阵 18 变体 no19/no19_ol/no19_bright 等；待 28 定稿后重导与重录） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-21 | 2026-12-28 | SR01 最终预设、全风格留存与成片重录 | 完成（28 选 raster_fs65_ol_thin_gray；全部测试风格代码/参数与 focus/focus28 变体保留并记录 art-log 10；SR01 重导 31CG/0 errors 同步 deploy；幻灯片更新重录 235/235 P178 G57 Miss0 score217900，成片 3:46.13 53.8MB，无居中鼠标指针） | flavors/win31、docs/devlog、INDEX |
| D-2026-12-28-22 | 2026-12-28 | Win3.1 演示视频封面 | 完成（make_cover.py 从捕获--time 198 抽帧；生成 16:9 1920x1080 左右分栏封面与 4:3 1600x1200 全幅渐隐标题封面，PNG/JPG 输出 out/win31/video；文案仅标题与客观参数） | flavors/win31、docs/devlog、INDEX |
