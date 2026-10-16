@echo off
setlocal
set "native=%~dp0..\harbin-3d-lab\dist\MoscowUE5-Liquid-20261016-v6\Windows\HarbinCharge.exe"
if exist "%native%" (
  start "" "%native%"
  exit /b
)
echo Download the full UE5 Windows release and run Windows\HarbinCharge.exe.
echo https://github.com/Moliseeee/Charge-me-maybe/releases/tag/moscow-ue5-liquid-20261016
pause
exit /b
