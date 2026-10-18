# D-2026-10-19-04 双音符/和弦渲染验证

- 状态：完成
- 关联阶段：Phase 3
- 关联规格：`specs/05-rendering-and-layout.md`
- 关联记录：D-2026-10-19-02

## 目标

确认同一 tick 的多个音符（和弦）是否能同时正确绘制，尤其是 Hard 的
30 键 lane 与 10 行音符几何的映射。

## 检查

SR03 Hard 谱面：

```text
notes: 276
ticks with >1 note: 29
```

第一个和弦：

```text
tick 1663198
time 18.857120
keys p + q
```

## 渲染

命令：

```powershell
srreader --song <SR03_PACKAGE> --ui <ORIGINAL_UI_PACK> `
  --language zh --time 18.8572 --clef 2 --score 0 --gauge 20 `
  --screenshot out/reader_sr03_chord.bmp
```

结果：

- P 和 Q 同时绘制在判定线附近；
- 两者 x 相同、y 不同，没有互相覆盖；
- `p` lane 17：几何 index 7，字母 P；
- `q` lane 10：几何 index 0，字母 Q；
- 同一时刻后续的 D/G/H 也正常显示；
- hit lamp 因和弦在 `±0x498` words 内而点亮。

## 结论

当前渲染循环对每一行谱面独立绘制，不合并同 tick 音符，因此和弦本身不需要特殊分支。
关键是：

```text
音符几何 index = lane % 10
字母 cell      = lane
```

这条规则同时适用于普通音符和和弦。

## 未决

- 同 tick 多音符的判定/分数/气槽逻辑尚未接入；
- 同一 lane 上的极端重叠（当前 SR03 和弦未出现）仍需后续测试；
- 和弦的 hit lamp 只按“任一音符在窗口内”点亮，符合当前二进制结论。

## 证据

- `evidence/logs/2026-10-19-chord-render.txt`
- `out/reader_sr03_chord.bmp`（本地生成，不提交）
