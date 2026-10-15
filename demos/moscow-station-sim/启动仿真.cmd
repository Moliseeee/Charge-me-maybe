@echo off
chcp 65001 >nul
cd /d "%~dp0"
where py >nul 2>nul
if not errorlevel 1 (
  py -3 app.py
) else (
  python app.py
)
if errorlevel 1 (
  echo 请安装 Python 3.11 或更新版本后重新运行。无需安装其他包。
  pause
)
