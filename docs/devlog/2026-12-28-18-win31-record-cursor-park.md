# D-2026-12-28-18 Win3.1 录制鼠标移出画面与时间校准

- 状态：完成；主线 `master`；暂不重录成片，等 CG 风格确定后统一重录
- `record_win31.py`：录制前在 Program Manager 空白桌面区域做一次不点击
  之外的定位移动并左键点击（不打开窗口），把 Win3.1 软件光标移离画面中央，
  再把宿主鼠标停到 DOSBox-X 窗口外的桌面角落；整个自动化过程不再点击。
- 由于点击会改变 DOSBox-X 输入延迟，加入播放前时间校准：在 1.5s 和 5.5s
  发送两次不在谱面内的 VK 0x30 探测键，从 `SR.LOG` 的
  `game: key vk=48 no note elapsed=` 获取 guest `timeGetTime`，拟合 guest/host
  速率后按比例安排 note 时间，并保留 `hit diff` 反馈。
- 45s 局部录制验证：52/52 命中，avg_abs=32.6ms，max_abs=97ms，
  guest_rate=0.98925；抽帧检查 Run 对话框、Title、Song Select、Play 画面
  均无居中鼠标指针。
- 更新 `flavors/win31/video/README.md`。
