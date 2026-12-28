# One renderer at a time: several Unreal instances on one graphics card ruin each other's timings.
# Usage: . Tools\gpu_lock.ps1 ; $lock = Enter-Gpu ; try { run Unreal } finally { Exit-Gpu $lock }
function Enter-Gpu([int]$WaitSec = 1500) {
    $m = New-Object Threading.Mutex($false, 'Local\TerraBrutaGpu')
    try { $ok = $m.WaitOne($WaitSec * 1000) } catch [Threading.AbandonedMutexException] { $ok = $true } # previous owner was stopped
    if (-not $ok) { $m.Dispose(); throw "graphics card still busy after $WaitSec s" }
    $m
}
function Exit-Gpu($Lock) { $Lock.ReleaseMutex(); $Lock.Dispose() }