# V4 修改记录

## 下位机

- `p4_excitation.c/.h`
  - 增加 DDS 静音模式；
  - 静音时保持 16 相位参考继续运行；
  - 增加当前 DDS 相位读取接口。
- `p4_ads8685.c/.h`
  - 每次 ADS8685 转换记录 DDS 相位；
  - 512 点按 16 相位分箱；
  - 增加同步 I/Q 和载波幅值；
  - 保留宽带 RMS 作为诊断量。
- `p4_sensor.c/.h`
  - 自检改用同步载波 OFF/ON；
  - 增加自适应阈值与 ON/OFF 千分比；
  - 未检测到传感器时禁止归零。
- `p4_app.c`
  - 主测量量改为 `sync_magnitude`；
  - 增加 `RESET` / `RESETMEAS`；
  - STATUS/SENSOR 增加 SYNCI、SYNCQ、BINS、TH、RATIO；
  - 自检失败不再自动建立无意义零点。

## 上位机

- 明确加载 Windows 中文字体文件；
- 三幅独立曲线；
- 两行按钮区；
- 增加“重新检测与归零”；
- 增加 I/Q、相位箱、阈值和比值诊断；
- CSV 字段明确区分宽带 RMS 和同步载波。
