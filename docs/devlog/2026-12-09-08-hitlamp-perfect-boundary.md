# D-2026-12-09-08 HitLamp 触发窗口就是 Perfect 判定边界

- 状态：完成（静态确认）
- 关联：`specs/03-rhythm-rules.md`、`specs/05-rendering-and-layout.md`、
  `reference/addresses.md`、D-2026-10-19-02

## 结论

HitLamp 的 `<= 0x498` **不是独立的动画常量**，它就是 **Perfect 判定窗口**：

```text
0x498 = 1176 words = 13.33 ms   ->  Perfect: ad <= 1176
```

同一个音符更新函数里还用了 `0x24c0`：

```text
0x24c0 = 9408 words = 106.67 ms ->  Good: ad <= 9408（可判定/自动 Miss 边界）
```

所以：

- 灯亮 = **现在有音符落在 Perfect 窗口内**；
- 灯亮 **不等于** “音符可判定”（可判定到 Good 窗口为止）；
- 灯灭后计数器从 3 递减，是 30Hz tick 下的最小可见时长（约 99.9ms），
  避免 26.7ms 的 Perfect 窗口在 30Hz 下被漏掉。

## 反汇编 `[实测]`

`0x4519E2` 起先在循环里算“音符时间与当前时间的距离”：

```text
0x4519E2  mov eax,[edi]            ; note time_words
0x4519E4  mov ebx,[esi+0x1b38]     ; current lo
0x4519EE  cmp eax,ebx
0x4519F0  ja  0x4519F7
0x4519F2  sub ebx,eax              ; ebx = lo - note
0x4519F4  inc ebx                  ; +1
0x4519F7  cmp eax,ecx              ; current hi
0x4519FB  mov ebx,eax
0x4519FD  sub ebx,ecx
0x451A03  cmp [edi+8],0            ; valid keyed note
0x451A09  cmp ebx,0x498            ; Perfect window
0x451A0F  jg  0x451A1B
0x451A11  mov [esi+0x220],3        ; lamp countdown = 3
```

随后同一循环：

```text
0x451A27  cmp ebx,0x24c0           ; Good window
0x451A2D  jle 0x451A37
0x451A2F  cmp [edi],ecx
0x451A31  ja  0x451CE1             ; 超出 Good -> 自动 Miss 分支
```

递减/显隐在 `0x451F64`：

```text
0x451F64  cmp [esi+0x220],0
0x451F69  mov ecx,[esi+0x11c]      ; lamp object
0x451F71  jle 0x451F86
0x451F79  call [eax+0x30]          ; show
0x451F7E  dec [esi+0x220]
0x451F86  call [eax+0x34]          ; hide
```

## 判定表对照

| 判定 | words | 时间 | 用途 |
|---|---:|---:|---|
| Perfect | 1176 | ±13.33ms | **HitLamp 触发** |
| Great | 4704 | ±53.33ms | 按键判定 |
| Good | 9408 | ±106.67ms | 按键判定 / 自动 Miss |

## reader

`src/reader/main.cpp` 的 `updateLamp` 已经是：

```cpp
if (std::llabs(note.tick - tick) <= 0x498) lampCountdown = 3;
else if (lampCountdown > 0) --lampCountdown;
```

与二进制一致（跳过无 sample 的 note 对应 `[edi+8] >= 0`）。

## 仍未定

- 高亮对象自身的**视觉样式**：颜色/alpha/缩放/是否多帧；
- `hit_lamp` 是单张 39×45，`hit_lamp_frames=3` 目前只是计数器值，
  不是已证实的帧数。
