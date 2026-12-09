
param(
    [string]$ModId = 'after.dav'
)

$ErrorActionPreference = 'SilentlyContinue'

$roots = @()
if ($env:GEODE_GAME_DIR) { $roots += $env:GEODE_GAME_DIR }

$roots += @(
    'C:\Program Files (x86)\Steam\steamapps\common\Geometry Dash',
    'C:\Program Files\Steam\steamapps\common\Geometry Dash',
    'D:\SteamLibrary\steamapps\common\Geometry Dash',
    'E:\SteamLibrary\steamapps\common\Geometry Dash'
)

Get-PSDrive -PSProvider FileSystem | ForEach-Object {
    $candidate = Join-Path $_.Root 'SteamLibrary\steamapps\common\Geometry Dash'
    if (Test-Path $candidate) { $roots += $candidate }
} | Out-Null

$seen = @{}
foreach ($root in $roots) {
    if ([string]::IsNullOrWhiteSpace($root)) { continue }
    $target = Join-Path $root "geode\unzipped\$ModId"
    if ($seen.ContainsKey($target)) { continue }
    $seen[$target] = $true

    if (Test-Path $target) {
        Remove-Item -LiteralPath $target -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path $target) {
            Write-Host "purge: could not remove $target (game running?)"
        }
        else {
            Write-Host "purge: removed $target"
        }
    }
}

Write-Host 'purge: done'
exit 0
