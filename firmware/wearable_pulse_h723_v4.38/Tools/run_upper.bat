@echo off
setlocal
cd /d "%~dp0"

rem Prefer the Windows Python launcher with Python 3.
where py >nul 2>nul
if not errorlevel 1 (
    py -3 -c "import sys; raise SystemExit(0 if sys.version_info[0] >= 3 else 1)" >nul 2>nul
    if not errorlevel 1 goto RUN_PY
)

rem Prefer the user's Miniconda 3 installation when available.
if exist "%USERPROFILE%\miniconda3\python.exe" goto RUN_CONDA
if exist "%USERPROFILE%\anaconda3\python.exe" goto RUN_ANACONDA

rem Fall back to python only when it is Python 3.
python -c "import sys; raise SystemExit(0 if sys.version_info[0] >= 3 else 1)" >nul 2>nul
if not errorlevel 1 goto RUN_PYTHON

echo.
echo [ERROR] Python 3 was not found.
echo Please open Anaconda Prompt or PowerShell with the Miniconda base environment,
echo then run:  python project4_upper.py
echo.
pause
exit /b 1

:RUN_PY
py -3 project4_upper.py
goto END

:RUN_CONDA
"%USERPROFILE%\miniconda3\python.exe" project4_upper.py
goto END

:RUN_ANACONDA
"%USERPROFILE%\anaconda3\python.exe" project4_upper.py
goto END

:RUN_PYTHON
python project4_upper.py

:END
if errorlevel 1 pause
endlocal
