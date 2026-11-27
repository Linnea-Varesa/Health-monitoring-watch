# V4.37 蓝牙透明传输测试

本版保留 USB-CDC，同时增加 E104-BT5005A 的 USART2 透明传输。它**不会**发送任何 `AT` 指令，也不会改动模块名称、角色、绑定信息或发射功率。

## 已按原理图固定的连线

| 模块端 | STM32H723 | 固件行为 |
|---|---|---|
| TXD / P0.14 | PA3 / USART2_RX | 接收手机写入的文本命令 |
| RXD / P0.20 | PA2 / USART2_TX | 输出 `DATA,...` 与状态文本 |
| MODE / P0.04 | PE8 | 上电后拉高：透明模式 |
| WKP / P0.05 | PE12 | 高后拉低，低保持 200 ms |
| DISC / P0.12 | PE11 | 保持低，不主动断开连接 |
| P0.21/RST | PD6 | 保持高，不复位模块 |

串口参数为 **115200, 8N1, 无校验**。修改位置：`Inc/p4_config.h` 的 `P4_BLUETOOTH_BAUD`。

## 手机测试（nRF Connect）

1. 烧录后让板子重新上电；使用 nRF Connect 连接 `E104-BT5005A`。
2. 展开 `Unknown Service 0xFFF0`，找到具备 **Notify/Indicate** 属性的特征并点击订阅按钮。
3. 正常情况下会看到以 `DATA,` 开头的 ASCII 文本，约 25 行/秒。该文本和 USB 上位机协议完全一致。
4. 找到具备 **Write / Write No Response** 属性的特征，发送 ASCII：`STATUS?\r\n`；应收到 `STATUS,FW=P4_MAIN_V4.37...`。

如果手机已连上但没有任何 `DATA`，首先截取 FFF0 服务展开后的两个特征（UUID 和属性）给开发者。其次只需把 `P4_BLUETOOTH_BAUD` 从 `115200U` 暂改为 `9600U` 重编译进行一次对照；不要在已连接状态发送 AT 指令。

## 安全性

保留 1.2 秒调试器连接窗口，未改 PA13/PA14、Option Bytes、RDP 或 Flash 写保护设置。
