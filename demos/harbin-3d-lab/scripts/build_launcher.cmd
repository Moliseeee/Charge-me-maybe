@echo off
call "D:\BuildToolsVS2022\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++17 /utf-8 /EHsc /O2 /MT "%~dp0..\Unreal\ExhibitLauncher.cpp" /Fo"%~dp0..\output\build\ExhibitLauncher.obj" /Fe"%~dp0..\output\build\HarbinLauncher.exe" /link /SUBSYSTEM:WINDOWS user32.lib
exit /b %errorlevel%
