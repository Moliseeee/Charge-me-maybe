@echo off
setlocal
set "native=%~dp0..\harbin-3d-lab\dist\MoscowUE5-Bilingual-20261016-v3\Windows\HarbinCharge.exe"
if exist "%native%" (
  start "" "%native%"
  exit /b
)
echo Download the full UE5 Windows release and run Windows\HarbinCharge.exe.
echo https://github.com/Moliseeee/Charge-me-maybe/releases/tag/moscow-ue5-bilingual-20261016
pause
exit /b
