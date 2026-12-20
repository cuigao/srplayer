# D-2026-12-20-16 Option 出厂默认值、CfgMesBox 透明度预览与滑块公式修正

- 状态：完成（原版无 SR.ini 重跑取出厂默认；预览图/滑块公式修正）
- 关联：`specs/09`、`specs/21`、`tasks/freeplay-flow.md`、`roadmap.md`
- 关联记录：`D-2026-12-20-09`（本条的出厂默认值 supersede 该记录里由已存 SR.ini 截屏得到的默认值）
- 结论标记：`[实测]` 原版截屏/配置读取；`[静态]` 反汇编滑块公式

## 1. 原版配置文件与出厂默认

原版配置在 `%LOCALAPPDATA%\KOGADO\SRIntl\SR.ini`（`[Game]` 段），
`0x40E3C0` 起读取；`D-2026-12-20-09` 的截屏来自本机已有 SR.ini
（`UserTextSpeed=34`、`MesBoxTrans=65`、`AutoPlayWait=1500`、
`AvgAutoMode=Auto`、`MusicRankMode=Hard`、`MusicWordMode=HighQuality`）。

将 SR.ini 备份删除后重跑原版（拷贝备份随后已恢复），截屏
`out/config_fresh_orig.png` 得到真正的缺失配置默认值：

| 项 | 出厂默认 | 已存 SR.ini 截屏值 | clone 原默认（已修正） |
|---|---:|---:|---:|
| BGM / VOICE / SE / REAR | 70 / 100 / 100 / 90 | 同左 | 同左 |
| Main / Key | 100 / 100 | 同左 | 同左 |
| WindowMode | Window | Window | Window |
| UserTextSpeed | **100** | 34 | 65（错） |
| MesBoxTrans | **25** | 65 | 65（错） |
| AutoPlayWait | **2000** | 1500 | 1500（错） |
| SimpleDisplay | Normal (OFF) | Normal | 同左 |
| ShowPlaceName | OFF | OFF | 同左 |
| AvgAutoMode | **OFF** | Auto | ON（错） |
| MusicRankMode | **Normal** | Hard | Hard（错） |
| MusicWordMode | **Normal(1)** | HighQuality(2) | Hi-Quality（错） |
| Anime | ON | ON | 同左 |

`UserConfig`、`loadUserConfig` 缺省回退和 Option 三组“标准设置”已同步为出厂值
（Adventure 重置 100/25/2000；Music 重置 Main/Key 100、AutoAdv OFF、
AutoFree OFF、Normal、Normal、Anime ON；System 重置 70/100/100/90/Window）。
菜单在目标歌曲缺少配置难度（本地包只有 hard.csv）时自动回退到可用难度，
避免出厂 Normal 导致全部歌曲 PLAY 禁用到不可玩；Option 中的排名仍保存
Normal（与出厂一致）。

## 2. CfgMesBox.png 透明度预览

之前把透明度预览块当作纯色 alpha 混合（只限制 swatch 容差 ≤10）；实际
`Game.pak` 有 `CfgMesBox.png` 139×30 RGB（均值约 27/63/106、带纸面噪声），
DFM `MesBoxSample.Text='CfgMesBox.png'`。

原版绘制为：

```text
alpha = (100 - windowTransparency) / 100
dst   = CfgMesBox * alpha + CfgBack * (1 - alpha)
```

- 新增 sprite `cfg_mesbox` 与 `screens.option.mesbox`；
- `select_main` 用 SDL 纹理 alphaMod 绘制 `(362,443,139,30)`；
- `ui_import` 导入 `CfgMesBox.png`；`generate_default_ui.py` 生成自有
  `cfg_mesbox.png`（同尺寸同均值噪声）；
- 回归结果：fresh(25) 与 saved(65) 两个 Option 截屏 swatch 最大差异均由
  10/18 降为 **1 LSB**。

## 3. 滑块公式（静态确认）

- `0x43ECE0/0x43ED40`：滑块鼠标位置 8..171（宽 163）→ 值 = 100 - floor(x*100/163)
  （速度滑块反转）；`0x43DBF1`：显示位置 `100 - UserTextSpeed`；
- 统一 knob 公式：`trackX - 1 + floor(position * 163 / range)`；
  `position = inverted ? (max - value) : (value - min)`；
- 核对：默认值 knob 位置 BGM 448、VOICE/SE 497、REAR 480、Main/Key 1057、
  speed 334（saved 34→441）、transparency 374（saved 65→439）、
  autoplay 399（saved 1500→382），与原版 fresh/saved 截屏逐点一致；
- 左右箭头：speed 反向（左箭头增大 UserTextSpeed，knob 左移）。

## 4. 配置边界与 Reader 难度回退

- `saveUserConfig` 现在以已存在的合法 JSON 文档为基底合并写入已知字段，
  保留未知顶层/嵌套字段；损坏 JSON 加载回退出厂默认，保存时覆盖为合法文档。
- `srconfig_test` 新增损坏 JSON、未知字段保留、越界/错误类型回退或钳制
  用例（missing + legacy 原有用例保留）。
- Reader 在载入歌曲包后，如果配置难度（出厂 Normal）在本地包无对应谱面
  （如 SR01 仅 hard.csv），且难度来自配置而非显式 `--difficulty` 时，按
  Hard→Normal→Easy 回退到可用难度，避免用 Normal 折叠规则判定 hard 谱流
  （`fixture_reader_compare` 24/24 恢复通过；显式 `--difficulty` 保留请求的
  lane 映射，`fixture_smoke` 11/11 保持通过）。

## 5. 验证

```text
srconfig_test.exe: config_option_test: ok
  （fresh 默认、knob 位置、速度反转/箭头、CfgMesBox 无关、
   标准设置重置、config roundtrip、corrupt/unknown/invalid 边界）
fixture_reader_compare.py: cases=24 failures=0
python tools/analysis/menu_pixel_verify.py
  title 3 状态 max=2; select 3 状态 max=1;
  option_fresh max=2 outside / swatch_max=1;
  option_saved max=2 outside / swatch_max=1 -> OK
python tools/analysis/player_selftest.py: ok
```

证据：`docs/evidence/logs/2026-12-20-option-fresh-defaults.txt`。
