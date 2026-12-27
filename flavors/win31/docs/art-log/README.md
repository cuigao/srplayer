# Win3.1 美术实验记录

这里保存低色彩风格化的实验过程；稳定规则提升到
[`../09-art-style.md`](../09-art-style.md)，索引见
[`../10-art-experiments.md`](../10-art-experiments.md)。

## 每次实验的模板

```markdown
# YYYY-MM-DD-NN 主题

- 状态：进行中 / 完成 / 采用 / 放弃
- 场景/资源：本地路径或“程序化生成”（不要把原版素材原图提交进仓库）
- 目标：例如 320x240 16 色背景 / 标题字 / 音符 sprite

## 参数

- 工具：tools/art_preview.py 或 art_style.py
- dither / contrast / brightness / saturation / 尺寸等

## 客观指标

- 使用色数：
- 平均绝对误差（可选）：
- 文件大小 / 是否满足 4bpp 38,400 字节：

## 观察

- 可读性（1× 320x240 下主体是否可辨）：
- 色带/抖动是否成块：
- 哪些细节必须舍弃：
- 是否采用：

## 可复用结论

- ...
```

## 约定

- 预览产物写到 `out/win31/art-preview/`（gitignored）；
- 文档只引用本地路径/参数/结论，不复制受版权保护的原图；
- 同一主题多次实验可以用新日期续记，不要覆盖旧结论。
