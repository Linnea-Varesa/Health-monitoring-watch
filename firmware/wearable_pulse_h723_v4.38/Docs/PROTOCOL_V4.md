# V4 通信协议补充

## DATA

DATA 保持 V3 的 20 列格式，兼容旧解析器：

```text
DATA,ms,adc_latest,adc_mean,adc_pp,adc_raw_rms,sync_carrier,zero,full,
signed_delta,filtered_delta,pressure_pct,percent_valid,pulse_filtered,
threshold,bpm,bpm_valid,quality,sensor_present,flags
```

变化：第 6 个测量字段 `sync_carrier` 已改为 1 kHz 同步 I/Q 幅值。

## STATUS 新字段

- `RAW_RMS`：ADC 宽带 AC RMS，仅用于诊断；
- `SYNCI`：同步同相分量；
- `SYNCQ`：同步正交分量；
- `BINS`：本次采样有效相位箱数量；正常应接近 16；
- `TH`：传感器存在阈值；
- `RATIO`：ON/OFF 千分比，例如 1500 表示 1.50 倍。

## SELFTEST

```text
SELFTEST,OFF=...,ON=...,DIFF=...,TH=...,RATIO=...,PRESENT=0/1
```

## 新命令

```text
RESET
```

清除压力零点、满量程和脉搏状态，重新执行同步传感器自检；检测成功后自动无压力归零。
