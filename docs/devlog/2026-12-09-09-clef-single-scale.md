# D-2026-12-09-09 Clef 是单个最近邻缩放，不是分段绘制

- 状态：完成（更正 D-2026-12-09-04 的 clef 部分）
- supersedes: D-2026-12-09-04（“clef 是分段绘制”一节）
- 关联：`specs/05-rendering-and-layout.md`、`specs/17-mechanisms.md`
- 结论标记：`[实测]` 为反汇编/blit 直接证据

## 结论

Clef 的**视觉**是：

```text
单个 84x232 源图
  按等级公式算出的 width x height
  最近邻（point）缩放
  居中到 126x348 的 GClef 面板 (261,412)
```

不是“把 clef 拆成若干 38px 段分别缩放”。

`[261,412,126,38]` 是 **dirty band**（脏矩形带），不是视觉分段。

## 反汇编 `0x44EF10` `[实测]`

```text
0x44EF21  cmp [esi+0x21c],[esi+0x218]   ; 上次等级 == 当前等级 -> 不重绘
0x44EF33  eax=[esi+0x120]               ; GClef 对象
0x44EF3C  ecx=[eax+0x74]; eax=[eax+0x78]
0x44EF4A  call 0x4959F0                 ; 清空 GClef 面板缓冲
0x44EF4F  ecx=6-[esi+0x218]             ; delta = 6 - level
          edi=2*(63  - delta*42 /8)     ; width
          edx=2*(174 - delta*116/8)     ; height
0x44EFFB  call 0x416C80  (或 0x416D40)  ; 单次缩放 blit
0x44F03C  call 0x49A6A0                 ; 标脏/提交
0x44F041  [esi+0x21c] = [esi+0x218]     ; 记录已绘等级
```

`0x416C80`（8bpp）/ `0x416D40`（32bpp）都是 **最近邻 DDA 缩放**：

```text
0x416CD0  add edx,[ebp-0x18]
0x416CD3  mov cl,[edi]
0x416CD5  mov [ebx],cl
0x416CD7  cmp edx,esi
0x416CDB  inc edi          ; 源指针按步进前进
```

`0x6d0424 == 4` 时走 32bpp 版本，否则 8bpp 版本。

## blit 序列 `[实测]`

一次重绘（frame 1741）：

```text
[261,412,126,38,  src,5120] -> layer 0A855020   special=256
[261,412,126,308, src,5120] -> tex1  05880000   special=3902734592
```

动画中间帧会分成两条脏带（frame 1887）：

```text
[261,412,126,168, ...] -> tex1
[261,679,126, 41, ...] -> tex1     ; 679 = 412+168+99
```

中间那 99 行没有变化，所以不拷；这就是脏矩形优化。
h=308 只是 720-412=308 的**屏幕裁剪高度**，不是段数。

## 对 reader

reader 现在的“单张 clef.png(84x232) 按等级缩放、以 (324,586) 为中心”**方向是对的**。
需要保证：

- 缩放过滤 = **最近邻**（不是线性）；
- 锚点 = 面板中心 (324,586)，即 `topLeft = center - size/2`（整数截断）；
- 源图用 `ui/original/textures/clef.png`。

## 判定 → 等级 `[实测]`

`0x4521D8` 是判定结果到谱号等级的跳表：

```text
表项  [0x45208A, 0x45208A, 0x452102, 0x452174]
Good     -> 0x452093  [TMusicUnit+0x218] = 0   （缩到最小）
Miss     -> 0x452093  [TMusicUnit+0x218] = 0   （同 Good）
Great    -> 0x45210B  [TMusicUnit+0x218] = 4
Perfect  -> 0x45217D  [TMusicUnit+0x218] = 6   （最大）
```

所以“正确变大、错误缩小”是对的；Good 和 Miss 是同一档。
之后按每 4 个 30Hz tick 向 2（空闲尺寸）衰减。

## 工具

`HookedBlit` 新增 `clef.blit` 日志：凡 `x==261 && w==126 && 412<=y<760`
就记录 `a[]/idx/special/dest/pitch/caller`，用于看脏带序列。

## 仍未定

- 缩放后 clef 在 126x348 面板内的精确整数偏移（用 `0x416C80` 的
  src/dst 参数可继续解，但现有中心锚点已与录屏一致）；
- `0x6d0424` 的确切含义（决定 8bpp/32bpp 源）。
