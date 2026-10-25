# D-2026-10-25-16 KGO 剩余两点：0x3F 与 0x42B720

- 状态：完成（A 阶段收尾）
- 关联阶段：Phase 4 前置
- 关联规格：`specs/12-kgo-vm.md`
- 关联记录：D-2026-10-25-13、D-2026-10-25-15

## `0x3F`：释放/清理

handler `0x429910` 的动作：

```text
for 4 objects:
    obj = lookup(map, key)
    if (obj) {
        if (obj->owner == &temp) obj->owner = 0
        --obj->refcount
        if (obj->refcount < 1) erase(map, key)
    }
destroy one temp string   (cmp [ecx+0x14], 0x10; b/c call [0x63748C])
```

关键地址：

```text
0x47C4A0  映射查找
0x47C240  映射删除
0x47D910  释放节点
0x63748C  字符串析构（Borland RTL 导入）
```

它不 `Pop`、不 `Push`，即 `args=0 / repush=0`。之前标为 `semanticsUnknown` 是因为只看了 opcode 表，现在可以取消该标记。

语料里 0 次出现。

## `0x42B720`：背景过渡

`AVGFADE` / `AVGBGFADE` 都调用它，`ecx` 是 VM 上下文，参数 `arg` 是淡入淡出掩码。

```text
[0x6D56D4] = [0x6D56E0]      ; 当前背景 -> 上一张
[0x6D56D8] = [0x6D56E4]
[0x6D56CC] = [0x6D56D0]      ; 掩码（AVGBGFADE 写入）
[0x6D56DC] = [0x6D56E8]
if ([esi+2] == 0) {
    ecx = arg % 1000
    if ((ecx - 500) <= 0x7F) 置位 [0x6D0958] 的某一位
}
if ([esi+1] == 0) call 0x4375A0(arg)
[0x6D56EC] = 0
call 0x42B8B0()
[esi+0x74] = 1
```

读法：

- `0x6D56E0/E4/E8` 是当前背景状态，`0x6D56D4/D8/DC` 是过渡用的副本——交叉淡入需要保留上一张；
- `arg % 1000` 再与 `500` 比较，说明掩码里**编码了时长**（`[推测]`：`arg = 类型 * 1000 + 毫秒`）；
- `0x4375A0` 是真正启动过渡的函数，`0x42B8B0` 是收尾/置状态。

顺带看到的 `0x42B7D0` 是另一个封装：`arg==0 -> fade(0)`、`arg==1 -> fade(2)`、其它值 -> 只拷贝背景状态并调 `0x4377C0`。它和 `0x42B720` 不是同一个入口。

## 代码变更

- `kgo_opcode.cpp`：`0x3F` 去掉 `semanticsUnknown`，备注改为 teardown。

## 验证

```text
srkgo_test    ok
srkgo verify  185 脚本 / 258607 指令 / 0 错误 / Scene.tbl 228 匹配
```

## 遗留

- 掩码的编码规则（类型 + 时长）还没有从代码里完全解出；
- `0x4375A0` / `0x42B8B0` 的职责只按调用关系推断。
