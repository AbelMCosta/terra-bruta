# Serves the agents' 3D building on this computer only: http://localhost:8765/
# /status.js is computed per request from Painel/agents.json (state, set by the integrator) and from
# the files each agent really wrote. Read-only; serves nothing but these two addresses.
param([int]$Port = 8765)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$panel = Join-Path $root 'Painel'
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Get-StatusScript {
    $agents = [IO.File]::ReadAllText("$panel\agents.json", $utf8) | ConvertFrom-Json
    $now = Get-Date
    $out = foreach ($a in $agents) {
        $files = @($a.dirs | ForEach-Object { $p = Join-Path $root $_; if (Test-Path $p) { Get-ChildItem $p -File -Recurse } })
        $last = $files | Sort-Object LastWriteTime | Select-Object -Last 1
        $age = -1; $name = ''
        if ($last) { $age = [int]($now - $last.LastWriteTime).TotalSeconds; $name = $last.Name }
        [pscustomobject]@{ id = $a.id; state = $a.state; note = $a.note; files = $files.Count
            kb = [int](($files | Measure-Object Length -Sum).Sum / 1KB); last = $name; age = $age }
    }
    "window.terraStatus&&window.terraStatus('$($now.ToString('HH:mm:ss'))',$(ConvertTo-Json @($out) -Compress));"
}

$listener = New-Object System.Net.HttpListener
$listener.Prefixes.Add("http://localhost:$Port/")
$listener.Start()
Write-Output "Painel: http://localhost:$Port/"
while ($listener.IsListening) {
    $ctx = $listener.GetContext()
    try {
        $type = 'text/plain'; $body = ''
        switch ($ctx.Request.Url.AbsolutePath) {
            '/' { $type = 'text/html'; $body = [IO.File]::ReadAllText("$panel\index.html", $utf8) }
            '/status.js' { $type = 'text/javascript'; $body = Get-StatusScript }
            default { $ctx.Response.StatusCode = 404 }
        }
        $bytes = $utf8.GetBytes($body)
        $ctx.Response.ContentType = "$type; charset=utf-8"
        $ctx.Response.Headers.Add('Cache-Control', 'no-store')
        $ctx.Response.OutputStream.Write($bytes, 0, $bytes.Length)
    }
    catch { Write-Output "$(Get-Date -Format HH:mm:ss) $($_.Exception.Message)" }  # e.g. file mid-write
    finally { try { $ctx.Response.Close() } catch { } }
}
