# Opens every menu screen in every language, off screen, and saves a picture of each.
param([Parameter(Mandatory)][string]$Project, [string]$Out = "$env:TEMP\terra\ui_shots", [int]$Width = 1920, [int]$Height = 1080, [int]$TimeoutSec = 420, [string]$Extra = '')
New-Item -ItemType Directory -Force $Out | Out-Null
Get-ChildItem $Out -Filter *.png | Remove-Item -Confirm:$false
$log = Join-Path $Out 'game.log'
$a = "`"$Project`" -game -RenderOffscreen -windowed -ResX=$Width -ResY=$Height -ForceRes -unattended -nosplash -nosound $Extra `"-TerraUiShots=$Out`" `"-abslog=$log`""
. "$PSScriptRoot\gpu_lock.ps1"
$lock = Enter-Gpu
try {
    $p = Start-Process "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList $a -PassThru
    if (-not $p.WaitForExit($TimeoutSec * 1000)) { "TIMEOUT after $TimeoutSec s, stopping pid $($p.Id)"; $p.Kill() } else { "exit $($p.ExitCode)" }
} finally { if ($p -and -not $p.HasExited) { $p.Kill() }; Exit-Gpu $lock }
Select-String $log -Pattern 'TERRA_LANG|TERRA_SHOT|Fatal|Assertion|Ensure condition|LogTerra: (Warning|Error)|Error: ' | Select-Object -First 40 | ForEach-Object { $_.Line }
"$((Get-ChildItem $Out -Filter *.png).Count) pictures in $Out"
