# 2026-12-28-05 16 色 CG 导入管线（线性缩放/CIELAB/选择性抖动）

- 状态：采用为默认 CG 管线
- 场景：SR01 `songbg_zh.png`、`01.png`(KOGADO)、`02.png` 320×150 对照

## 尝试与结果

- 旧管线：LANCZOS + RGB 欧氏最近色 + Bayer 0.55 → 噪点严重/奇怪品红橄榄色；
- 保边预模糊 + 面积缩放/cover 或 contain + CIELAB 最近色 + 选择性 Bayer 0.22：
  平滑区轻微抖动、边缘/线稿不抖动，人物/logo 更清晰，背景暗部干净；
- 全局 Floyd–Steinberg 0.65：头发/暗部出现明显红黑噪点，不采用；
- 无抖动：干净但渐变台阶明显，仅作为 `--cg-dither none` 选项；
- cover（保持比例裁剪）与 contain（完整画面+上下黑边）均支持，默认 cover；
  `--cg-focus-x/y` 与 per-image `--cg-overrides` JSON 可调构图/参数。

## 默认参数

`fit=cover, smooth=1.0, contrast=1.05, saturation=1.0, gamma=1.0,
dither=selective, dither_strength=0.22, edge_protect=1, edge_threshold=42`。

## 结论

固定 16 色下优先保证色块/剪影与边缘清晰：LAB 最近色 + 边缘保护 + 低强度
选择性抖动，避免全局高抖动和未预处理的 LANCZOS 缩小。
