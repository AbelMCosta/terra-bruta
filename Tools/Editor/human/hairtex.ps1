# Hair card atlas: 4 clumps side by side, root at the top. R coverage, G per-strand shade, B root-to-tip.
param([string]$Out = "$PSScriptRoot\tex")
Add-Type -AssemblyName System.Drawing
$W = 1024; $H = 1024
$cov = New-Object System.Drawing.Bitmap $W, $H
$g = [System.Drawing.Graphics]::FromImage($cov)
$g.SmoothingMode = 'AntiAlias'
$g.Clear([System.Drawing.Color]::FromArgb(255, 0, 128, 0))
$r = New-Object Random 5
for ($c = 0; $c -lt 4; $c++) {
    $mid = $c * 256 + 128
    $count = 62 - $c * 8
    for ($s = 0; $s -lt $count; $s++) {
        $u = ($r.NextDouble() + $r.NextDouble() - 1)
        $x0 = $mid + $u * 112
        $x3 = $mid + $u * (50 + 50 * $r.NextDouble()) + ($r.NextDouble() - 0.5) * 30
        $len = $H * (0.62 + 0.38 * $r.NextDouble())
        $bend = ($r.NextDouble() - 0.5) * 34
        $shade = 80 + $r.Next(175)
        # tapering: three pieces, thinner and thinner
        $pts = @()
        for ($k = 0; $k -le 12; $k++) {
            $t = $k / 12.0
            $pts += New-Object System.Drawing.PointF (($x0 + ($x3 - $x0) * $t + [math]::Sin($t * 3.14159) * $bend), ($t * $len - 6))
        }
        for ($k = 0; $k -lt 12; $k++) {
            $width = 3.0 * (1 - 0.72 * [math]::Pow($k / 12.0, 2))
            $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 255, $shade, 0)), $width
            $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
            $g.DrawLine($pen, $pts[$k], $pts[$k + 1])
            $pen.Dispose()
        }
    }
}
$cov.Save("$Out\T_Hair_Card.png", [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $cov.Dispose()
