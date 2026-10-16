param([string]$Program)
$ErrorActionPreference='Stop'
$labRoot=Split-Path -Parent $PSScriptRoot
if (!$Program) {
    $moscowProgram=Join-Path $labRoot 'dist\MoscowUE5-Bilingual-20261016-v3\Windows\HarbinCharge.exe'
    $refinedProgram=Join-Path $labRoot 'dist\HarbinExhibitRefined\Windows\HarbinCharge.exe'
    $sidebarProgram=Join-Path $labRoot 'dist\HarbinExhibitSidebar\Windows\HarbinCharge.exe'
    $objectsProgram=Join-Path $labRoot 'dist\HarbinExhibitStationObjects\Windows\HarbinCharge.exe'
    $zoomProgram=Join-Path $labRoot 'dist\HarbinExhibitStationZoom\Windows\HarbinCharge.exe'
    $detailProgram=Join-Path $labRoot 'dist\HarbinExhibitStationDetail\Windows\HarbinCharge.exe'
    $closeupProgram=Join-Path $labRoot 'dist\HarbinExhibitStationCloseup\Windows\HarbinCharge.exe'
    $stationProgram=Join-Path $labRoot 'dist\HarbinExhibitStation\Windows\HarbinCharge.exe'
    $luminousProgram=Join-Path $labRoot 'dist\HarbinExhibitLuminous\Windows\HarbinCharge.exe'
    $studioProgram=Join-Path $labRoot 'dist\HarbinExhibitStudio\Windows\HarbinCharge.exe'
    $visualProgram=Join-Path $labRoot 'dist\HarbinExhibitVisual\Windows\HarbinCharge.exe'
    $Program=if(Test-Path -LiteralPath $moscowProgram){$moscowProgram}elseif(Test-Path -LiteralPath $refinedProgram){$refinedProgram}elseif(Test-Path -LiteralPath $sidebarProgram){$sidebarProgram}elseif(Test-Path -LiteralPath $objectsProgram){$objectsProgram}elseif(Test-Path -LiteralPath $zoomProgram){$zoomProgram}elseif(Test-Path -LiteralPath $detailProgram){$detailProgram}elseif(Test-Path -LiteralPath $closeupProgram){$closeupProgram}elseif(Test-Path -LiteralPath $stationProgram){$stationProgram}elseif(Test-Path -LiteralPath $luminousProgram){$luminousProgram}elseif(Test-Path -LiteralPath $studioProgram){$studioProgram}elseif(Test-Path -LiteralPath $visualProgram){$visualProgram}else{Join-Path $labRoot 'dist\HarbinExhibit\Windows\HarbinCharge.exe'}
}
if (!(Test-Path -LiteralPath $Program)) { throw 'Unreal has not been packaged yet. Run build_unreal.ps1 after installing UE and the C++ toolchain.' }
$packageRoot=Split-Path -Parent $Program
$runtime=Join-Path $packageRoot 'Computation\HarbinRuntime.exe'
if (!(Test-Path -LiteralPath $runtime)) { throw 'Build the computation runtime first.' }
# A visible exhibition window is intentional. The C++ program starts its helper hidden.
Start-Process -FilePath $Program -ArgumentList '-ResX=1920 -ResY=1080 -windowed -ForceRes' -WorkingDirectory $packageRoot -WindowStyle Normal
