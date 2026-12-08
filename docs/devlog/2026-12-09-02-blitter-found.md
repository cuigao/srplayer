# D-2026-12-09-02 软件合成器 blitter 定位

- 状态：完成（定位到核心 blit 函数与调度表）
- 关联：`specs/17-mechanisms.md`、D-2026-12-09-01

## 方法

在 `tex1` 的软件 framebuffer 上对 4 个页面设置 `PAGE_GUARD`（一次命中/页/帧，
`Present` 后重新武装），用 VEH 捕获 `STATUS_GUARD_PAGE_VIOLATION` 并记录
`EIP + 栈`；F10 开关。第一次命中可能来自 D3D9 驱动 `igd9trinity32.dll`
（Present 读取纹理），忽略含 `d3d9/igd9` 的栈。

## 命中

曲目画面（音符移动、歌词「静心凝望」、雨效）时：

```text
page 2 (sheet/notes 区域)
  eip  SR.exe+0x90BB6      ; file VA 0x490BB6
  fault 0x5E0E458
  stack SR+0x92C11 -> SR+0x21D1C -> SR+0x1EB93 -> SR+0x32AE2
        -> SR+0x3697 -> SR+0x680F6 -> SR+0x66FD6 -> SR+0x2284
        -> SR+0x7E067 -> KERNEL32
```

page 0 命中的是 `igd9trinity32.dll` + `d3d9.dll`，由 `SR+0x26871` 在 Present
过程中读取纹理，属于呈现路径，不是合成器。

## blit 核心

`SR.exe` 文件 VA `0x490A00`（运行时 `base+0x90A00`）：

```text
push ebp / mov ebp,esp / push -1 ... ret 0x20   ; thiscall, 8 个栈参数
mov edi, ecx
cmp byte [edi+0x28], 1   -> call 0x490C60
mov esi, [edi+0x20]
mov eax, [esi*4 + 0x6716F4]   ; blitter 调度表
...
mov byte [eax-1], cl          ; 0x490BB6，字节级拷贝（8-bit 路径）
```

字段：

```text
this+0x14   enable
this+0x20   blitter index
this+0x28   special/alpha 分支
this+0x30   destination base
this+0x34   destination pitch
```

`0x6716F4` 表（文件 VA）非空项：

```text
1 0x4825F0   2 0x482660   3 0x4826E0   4 0x4827A0
6 0x482430   7 0x482480   8 0x4824F0   9 0x482580
```

这 8 个是不同像素格式/混合模式的 blitter；`0x490BB6` 的字节拷贝是 8-bit
路径（可能是 alpha mask/字形）。`0x492C00` 是带缩放/裁剪的调用包装，调用
`0x490A00` 和 `0x492740`。

## 对复刻的意义

- 软件合成器是**逐字节/逐像素的自研 blitter**，不是 GDI blit；混合公式要从
  这些函数和 `KsAlpha` 的表里提取。
- 曲目画面包含**雨/水波/光晕**（截图可见），由 `Water*.bin` / `Halo*.bmp`
  驱动，属于同一软件合成层，必须在视觉复刻中单列。
- 下一步：在 `0x490A00` 做 5 字节 detour（thiscall → `__fastcall` 钩子，8 个
  栈参数），记录每层的 src/dst/尺寸/混合参数；再对照 8 个 blitter 的像素公式。

## 工具状态

`SRHOOK_FB_DUMP` 仍可用；F10 开启页面 guard。命中只记首次 EIP/页/帧，避免
海量日志。trace 与截图仍只留本地。
