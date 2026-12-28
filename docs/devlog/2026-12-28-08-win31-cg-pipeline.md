# D-2026-12-28-08 Win3.1 16 色 CG 导入管线优化

- 状态：完成；分支 `port/win31`，合回 `master`
- 新增 `flavors/win31/importer/win31_cg_style.py`：
  - 保边预模糊 + cover/contain（focus-x/y）+ 面积缩放；
  - CIELAB 最近色映射（替代 RGB 欧氏）；
  - 选择性 Bayer 抖动（仅平滑区，边缘保护；默认 0.22），可选
    none/ordered/damped FS；支持 contrast/brightness/saturation/gamma；
- `win31_ui_import.build_cgs`/`win31_import.py` 接入：
  `--cg-fit/focus-x/focus-y/smooth/dither/dither-strength/edge-threshold/
  saturation/gamma/overrides`，每张图可 JSON 覆盖参数；
- 预览对照：旧 LANCZOS+RGB+0.55 噪点明显；新管线人物/KOGADO logo 清晰、
  平滑区轻微抖动、边缘不抖；FS0.65 暗部噪点不采用；
- art-log 2026-12-28-05 + 10-art-experiments 更新；测试 3/3 通过。
