# 渲染层任务（Free Play）

- 关联：`specs/20-render-layers.md`、`specs/19`、`reference/addresses.md`
- 状态：进行中（阶段 B）
- 图例：`[x]` 完成 / `[~]` 部分 / `[ ]` 待办

## A. 层与资源

- [x] 节点绘制委托 `[node+0x84h]`：`0x497E00` 设置、`0x497B80` 调用
- [x] music unit 三个回调：`0x450850` / `0x44F2B0` / `0x4511E0`
- [x] 资源名：`SongSheet.png`、`SongNote.png`、`SongAlphabet.png`、
      `SongHitLamp.bmp`、`SongGclef.png`、`SongPopLarge.png`、
      `SongScoreFrame.png`、`WordP`、`Curtain00..10`
- [x] 数字资源：`PopBig01..10`、`PopSmall01..10`、`Score00..09`
- [~] 图集 cell 尺寸已知（Note 41×99、Alphabet 41×35、Clef 126×348），
      整图帧数/尺寸未导出
- [x] 节点树 z 序：谱号 < 音符 < HitLamp；光标最后合成（`clef.log`/`hitlamp.log`）
- [~] 歌词与 BGA 的相对层序（缺同帧 kind4+note trace）

## B. 元素

- [x] 音符条：`type%5` 列、`type/5` 行，41×99
- [x] 字母：`lane%10` 列、`lane/10` 行，41×35；行 0..4 y=59，行 5..9 y=0
- [x] HitLamp：`[+220h]=3`，高亮显示 3 tick 后隐藏（灯座在 SongSheet）
- [x] 气槽：十位 `PopBig`、个位 `PopSmall`，`0x451670`
- [x] 分数：`Score00..09`，9 位，`0x4517D0`
- [x] 谱号：`0x44EF10`，宽 `2*(63-k*42/8)`，高 `2*(174-k*116/8)`
- [~] 歌词：`WordP` 偏移已知，字符图集未拆
- [~] BGA：4 槽/资源选择已知，blend/alpha 未拆

## C. 动态校验

- [ ] `0x497B80` 断点：记录节点指针、层顺序
- [ ] `0x44F2B0` 断点：记录 rect/type/lane
- [ ] `0x44EF10` 断点：记录 level、scale、目标对象
- [ ] `0x451F64` 断点：记录 lamp 计数与显隐
- [ ] 参考帧对照（`refs/` 本地）

## D. 验收

- [ ] 每个元素都能给出：资源名、帧公式、源矩形、目标矩形、
      锚点、alpha、层序、更新时钟
- [ ] 用替代资源复刻时布局/时序一致
- [ ] `specs/20` 无 `[未决]` 结构项
