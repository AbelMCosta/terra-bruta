# Compiles TerraCore sources (without Unreal) plus one test file and runs it.
#   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test terrain -Dirs Terrain
#   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test vehicle -Dirs Terrain,Physics,Vehicle
param(
    [Parameter(Mandatory = $true)][string]$Test,
    [string]$Dirs = 'Terrain,Physics,Vehicle,Character',
    [int]$Parts = 1   # terrain only: run the suite as this many processes at once
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$core = Join-Path $root 'Source\TerraCore'
# Short output path: the project path is already long.
$out = Join-Path $env:TEMP "terra\$Test"
New-Item -ItemType Directory -Force $out | Out-Null

$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'Visual Studio Build Tools are not installed.' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'The MSVC x64 toolset is not installed.' }

$sources = @()
foreach ($d in (@('Soil') + ($Dirs -split ',') | ForEach-Object { $_.Trim() } | Select-Object -Unique)) {
    $dir = Join-Path $core $d.Trim()
    if (Test-Path $dir) { $sources += Get-ChildItem $dir -Filter *.cpp -Recurse | ForEach-Object { $_.FullName } }
}
$sources += Join-Path $root "Tests\test_$Test.cpp"

$rsp = Join-Path $out 'cl.rsp'
$lines = @('/nologo', '/std:c++17', '/O2', '/EHsc', '/W4', '/MP', '/fp:precise', '/arch:AVX2', '/utf-8',
    "/I`"$core`"", "/Fo`"$out\\`"", "/Fe`"$out\test.exe`"") + ($sources | ForEach-Object { "`"$_`"" })
[IO.File]::WriteAllLines($rsp, $lines)
$bat = Join-Path $out 'build.bat'
[IO.File]::WriteAllLines($bat, @('@echo off', "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul", "cl @`"$rsp`""))

& cmd /c $bat
if ($LASTEXITCODE -ne 0) { Write-Output 'BUILD FAILED'; exit 1 }
if ($Parts -gt 1) {
    $runs = 0..($Parts - 1) | ForEach-Object {
        $p = Start-Process "$out\test.exe" -ArgumentList $_, $Parts -RedirectStandardOutput "$out\part$_.txt" -WindowStyle Hidden -PassThru
        $null = $p.Handle   # keeps the exit code readable
        $p
    }
    $code = 0
    for ($i = 0; $i -lt $Parts; ++$i) {
        $runs[$i].WaitForExit()
        Get-Content "$out\part$i.txt"
        if ($runs[$i].ExitCode -ne 0) { $code = $runs[$i].ExitCode }
    }
}
else {
    & "$out\test.exe"
    $code = $LASTEXITCODE
}
Write-Output "test exit code: $code"
exit $code
