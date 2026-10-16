@echo off
setlocal
set "native=%~dp0..\harbin-3d-lab\dist\MoscowUE5-Current\Windows\HarbinCharge.exe"
if exist "%native%" (
  start "" "%native%"
  exit /b
)
echo Build the current UE5 project as MoscowUE5-Current, then run this launcher.
pause
exit /b
