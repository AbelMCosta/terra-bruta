# Compiles the Unreal editor target from a mirror with a short path (Windows 260-character limit).
#   powershell -ExecutionPolicy Bypass -File Tools\build_ue.ps1                      whole project
#   powershell -ExecutionPolicy Bypass -File Tools\build_ue.ps1 -Name probe -Skeleton contracts only
# Each -Name has its own mirror and intermediates, so different names never disturb each other.
param(
    [string]$Name = 'main',
    [switch]$Skeleton,
    [string]$Engine = "$env:USERPROFILE\Epic Games\UE_5.9"
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $env:TEMP "terra\ue_$Name"
$bat = Join-Path $Engine 'Engine\Build\BatchFiles\Build.bat'
if (-not (Test-Path $bat)) { throw "Unreal Engine not found: $Engine" }
New-Item -ItemType Directory -Force $build | Out-Null

foreach ($d in 'Source', 'Config', 'Data') {
    $extra = @()
    if ($Skeleton -and $d -eq 'Source') {
        $extra = @('/XD', 'Terrain', 'Physics', 'Vehicle', 'Vehicles', 'Character', 'Game', 'UI', '/XF', 'TerraWorldSubsystem.*')
    }
    & robocopy (Join-Path $root $d) (Join-Path $build $d) /MIR /NJH /NJS /NDL /NFL /NP @extra | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy failed for $d ($LASTEXITCODE)" }
}
Copy-Item (Join-Path $root 'TerraBruta.uproject') $build -Force

$log = Join-Path $build 'build.log'
& $bat TerraBrutaEditor Win64 Development "-Project=$build\TerraBruta.uproject" -WaitMutex -NoHotReload *> $log
$code = $LASTEXITCODE
# Unique errors first: one missing header repeats for every file that includes it.
Select-String -Path $log -Pattern '(: (fatal )?error|: warning C|UnrealHeaderTool failed|Unable to|not supported)' |
    ForEach-Object { $_.Line.Trim() } | Select-Object -Unique -First 60
Get-Content $log -Tail 6
Write-Output "log: $log"
Write-Output "build exit code: $code"
exit $code
