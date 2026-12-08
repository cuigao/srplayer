# D-2026-12-09-13 雨/水波/光晕：资源、算法与实现边界

- 状态：完成（资源定位 + 水波算法）
- 关联：`specs/17-mechanisms.md`、`specs/12-kgo-vm.md`
- 结论标记：`[实测]` 为字符串/反汇编/资源尺寸直接证据

## 资源在 Game.pak 里 `[实测]`

之前说“资源缺失”是误判（`srchart list` 输出是 UTF-16，grep 没匹配到）。
`Game.pak` 实际包含：

```text
WaterDistTbl.bin   460800 B
WaterSinTbl.bin       256 B
WaterMultiTbl.bin    8160 B
HaloBack.bmp        200x200
HaloBlueB.bmp       180x180
HaloBlueS.bmp        41x41
HaloGreen.bmp        24x24
HaloYellowB.bmp     101x101
HaloYellowS.bmp      72x72
MesRain.png         900x7
Snow.bmp             44x14
rain01..10.ogg / L / R
SysSERain01..04.ogg
SongCount.png       800x2724
SongCountYN.png     816x426
```

本地分析时解到 `out/game-assets/`（**不入库**，`out/` 已 gitignore）。

## 水波算法 `[实测]`

`0x4125A0` 是水波渲染循环：

```text
for y in 0..359:
  for x in 0..1279:
    mx = (x < 640) ? (639 - x) : (x - 640)      ; 以 x=640 镜像
    dist = WaterDistTbl[mx][y]                  ; u16，640x360
    s    = WaterSinTbl[(sinPhase + dist*4) & 0xFF]
    off  = WaterMultiTbl[multiPhase*255 + s] - 127
    sx   = clamp(x + off, 0, 1279)
    sy   = clamp(y + off, 0, 719)
    dst[y][x] = src[sy][sx]
```

三张表：

```text
WaterDistTbl  640x360 u16，到屏幕中心 (640,360) 的距离
              （row0 = |x-640|，max 732 ≈ sqrt(640^2+360^2)）
WaterSinTbl   256 u8，127 + 127*sin(2πi/256)
WaterMultiTbl 32*255 u8，phase × sin 的组合，中心 127
```

参数：

- `sinPhase` = `[ebp+0x28]`（时间）
- `multiPhase` = `[ebp+0x2c]`，clamp 0..31
- 源/目标 pitch、buffer 由调用方给

所以水波是**以屏幕中心为圆心的径向位移**，只处理 360 行（半屏），
不是逐像素物理模拟。

## 光晕

Halo 是 6 张大小/颜色不同的径向光斑（200/180/101/72/41/24），
`[推测]` 以加法叠到背景（需要再确认 blitter 的混合模式）。
`HaloBack.bmp` 是带光束的太阳型光晕。

## 雨/雪（更正）

- `MesRain.png` 900x7 实际是 **UI 消息条**（能看到 "Prova" 字样），不是雨丝；
- **雨的视觉**来自开场/AVG 视频或背景动画（`Movie/SROP_Cn.wmv`），没有独立的
  雨滴粒子资源；
- **雨的声音**是 `rain01..10 / L / R .ogg` + `SysSERain01..04`；
- `Snow.bmp` 44x14 是 **4 帧雪花**（每帧约 11x14），用于下雪天气。

## 实现边界

- 代码可以 1:1 复刻（水波公式、halo 加法、rain/snow 粒子）；
- **资源不入库**：运行时从用户提供的 `<GAME_DIR>` / 本地 `Game.pak` 读取，
  仓库只保留 schema/公式/常量；
- 需要实现一个“从 Game.pak 读 Water/Halo/MesRain/Snow”的导入器或运行时加载器，
  输出到 gitignored 的本地缓存。

## 实现（资源不入库）

- `src/game/water_ripple.{h,cpp}`：`applyWaterRipple()` 按 `0x4125A0` 的公式
  实现径向位移；表格由调用方提供（运行时从 `<GAME_DIR>/Game.pak` 读取）。
- `tests/water_ripple_test.cpp`：用合成表验证 identity、+5 偏移、bottom-up
  与边缘 clamp；`srwater_test` 已加入测试集。
- 仓库不含任何 Water/Halo/BMP/OGG 资源；本地解包只在 `out/game-assets/`
  （`.gitignore` 已覆盖 `out/`）。
- `src/core/bmp.{h,cpp}`：最小 24/32bpp BI_RGB BMP 解码（top-down RGBA）。
- `src/game/effect_assets.{h,cpp}`：`loadEffectAssets(reader, assets)` 用回调
  按名字取 `WaterDist/Sin/MultiTbl.bin` 与 `Halo*/Snow.bmp`；Game.pak 的
  回调由调用方用 `HyPack` 实现。
- `tests/effect_assets_test.cpp`：合成 BMP + 合成表验证解码/尺寸校验。
- `src/game/halo_blend.{h,cpp}`：`blendHaloAdditive()` 饱和加法叠层；
  `tests/halo_blend_test.cpp` 验证加法/饱和/裁剪。
- `loadEffectAssetsFromPack(const sr::HyPack&, ...)`：Game.pak 回调；
  合成 HyPack 的端到端测试在 `effect_assets_test` 里。

## 仍未定

- 水波 y 的绝对偏移（源/目标指针是否已加 360 行）需从调用方确认；
- Halo 的混合模式（加法/alpha）与动画参数；
- rain/snow 的粒子数量/速度/生成规则。
