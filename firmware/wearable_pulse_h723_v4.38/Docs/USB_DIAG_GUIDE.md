# USB CDC 基础排查表（V2 沿用）

## 诊断变量

| 变量 | 含义 |
|---|---|
| `g_usb_diag.irq_count` | OTG_HS 中断进入次数 |
| `g_usb_diag.reset_count` | 收到主机 USB Reset 的次数 |
| `g_usb_diag.setup_count` | 收到 EP0 Setup 请求的次数（包括 GET_DESCRIPTOR） |
| `g_usb_diag.connect_count` | HAL 连接回调次数 |
| `g_usb_diag.disconnect_count` | HAL 断开回调次数 |
| `g_usb_diag.configured_once` | 变成 1 表示 Windows 已完成 Set Configuration |
| `g_usb_diag.error_code` | 初始化阶段错误码，0 表示没有进入已知初始化错误 |

## 结果判断

| 现象 | 判断 |
|---|---|
| `error_code != 0` | 固件初始化阶段失败，按错误码定位 |
| `irq_count = 0` | USB 外设没有产生中断；查 USB 外设时钟、NVIC、D+/D− 线路或代码是否真的烧入 |
| `irq_count > 0`，`reset_count = 0` | 主机没有完成 USB Reset；优先查 D+/D−、Type-C 口、ESD/串阻和物理连接 |
| `reset_count > 0`，`setup_count = 0` | 收到 Reset 但没有 Setup；查 EP0、USB PHY 或信号完整性 |
| `setup_count > 0`，仍报描述符失败 | 固件已收到 GET_DESCRIPTOR，重点查看描述符/EP0 返回流程；记录三个计数后继续改 |
| `configured_once = 1` | USB CDC 枚举成功，下一步才加入 ADS8685 |

## 本版错误码

| 值 | 含义 |
|---:|---|
| 0 | 无已知初始化错误 |
| 1 | HSI48 启动失败 |
| 2 | USB 时钟源选择失败 |
| 3 | USBD_Init 失败 |
| 4 | CDC 类注册失败 |
| 5 | CDC 接口注册失败 |
| 6 | USBD_Start 失败 |
| 7 | HAL_PCD_Init 失败 |

## 已验证 USB 基础版本与更早版本的关键差异

1. 完全删除 ADC、DAC、LCD、蓝牙、8×8 代码。
2. 系统主时钟改用内部 HSI 64 MHz，USB 独立使用 HSI48。
3. `PCD_HandleTypeDef.Init.speed` 使用 `PCD_SPEED_FULL`，不再混用 `USB_OTG_SPEED_FULL`。
4. PA11/PA12 使用 `GPIO_AF10_OTG1_HS`。
5. VBUS sensing 明确关闭，启用 B-session valid override。
6. 增加 250 ms 断开窗口，避免 SWD 重刷后 Windows 没看到重新连接。
7. 增加 IRQ、Reset、Setup 计数，后续不再盲猜。
