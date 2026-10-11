param(
    [Parameter(Mandatory=$true)][string]$EngineRoot,
    [switch]$EditorOnly,
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$PackageName = 'HarbinExhibit',
    [ValidateRange(1,64)][int]$MaxParallelActions = 2
)
$ErrorActionPreference = 'Stop'
$labRoot = Split-Path -Parent $PSScriptRoot
# MSVC reads UBT response-file paths incorrectly when this root contains Chinese characters.
# Invoke this script through the verified ASCII junction; the original files remain in place.
if ($labRoot -match '[^\x00-\x7F]') {
    throw 'Run this script through an ASCII project path (this machine: D:\Harbin3DLab\scripts\build_unreal.ps1).'
}
$ueRoot = (Resolve-Path -LiteralPath $EngineRoot).Path
$project = Join-Path $labRoot 'Unreal\HarbinCharge\HarbinCharge.uproject'
$editor = Join-Path $ueRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$build = Join-Path $ueRoot 'Engine\Build\BatchFiles\Build.bat'
$uat = Join-Path $ueRoot 'Engine\Build\BatchFiles\RunUAT.bat'
foreach ($required in @($editor,$build,$uat)) {
    if (!(Test-Path -LiteralPath $required)) { throw "Missing Unreal tool: $required" }
}
& $build HarbinChargeEditor Win64 Development "$project" -WaitMutex "-MaxParallelActions=$MaxParallelActions"
if ($LASTEXITCODE -ne 0) { throw 'C++ editor build failed; no package produced.' }
if ($EditorOnly) {
    Write-Output 'Editor target compiled successfully. Content bootstrap, packaging and runtime acceptance were not performed.'
    return
}
$bootstrapLog=Join-Path $labRoot 'output\build\ue-content-bootstrap.log'
New-Item -ItemType Directory -Path (Split-Path -Parent $bootstrapLog) -Force | Out-Null
& $editor "$project" "-ExecutePythonScript=$labRoot\Unreal\bootstrap_editor.py" -unattended -nullrhi -nosplash -stdout -FullStdOutLogOutput 2>&1 | Tee-Object -FilePath $bootstrapLog
# Editor Python errors can still produce exit code 0. Require its completion
# marker before cooking, so a failed material update cannot appear successful.
if ($LASTEXITCODE -ne 0 -or !(Select-String -LiteralPath $bootstrapLog -Pattern 'Harbin content bootstrap complete. Runtime does not use editor Python.' -SimpleMatch -Quiet)) { throw 'Editor content bootstrap failed. Inspect output/build/ue-content-bootstrap.log.' }
& $uat BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive "-archivedirectory=$labRoot\dist\$PackageName" "-ubtargs=-MaxParallelActions=$MaxParallelActions" -unattended -utf8output
if ($LASTEXITCODE -ne 0) { throw 'Unreal package failed.' }
& (Join-Path $PSScriptRoot 'stage_exhibit.ps1') -PackageRoot "$labRoot\dist\$PackageName\Windows"
Write-Output 'Package created. Run 1080p performance and disconnected-network acceptance tests next.'
