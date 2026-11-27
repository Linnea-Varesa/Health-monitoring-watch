PROJECT4 V4 QUICK START
======================

1. Extract to an ASCII path, for example:
   D:\P4\Project4_MainCode_V4_SYNC_GUI\

2. Open:
   MDK-ARM\PROJECT4_MAIN_V4_SYNC_GUI.uvprojx

3. Keil:
   Rebuild -> 0 Error -> Download -> Reset board

4. Connect the sensor:
   DDS_v ---- pressure sensor ---- Input_v

5. Run:
   Tools\run_upper.bat

6. Select the board COM port (currently COM12 on the user's PC), click Connect,
   then click "重新检测与归零" while keeping the sensor unloaded.

7. Check SELFTEST:
   ON must exceed both TH and the required ON/OFF ratio before PRESENT becomes 1.

## V4.1 Python 启动修复

如果旧版在 `def configure_chinese_font() -> ...` 处提示 `SyntaxError`，说明双击批处理时调用到了旧 Python。V4.1 已移除类型注解，并让 `Tools\\run_upper.bat` 优先调用 Python 3 / Miniconda 3。
