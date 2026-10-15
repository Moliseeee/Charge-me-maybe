param([string]$PackageRoot)
$ErrorActionPreference = 'Stop'
$labRoot = Split-Path -Parent $PSScriptRoot
if (!$PackageRoot) { $PackageRoot = Join-Path $labRoot 'dist\HarbinExhibit\Windows' }
$program = Join-Path $PackageRoot 'HarbinCharge.exe'
$runtime = Join-Path $labRoot 'dist\HarbinRuntime'
foreach ($required in @($program, (Join-Path $runtime 'HarbinRuntime.exe'), (Join-Path $runtime '_internal'))) {
    if (!(Test-Path -LiteralPath $required)) { throw "Required package component is missing: $required" }
}
# UE's generated bootstrap can retain the generic engine stub after resource patching.
# Use a reproducible native launcher; the actual game binary and cooked data stay unchanged.
& (Join-Path $PSScriptRoot 'build_launcher.cmd')
if ($LASTEXITCODE -ne 0) { throw 'Portable launcher compilation failed.' }
Copy-Item -LiteralPath (Join-Path $labRoot 'output\build\HarbinLauncher.exe') -Destination $program -Force
$dest = Join-Path $PackageRoot 'Computation'
New-Item -ItemType Directory -Path (Join-Path $dest 'output') -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $runtime 'HarbinRuntime.exe') -Destination $dest -Force
Copy-Item -LiteralPath (Join-Path $runtime '_internal') -Destination $dest -Recurse -Force
# Only immutable model inputs/replays are distributed. Never copy local session keys or jobs.
foreach ($data in Get-ChildItem -LiteralPath (Join-Path $labRoot 'output') -Filter '*.json') {
    if ($data.Name -match '^(scene|case|plan_|replay_|planning_summary|station_demo_|station_placements\.json$)') {
        Copy-Item -LiteralPath $data.FullName -Destination (Join-Path $dest ('output\' + $data.Name)) -Force
    }
}
Copy-Item -LiteralPath (Join-Path $labRoot 'docs\展会演示说明.txt') -Destination $PackageRoot -Force
Write-Output "Portable components staged at $PackageRoot. Launch HarbinCharge.exe; no source-tree paths are required."

if (Test-Path -LiteralPath (Join-Path $labRoot 'output\adapter-provenance.json')) {
    foreach ($file in @('mos_case.json','adapter-provenance.json','engine-source.py')) {
        Copy-Item -LiteralPath (Join-Path $labRoot ('output\'+$file)) -Destination (Join-Path $dest ('output\'+$file)) -Force
    }
    '莫斯科199站 UE5 仿真。完整解压后双击 HarbinCharge.exe。内含本地计算，无需安装 UE/Python。四情景：基准、高峰原站、邻站引导、故障引导。点击站点进入站内，桩/车可点；右键旋转、滚轮缩放，底部回放。站址与装机来自199站方案，需求和SOC为合成条件。两枪共享150kW，显示终端布局示意。OD直线是来流示意，不是真实行车轨迹。地理为OSM；建筑高度和场地布局未实测。30小时回放包括24小时到站请求与排空尾段。' | Set-Content -LiteralPath (Join-Path $PackageRoot '展会演示说明.txt') -Encoding utf8
}
