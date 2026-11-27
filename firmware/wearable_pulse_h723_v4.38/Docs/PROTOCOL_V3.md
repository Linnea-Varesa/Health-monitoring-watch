# V3 USB CDC 文本协议

波特率参数：115200, 8-N-1（CDC 虚拟串口参数用于上位机兼容）。

## 命令

- `START`：开始采集
- `STOP`：停止采集
- `SELFTEST`：关闭/开启 DDS，检测传感器电气通路
- `ZERO`：无压力零点标定，约 2 秒
- `FULL`：参考/满量程标定，约 1.5 秒
- `CLEARCAL`：清除 ZERO/FULL 标定
- `STATUS?`：查询整机状态
- `SENSOR?`：查询传感器状态
- `ADCINIT`：重新初始化 ADS8685
- `RATE=n`：设置发送频率，1~50 Hz
- `RANGE=n`：设置 ADS8685 量程代码
- `DDS=0/1`：关闭/打开 DDS
- `POL=UP/DOWN`：设置脉搏峰极性
- `HELP`：帮助

命令需带 `\r\n` 或 `\n`。

## DATA 数据

```text
DATA,ms,adc_latest,adc_mean,adc_pp,adc_rms,carrier,zero,full,signed_delta,filtered_delta,pressure_pct,pct_valid,pulse_filtered,threshold,bpm,bpm_valid,quality,sensor_present,flags
```

说明：

- `carrier`：多周期交流 RMS，当前主要传感量；
- `zero`：无压力载波；
- `full`：满量程载波；
- `signed_delta`：carrier-zero；
- `filtered_delta`：低通后的压力变化量；
- `pressure_pct`：0~100；
- `pct_valid`：只有 ZERO 和 FULL 都有效时才为 1；
- `sensor_present`：DDS OFF/ON 自检结果；
- `flags`：状态位。
