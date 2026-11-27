# V4.1 上位机启动修复

## 修复内容

1. 删除 `from __future__ import annotations`。
2. 删除函数、变量中的 Python 类型注解，避免旧 Python 解释器在 `->` 处报 `SyntaxError`。
3. `run_upper.bat` 不再直接调用可能指向 Python 2 的 `python`。
4. 启动顺序改为：
   - `py -3`
   - `%USERPROFILE%\miniconda3\python.exe`
   - `%USERPROFILE%\anaconda3\python.exe`
   - 已确认是 Python 3 的 `python`

## 推荐启动

双击：

```text
Tools\run_upper.bat
```

或者在已经显示 `(base)` 的 PowerShell 中运行：

```powershell
python project4_upper.py
```
