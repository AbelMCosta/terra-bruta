# Runs the test area of the diggable volume off screen: digs, tunnels, pours, presses, saves, loads, takes pictures.
#   powershell -ExecutionPolicy Bypass -File Tools\volume_test.ps1 -Project <mirror>\TerraBruta.uproject
# Prints the PASS/FAIL lines and times; exit code 0 only if everything passed. Needs a built mirror with its Content.
param([string]$Project = "$env:USERPROFILE\TerraBruta\TerraBruta.uproject", [string]$Out = "$env:TEMP\terra\volume_shots", [int]$Width = 1920, [int]$Height = 1080, [int]$TimeoutSec = 540, [string]$Extra = '')
if (-not (Test-Path $Project)) { throw "Project not found: $Project" }
New-Item -ItemType Directory -Force $Out | Out-Null
Get-ChildItem $Out -Filter *.png | Remove-Item -Confirm:$false
$log = Join-Path $Out 'game.log'
$a = "`"$Project`" `"/Engine/Maps/Entry?game=/Script/TerraBruta.TerraVolumeGameMode`" -game -RenderOffscreen -windowed -ResX=$Width -ResY=$Height -ForceRes -unattended -nosplash -nosound $Extra `"-TerraVolumeTest=$Out`" `"-abslog=$log`""
. "$PSScriptRoot\gpu_lock.ps1"
$lock = Enter-Gpu
$code = 1
try {
    $p = Start-Process "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList $a -PassThru
    if ($p.WaitForExit($TimeoutSec * 1000)) { $code = $p.ExitCode } else { "TIMEOUT after $TimeoutSec s, stopping pid $($p.Id)" }
} finally { if ($p -and -not $p.HasExited) { $p.Kill() }; Exit-Gpu $lock }
Select-String $log -Pattern 'TERRA_VOLUME|Diggable volume|Fatal|Assertion|Ensure condition|LogTerra: (Warning|Error)|Error: ' | Select-Object -First 80 | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' }
Get-ChildItem $Out -Filter *.png | ForEach-Object { "$($_.Name) $([math]::Round($_.Length / 1KB)) KB" }
if (-not (Select-String $log -Pattern 'TERRA_VOLUME ALL PASS' -Quiet)) { 'The test did not pass.'; if ($code -eq 0) { $code = 1 } }
exit $code