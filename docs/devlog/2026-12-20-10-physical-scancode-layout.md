# D-2026-12-20-10 非 US 布局键位：原版与复刻均为物理扫描码

- 状态：完成（静态闭合；无需代码改动）
- 关联阶段：Phase 1/4
- 关联规格：`specs/06-difficulty-and-input.md`、`specs/18-clock-loops.md`
- 关联记录：`D-2026-10-19-07`、`D-2026-12-20-01`
- 结论标记：`[静态]` 反汇编 + SDL 键位语义

## 结论

原版按 **DirectInput 键盘扫描码（物理键位）** 映射到 30 条轨道，不经过字符/
虚拟键翻译，因此非 US 键盘布局下仍按物理位置触发相同 lane。复刻
`src/reader/main.cpp` 的 `laneForScancode()` 使用 `SDL_Scancode`（物理位置，
与系统布局无关）并逐项映射同一张表，行为已一致，不需要改动。

## 证据

原版主输入路径（`out/SR.disasm.txt`）：

- `0x451CEB`：从 DirectInput8 缓冲事件读取 `[edi]=dwOfs`（扫描码）、
  `[edi+4]=pressed`，忽略字符/布局；
- `0x451D1A..0x451D54`：
  - `dwOfs - 0x1E <= 9`（`0x1E..0x27`：A S D F G H J K L ;）→
    `table[0x670A10]`；
  - `dwOfs - 0x10 <= 9`（`0x10..0x19`：Q W E R T Y U I O P）→
    `table[0x670A10] + 10`；
  - `dwOfs - 0x2C <= 9`（`0x2C..0x35`：Z X C V B N M , . /）→
    `table[0x670A10] + 20`；
- `0x670A10` 表内容（从 `SR.exe` 文件读取）：`[0, 1, 2, 3, 8, 9, 4, 5, 6, 7]`；
- 得到与 `specs/06` 相同的 30 lane 排列；大小写/符号字符差异不参与。

复刻 `src/reader/main.cpp`：

- `laneForScancode(SDL_Scancode)` 使用 `SDL_SCANCODE_A..SLASH`（SDL 定义为
  USB HID 物理键位置，不是 `SDL_Keycode` 布局字符）；映射结果与上表逐项相同：
  - A S D F G H J K L ; → 0 1 2 3 8 9 4 5 6 7
  - Q W E R T Y U I O P → 10 11 12 13 18 19 14 15 16 17
  - Z X C V B N M , . / → 20 21 22 23 28 29 24 25 26 27
- fixture 的 `fixtureKey()` 把 DIK 扫描码转为对应 `SDL_Scancode`，保持同一
  物理映射；
- 菜单/Reader 的 `--reader-arg`/配置键位不参与，选项菜单使用鼠标。

因此原版在 AZERTY/QWERTZ/Dvorak 等布局下仍按 US QWERTY 物理位置
（例如物理 A 键产生 DIK `0x1E` → lane 0）；复刻读取 SDL scancode 的同一物理
位置，行为一致。`specs/06` 的待实测项关闭。
