# D-2026-12-09-13 雨/水波/光晕：资源与作用域

- 状态：完成（定位/作用域）；实现被资源缺失阻塞
- 关联：`specs/17-mechanisms.md`、`specs/12-kgo-vm.md`、D-2026-12-09-01
- 结论标记：`[实测]` 为字符串/反汇编直接证据，`[推测]` 为解释

## 资源名 `[实测]`

`SR.exe` 的 `.rdata` 里有：

```text
WaterDistTbl.bin     ; 0x68180C
WaterSinTbl.bin      ; 0x681820
WaterMultiTbl.bin    ; 0x681830
HaloBack.bmp         ; 0x681844
HaloBlueB.bmp / HaloBlueS.bmp
HaloYellowB.bmp / HaloYellowS.bmp
rain%02d.ogg / rain%02dL.ogg / rain%02dR.ogg
SysSERain01..04
```

即：

- **水波**：3 张查找表（距离/正弦/多重）；
- **光晕**：蓝/黄、大/小 的 4 张 halo 图 + back；
- **雨**：主要是 `rain*.ogg` 音频循环 + `SysSERain*` 音效。

## 加载点 `[实测]`

`0x412400` 起：

```text
0x4123E7  push 0x100   ; WaterSinTbl 256 B
0x4123FB  push 0x1FE0  ; WaterMultiTbl 8160 B
0x412429  push "WaterDistTbl.bin"   ; 0x70800 = 460800 B
0x41245A  push "WaterSinTbl.bin"
0x41248B  push "WaterMultiTbl.bin"
0x412A21  push "HaloBack.bmp"
```

三个 water 表的缓冲大小分别是 **0x70800 / 0x100 / 0x1FE0**。
`0x70800 = 1280*360`，`0x100 = 256`，`0x1FE0 = 8160`，`[推测]` 是
按内部宽度/半高做的偏移/正弦/组合表。

## 模式 `[实测]`

`AVGBGEFFECT`（`0x76`，handler `0x42A040`）：

```text
eax = Pop()
[0x6D56C8] = clamp(eax, 0, 5)
```

之后在场景对象里：

```text
0x437719  eax = [0x6D56C8]; [edi+0x80] = eax
0x437B56  ecx = [0x6D56C8]; [esi+0x80] = ecx
```

即 6 种 AVG 背景特效，模式存 `[0x6D56C8]`，复制到场景对象 `+0x80`。

## 作用域（重要）

- 这些是 **AVG/剧情背景特效**；
- 曲目画面（音游）用的是 `songbg` + 人物动画，blit 环里**没有**独立的
  Water/Halo 逐帧 blit；灯/窗的光是背景图里烘焙的；
- KOGADO logo / 开场里的雨和水波是 **DirectShow 视频**（`quartz.dll`，
  tex4/5/6 + StretchRect），不是实时 Water/Halo。

所以“雨、水波、光晕”不是音游曲目画面的独立层，而是 **AVG 背景** 子系统。

## 阻塞

当前安装副本（`Game.pak` / `EvBG.pak` / `EvSE.pak` / `EvCG.pak` /
`Script_Cn.pak`）里都没有 `Water*.bin` / `Halo*.bmp`：

```text
Game.pak    224 项，无 water/halo
EvBG.pak    420 项，无 water/halo
EvSE/EvCG/Script 也无
```

它们更可能是原安装目录里的 **loose files**（或被裁掉的 Data 目录）。
没有这些资源就无法 1:1 复刻 Water/Halo 的具体像素。

## 可选路径

1. 从原版 Steam 安装目录恢复 `Water*.bin` / `Halo*.bmp`（或从运行中的游戏内存
   里 dump 加载后的缓冲）；
2. 用中立资源做**近似**（halo = 加法径向渐变；water = 正弦偏移 warp；
   rain = 粒子 + 循环音频）——训练器可用，但不是 1:1；
3. 归入 Phase 4（AVG/剧情）再做，当前先不碰。

## 仍未定

- Water 三张表的具体索引/公式（需要资源 + 渲染代码）；
- Halo 的混合模式（加法/alpha）与动画参数；
- 6 个 AVGBGEFFECT 模式分别对应哪种效果。
