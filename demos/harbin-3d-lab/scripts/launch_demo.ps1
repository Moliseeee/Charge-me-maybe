param([string]$Program)
$ErrorActionPreference='Stop'
$labRoot=Split-Path -Parent $PSScriptRoot
if (!$Program) {
    $luminousProgram=Join-Path $labRoot 'dist\HarbinExhibitLuminous\Windows\HarbinCharge.exe'
    $studioProgram=Join-Path $labRoot 'dist\HarbinExhibitStudio\Windows\HarbinCharge.exe'
    $visualProgram=Join-Path $labRoot 'dist\HarbinExhibitVisual\Windows\HarbinCharge.exe'
    $Program=if(Test-Path -LiteralPath $luminousProgram){$luminousProgram}elseif(Test-Path -LiteralPath $studioProgram){$studioProgram}elseif(Test-Path -LiteralPath $visualProgram){$visualProgram}else{Join-Path $labRoot 'dist\HarbinExhibit\Windows\HarbinCharge.exe'}
}
if (!(Test-Path -LiteralPath $Program)) { throw 'Unreal has not been packaged yet. Run build_unreal.ps1 after installing UE and the C++ toolchain.' }
$packageRoot=Split-Path -Parent $Program
$runtime=Join-Path $packageRoot 'Computation\HarbinRuntime.exe'
if (!(Test-Path -LiteralPath $runtime)) { throw 'Build the computation runtime first.' }
# A visible exhibition window is intentional. The C++ program starts its helper hidden.
Start-Process -FilePath $Program -ArgumentList '-ResX=1920 -ResY=1080 -windowed -ForceRes' -WorkingDirectory $packageRoot -WindowStyle Normal
