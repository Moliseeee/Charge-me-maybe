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
    if ($data.Name -match '^(scene|case|plan_|replay_|planning_summary|planning_regions\.json$|planning_chain\.json$|station_demo_|station_placements\.json$)') {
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
if (Test-Path -LiteralPath (Join-Path $dest 'output\planning_regions.json')) {
    Copy-Item -LiteralPath $program -Destination (Join-Path $PackageRoot 'MoscowPlanning.exe') -Force
    @'
莫斯科充电规划全链条 原生UE5演示
完整解压后双击 MoscowPlanning.exe。无需安装UE5、Python或联网。
默认自动展开，底部支持暂停、正放、倒放、从头和进度拖动。
点地图或左侧目录选择大区，再点“重播所选”：仅该区域重播，其他区域保持最终状态。
“全域结果”取消局部模式并显示最终结果。“地图复位”恢复总览。
右键拖动旋转，滚轮缩放，左键拖动平移。右上角可切换中英文和F11全屏。
“站内运行”进入既有199站四情景；左侧“规划”返回本演示。
2503单元、5个主连通大区及4单元独立分量。需求按人口权重分摊，非实测。
属性MST和连通树均衡切分为启发式，不声称全局最优。边界为泰森展示边界，非行政区。
归属展开属于解释性BFS，不是实时求解进度。演示进度独立于车辆仿真时间。
顶部切换热力分区、可达候选、需求分配、选址定容、运行反馈和输入依据。
“讲解全流程”自动展开至运行反馈；每段可暂停倒放，选择单元/候选/站点可追查。
分配页可比较全天与三个时段；采用声明的时段分摊，底图保持每日热力尺度。
容量页选择站点后进入同一站内；反馈页可比较高峰原站与引导、定位问题时刻。
分配是固定站级吞吐的LP重构，非原始MILP逐边解。连线仅为服务关系，不是行驶路径。
输入依据页列明公交、多年、道路路径和规划重算接口缺口；不伪造缺失结果。
'@ | Set-Content -LiteralPath (Join-Path $PackageRoot '使用说明.txt') -Encoding utf8
}
