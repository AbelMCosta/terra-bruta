# Collects every Portuguese text from the code and Data/game.json into Data/lang/pt.json, then checks the translations:
# missing or unknown keys, and placeholders ({0}, {1}) that differ. Run it after adding or changing any text.
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$root = Split-Path $PSScriptRoot -Parent
$utf8 = New-Object Text.UTF8Encoding($false)
$native = New-Object 'Collections.Generic.SortedDictionary[string,string]' ([StringComparer]::Ordinal)
$bad = 0
function Add-Text($Space, $Key, $Text, $Where) {
    $id = "$Space|$Key"
    if ($native.ContainsKey($id) -and $native[$id] -cne $Text) { "CONFLICT $id in ${Where}: two different texts"; $script:bad++ }
    $native[$id] = $Text
}
$lit = '"((?:[^"\\]|\\.)*)"'
foreach ($f in Get-ChildItem "$root\Source\TerraBruta" -Recurse -Include *.cpp, *.h) {
    $t = [IO.File]::ReadAllText($f.FullName)
    $ns = [regex]::Match($t, '#define LOCTEXT_NAMESPACE "([^"]+)"').Groups[1].Value
    foreach ($m in [regex]::Matches($t, "(?<!NS)LOCTEXT\(\s*$lit\s*,\s*$lit\s*\)")) { Add-Text $ns $m.Groups[1].Value $m.Groups[2].Value $f.Name }
    foreach ($m in [regex]::Matches($t, "NSLOCTEXT\(\s*$lit\s*,\s*$lit\s*,\s*$lit\s*\)")) { Add-Text $m.Groups[1].Value $m.Groups[2].Value $m.Groups[3].Value $f.Name }
    $all = [regex]::Matches($t, '\bLOCTEXT\(|NSLOCTEXT\(').Count
    $got = [regex]::Matches($t, "\bLOCTEXT\(\s*$lit\s*,\s*$lit\s*\)|NSLOCTEXT\(\s*$lit\s*,\s*$lit\s*,\s*$lit\s*\)").Count
    if ($all -ne $got) { "UNREADABLE text in $($f.Name): $got of $all collected"; $bad++ }
}
# Key names in the vehicle control list: the Portuguese text is its own key. Those with no word to translate are left out.
$keys = [IO.File]::ReadAllText("$root\Source\TerraBruta\Vehicles\TerraVehicleInput.cpp")
foreach ($m in [regex]::Matches($keys, "Add\(LOCTEXT\($lit, $lit\), TEXT\($lit\), TEXT\($lit\)\)")) {
    foreach ($k in $m.Groups[3].Value, $m.Groups[4].Value) { if ($k -cmatch '[a-z]{2}') { Add-Text 'TerraKeys' $k $k 'TerraVehicleInput.cpp' } }
}
$game = [IO.File]::ReadAllText("$root\Data\game.json") | ConvertFrom-Json
foreach ($i in $game.shop.PSObject.Properties) {
    Add-Text 'TerraItems' "$($i.Name).name" $i.Value.name 'game.json'
    Add-Text 'TerraItems' "$($i.Name).description" $i.Value.description 'game.json'
}

# Texts come from C++ literals, whose escapes (\" and \\) are also valid in JSON.
$sb = New-Object Text.StringBuilder
[void]$sb.Append("{`n  `"format`": 1,`n  `"language`": `"Portugu$([char]0xEA)s`",`n  `"texts`": {")
$space = $null
foreach ($e in $native.GetEnumerator()) {
    $s, $k = $e.Key.Split('|', 2)
    if ($s -cne $space) { if ($space) { [void]$sb.Append("`n    },") }; [void]$sb.Append("`n    `"$s`": {"); $space = $s } else { [void]$sb.Append(',') }
    [void]$sb.Append("`n      `"$k`": `"$($e.Value)`"")
}
[void]$sb.Append("`n    }`n  }`n}`n")
[IO.File]::WriteAllText("$root\Data\lang\pt.json", $sb.ToString(), $utf8)

function Get-Holes($s) { (([regex]::Matches($s, '\{\d\}') | ForEach-Object Value | Sort-Object -Unique) -join '') }
foreach ($code in 'en', 'fr', 'es') {
    $file = [IO.File]::ReadAllText("$root\Data\lang\$code.json") | ConvertFrom-Json
    $seen = @{}
    foreach ($s in $file.texts.PSObject.Properties) {
        foreach ($k in $s.Value.PSObject.Properties) {
            $id = "$($s.Name)|$($k.Name)"
            $seen[$id] = 1
            if (-not $native.ContainsKey($id)) { "$code UNKNOWN $id"; $bad++ }
            elseif ((Get-Holes $k.Value) -cne (Get-Holes $native[$id])) { "$code PLACEHOLDERS differ in $id"; $bad++ }
        }
    }
    foreach ($id in $native.Keys) { if (-not $seen.ContainsKey($id)) { "$code MISSING $id = $($native[$id])"; $bad++ } }
}
"$($native.Count) texts, $bad problems"
exit [int]($bad -gt 0)
