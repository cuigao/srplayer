# D-2026-12-25-02 全 profile matrix_v3 基线与 clone_original lead 实验

- 状态：完成（保留官方 profile `lead_ms=-22.7`；clone_original lead
  `-36.7` 实验未整体改善，已回退；D-10/D-11 代码不变）
- 关联：`docs/evidence/logs/2026-12-25-matrix-v3-full-and-clone-original-lead.txt`
- 上游：`D-2026-12-25-01`（precise matrix_v3 与动态调度负结果）

## 1. 全 profile matrix_v3 结果（D-10/D-11 后）

| profile | 全 Perfect 曲目 | Perfect/3147 | Great | Miss | 说明 |
|---|---:|---:|---:|---:|---|
| clone precise | 10/11 | 3146 | 1 | 0 | SR10 +21.85ms 早按 |
| original | 10/11 | 3146 | 1 | 0 | SR08 -35.7ms 晚向缓存 delta / dist 2270 |
| clone original | 5/11 | 3129 | 17 | 1 | 多为 +15..+22ms 早按；SR09 1 Miss |

- clone original 本轮的宿主捕获抖动明显高于 matrix_v2：SR08 整曲有
  15 帧 `dt>25ms`（matrix_v2 同路径仅 2 帧）；17 个 Great 中多数是早按，
  说明是掉帧/30Hz 视觉相位把 key 推到 ±13.3ms 早侧边界之外，而非 D-10/D-11
  引入的固定偏移。
- original 维持 10/11、1 Great（异常曲目随机漂移），没有回归也没有净提升。

## 2. clone_original lead 偏移实验

### 离线扫描

用 `matrix_v3_legacy/clone_original` 的实测 note/window 数据做固定 profile
线性 lead 扫描：

| 统一后移 | Perfect | Great | Miss |
|---:|---:|---:|---:|
| 0ms | 3129 | 17 | 1 |
| +8ms | 3141 | 5 | 1 |
| +12/+14/+16ms | 3145 | 1 | 1 |
| +18ms | 3137 | 9 | 1 |

但实际执行 `lead_ms=-22.7-14=-36.7` 后：

- 单曲 SR08：310/310 Perfect（mean raw -26.08ms）；
- 全 11 曲 `matrix_v4_clone_original`：**3131 Perfect / 16 Great / 0 Miss，
  5/11 曲全 Perfect**；
- 16 个 Great 全部变成**晚向**（-43..-66ms），原因是 lead 后移使一批
  key 跨过 SDL pending → delta-tick 扫描边界，被额外延迟约一帧
  （实测均值后移约 15ms，但 30ms 窗口 +13.3ms 晚侧极限在 -43ms 被越过）；
- 与官方 -22.7 的 17 Great 基本持平（无全局改善），且把早向尾部换成晚向
  尾部。因此不保留该调整，官方 `srvision_clone_original.json` 保持
  `lead_ms=-22.7`。

后续若继续优化 clone_original：需要从 **降低宿主捕获掉帧/30Hz 视觉相位
抖动** 或 **识别并补偿跨扫描边界** 入手，仅移动固定 `lead_ms` 无法同时
压住早/晚两侧尾部。

## 3. 验证

- 矩阵顺次运行，无并发负载；所有 run.json/vision.jsonl/live judge CSV
  保存在 `out/srv/matrix_v3_precise`、`out/srv/matrix_v3_legacy`、
  `out/srv/matrix_v4_clone_original`（gitignored）；
- 官方 profile 与代码未改动；工作树仅文档/证据新增。
