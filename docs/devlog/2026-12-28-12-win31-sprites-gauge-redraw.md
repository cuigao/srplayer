# D-2026-12-28-12 Win3.1 Note/HitLamp 重绘、字符描边与 GAUGE 等距

- 状态：完成；分支 `port/win31`，合回 `master`
- `win31_ui_import.py`：note 改为 12x26 手绘 10 sprites（亮色+黑轮廓+
  白高光+2px 符干，208 B/个，NOTE.DAT 2080 B）；lamp 12x14 两帧手绘
  （idle/hit，LAMP.DAT 224 B）；不再依赖原版 note/lamp 直缩。
- `render.c`：更新 NOTE/LAMP 常量与绘制；新增 8 邻域 1px 黑描边文字；
  lamp 始终 idle、命中切 hit 帧；GAUGE big x=5+12i、small x=4+6i 等距。
- `check_library.py`/tests 更新 NOTE 2080/LAMP 224；全曲库重新导入 0 errors；
  4/4 测试通过；Win3.1 VM SR01 Play 实机截图确认清晰度与等距。
