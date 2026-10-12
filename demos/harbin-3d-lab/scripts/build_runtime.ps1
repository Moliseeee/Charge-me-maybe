$ErrorActionPreference = 'Stop'
$labRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $labRoot
& "$labRoot\.venv\Scripts\python.exe" -m PyInstaller --noconfirm --onedir --name HarbinRuntime --exclude-module pandas --exclude-module scipy --exclude-module matplotlib --exclude-module PyQt5 --exclude-module tkinter runtime_entry.py
if ($LASTEXITCODE -ne 0) { throw 'Runtime packaging failed.' }
$runtimeOutput = Join-Path $labRoot 'dist\HarbinRuntime\output'
New-Item -ItemType Directory -Force -Path $runtimeOutput | Out-Null
foreach ($labData in Get-ChildItem -LiteralPath "$labRoot\output" -Filter '*.json') {
    if ($labData.Name -match '^(scene|case|plan_|replay_|planning_summary|station_demo_)') {
        Copy-Item -LiteralPath $labData.FullName -Destination (Join-Path $runtimeOutput $labData.Name) -Force
    }
}
Write-Output 'Standalone computation runtime created. This is not the Unreal application.'
