param([string]$Python='python')
$ErrorActionPreference='Stop'
$labRoot=Split-Path -Parent $PSScriptRoot
$backend=Join-Path (Split-Path -Parent $labRoot) 'moscow-station-sim'
if (!(Test-Path -LiteralPath (Join-Path $labRoot 'output\adapter-provenance.json'))) {
    & $Python (Join-Path $backend 'restore_ue_inputs.py') (Join-Path $labRoot 'output')
    if ($LASTEXITCODE -ne 0) { throw 'Moscow input restore failed; existing files preserved.' }
}
& $Python -m PyInstaller --noconfirm --onedir --name HarbinRuntime --distpath (Join-Path $labRoot 'dist') --workpath (Join-Path $labRoot 'build\mos-runtime') --specpath (Join-Path $labRoot 'build') --exclude-module pandas --exclude-module scipy --exclude-module numpy --exclude-module shapely --exclude-module osmium --exclude-module matplotlib --exclude-module tkinter (Join-Path $backend 'ue_server.py')
if ($LASTEXITCODE -ne 0) { throw 'Moscow native computation helper build failed.' }
