# 下载 Geofabrik 俄罗斯联邦区 OSM 数据（走 Hiddify 代理 12334）
# 用法: powershell -File download_osm.ps1

$proxy = "http://127.0.0.1:12334"
$outDir = "D:\OSM_Russia"
if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir -Force | Out-Null }

$targets = @(
    @{ name = "ural-fed-district";        city = "叶卡捷琳堡"; url = "https://download.geofabrik.de/russia/ural-fed-district-latest.osm.pbf" },
    @{ name = "central-fed-district";     city = "莫斯科";     url = "https://download.geofabrik.de/russia/central-fed-district-latest.osm.pbf" }
)

foreach ($t in $targets) {
    $out = Join-Path $outDir "$($t.name).osm.pbf"
    Write-Host "================================================================"
    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] 开始下载 $($t.city) -> $($t.name)"
    Write-Host "URL: $($t.url)"
    Write-Host "目标: $out"
    Write-Host "================================================================"

    # -C - 断点续传; --retry 自动重试; 大超时
    & curl.exe -L --retry 8 --retry-delay 5 --retry-all-errors -C - `
        --max-time 7200 `
        -x $proxy `
        -o $out `
        $t.url

    $code = $LASTEXITCODE
    if (Test-Path $out) {
        $size = (Get-Item $out).Length
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] $($t.name) 完成: $([Math]::Round($size/1MB,2)) MB (curl exit=$code)"
    } else {
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] $($t.name) 失败: 文件未生成 (curl exit=$code)"
    }
}

Write-Host "===== 全部下载任务结束 ====="
Get-ChildItem $outDir -Filter *.pbf | Select-Object Name, @{N='MB';E={[Math]::Round($_.Length/1MB,2)}} | Format-Table -AutoSize | Out-String
