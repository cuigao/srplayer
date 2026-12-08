# D-2026-12-09-11 动态确认：气槽归零不失败、Auto 不加分

- 状态：完成（用户动态确认 + 静态佐证）
- 关联：`specs/03-rhythm-rules.md`、`specs/06-difficulty-and-input.md`、
  `reference/addresses.md`、D-2026-10-19-10、D-2026-12-09-10

## 气槽归零不失败

用户实测：气槽降到 0 后不会立即失败，可以继续打。

静态佐证 `0x44EB5C`：

```text
0x44EB5F  call 0x452410        ; 曲子是否结束
0x44EB64  test al,al
0x44EB66  je   0x44EE7C        ; 未结束 -> 继续
0x44EB6C  cmp [esi+0x2D58],0x28 (40)
0x44EB73  jl  0x44EB84         ; <40 -> FAILED 分支
0x44EB75  [esi+0x138] = 5      ; >=40 -> CLEAR
```

也就是说气槽只在**曲末**参与 `>= 40` 的通过判定；游戏过程中没有
“gauge==0 立即失败”的检查。

字段：`TMusicUnit+0x2D58` 是气槽（0..59），不是 Perfect 连击；
`+0x2D5C` 分数；`+0x2D60` Perfect 连击。

## Auto 不加分

用户实测：Auto 音符不加分。

静态佐证：音符扫描里 `0x451A46` 检查 `Note+0x14`（auto）：

```text
0x451A46  cmp byte ptr [edi+0x14],0
0x451A49  je  0x451A8B          ; 非 auto 才进入 grade/score 分支
```

auto 音符走另一条路径：播放样本、气槽 +1，但**不进入** `0x451BD4` 的
分级，也不进入 `0x452000` 的 score/streak/clef 分支。

## 结果

`specs/03` 的两条“待实测”已改为“已确认”；`specs/06` 的 Auto 描述保持
一致。训练器侧无需再为这两项留动态验证。
