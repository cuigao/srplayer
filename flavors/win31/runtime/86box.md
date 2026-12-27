# 86Box 运行配置要点

86Box 本身不提供 DOS，需要先在 86Box 的硬盘镜像中安装 MS-DOS 6.22 与
Windows 3.1（英文版 3.5 英寸软盘 Disk01–Disk06 可在
`local\win31\images\english\` 解压得到）。完整的 86Box 机器配置由本机
硬件选择生成，仓库只记录推荐参数：

- Machine：486DX2/66 或 Pentium 级别；
- RAM：16MB；
- Video：S3 Trio64 或 Standard VGA，显存 >= 1MB；
- Display mode：Windows 3.1 640×480 16 色（Standard VGA 最稳）；
- Sound：Sound Blaster 16，base 220h，IRQ 5，DMA 1，HDMA 5；
- Storage：IDE 硬盘镜像（例如 `local\win31\86box\win31.vhd`，200–500MB）；
- 鼠标：PS/2 或串口鼠标，按 Win3.1 安装检测选择；
- 网络：不需要。

安装完成后在 DOS 下创建 `C:\SRWIN31\`，把 `out\win31\deploy\` 下的
`SR.EXE`、`PACK.INI`、`CHART.TXT`、`BG.DAT`、`AUDIO.WAV` 复制进去
（可通过第二块 FAT 镜像/挂载工具或 DOSBox-X 修改同一硬盘镜像）。

启动 Win3.1 后在 DOS 窗口执行：

```bat
C:
CD \SRWIN31
SR.EXE
```

注意：86Box 中的磁盘镜像、BIOS/ROM 和 Win3.1 安装文件都只放本地
`local\win31\`，不要提交仓库。
