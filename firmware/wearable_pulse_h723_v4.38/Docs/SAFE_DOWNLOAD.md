# H723 安全下载、恢复与调试

本工程的应用代码不配置 PA13/SWDIO 或 PA14/SWCLK，不写 Option Bytes/RDP，
不启用独立/窗口看门狗，也不进入 STOP 或 STANDBY。固件上电后先保持约 1.2 秒
空闲，再初始化 GPIO、LCD、USB、ADC、DAC、定时器和触控；这是给 SWD/DAP 的接入窗口。

## 首次下载

1. 先接 DAP 的 `GND`、`SWDIO`、`SWCLK` 与目标板 `3V3` 参考电压；目标板只能由一个电源供电。
2. Keil 选择 `CMSIS-DAP`/`SWD`，工程默认 SWD 时钟为 1 MHz。若连不上，先降至 100 kHz。
3. 确认 Flash 算法是 `STM32H72x-73x 1024kB Flash`，起始地址 `0x08000000`、长度 `0x100000`。
4. 首次只执行 Download；保持 DAP 已连接，再手动复位或运行程序。不要操作 Option Bytes、RDP 或 Boot Address 页面。

## 出现程序卡死时

应用卡在错误处理或外设初始化并不会关闭 SWD。保留 DAP 接线，降低 SWD 时钟，
在复位/重新上电时立刻连接并重新下载即可。若调试器支持且板上接出了 `NRST`，可用
Connect under Reset；没有 NRST 时，使用“先连接、后上电”的方式。

## 供电与接线

下载初期不要同时连接多路 USB/调试器供电。传感器只在确认 `DDS_v` 与 `V input`
极性后接入；接口悬空不影响 SWD 下载。
