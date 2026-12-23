# Makes a Polish version of the Pizza Syndicate Mission CD from two copies you own:
# the Polish game (its texts, fonts, voices and names) and the German game with the Mission CD.
# It changes the German folder only and keeps the original files as *.german.
param(
    [string]$Polish,
    [string]$German,
    [switch]$Undo
)
$ErrorActionPreference = 'Stop'
$latin = [Text.Encoding]::GetEncoding(28591)      # one character = one byte
$cp1250 = [Text.Encoding]::GetEncoding(1250)
$zero = [string][char]0

function Read-Int([string]$s, [int]$at) {
    [BitConverter]::ToInt32($latin.GetBytes($s.Substring($at, 4)), 0)
}
function Write-Int([int]$v) { $latin.GetString([BitConverter]::GetBytes($v)) }
function To-Game([string]$s) { $latin.GetString($cp1250.GetBytes($s)) }

# A .res file: size of the index, number of files, "Software2000", then
# name, 0, size, offset for each file, then the contents.
function Read-Res([string]$path) {
    $b = [IO.File]::ReadAllBytes($path)
    $start = [BitConverter]::ToInt32($b, 0)
    $n = [BitConverter]::ToInt32($b, 4)
    if ($latin.GetString($b, 8, 12) -ne 'Software2000') { throw "Unknown file format: $path" }
    $files = New-Object Collections.ArrayList
    $p = 20
    for ($i = 0; $i -lt $n; $i++) {
        $q = [Array]::IndexOf($b, [byte]0, $p)
        $name = $latin.GetString($b, $p, $q - $p)
        $key = ($name -split 'pizza2\\', 2)[-1].ToLower()
        [void]$files.Add([pscustomobject]@{
            Name = $name; Key = $key; New = $null
            Size = [BitConverter]::ToInt32($b, $q + 1)
            At = $start + [BitConverter]::ToInt32($b, $q + 5)
        })
        $p = $q + 9
    }
    [pscustomobject]@{ Bytes = $b; Files = $files }
}
function Get-File($res, [string]$key) {
    foreach ($f in $res.Files) {
        if ($f.Key -eq $key) { return $latin.GetString($res.Bytes, $f.At, $f.Size) }
    }
    $null
}
function Write-Res($res, [string]$path) {
    $index = New-Object IO.MemoryStream
    $data = New-Object IO.MemoryStream
    foreach ($f in $res.Files) {
        if ($null -ne $f.New) { $b = $latin.GetBytes($f.New); $at = 0; $size = $b.Length }
        else { $b = $res.Bytes; $at = $f.At; $size = $f.Size }
        $h = $latin.GetBytes($f.Name + $zero + (Write-Int $size) + (Write-Int ([int]$data.Length)))
        $index.Write($h, 0, $h.Length)
        $data.Write($b, $at, $size)
    }
    $out = [IO.File]::Create($path)
    try {
        $h = $latin.GetBytes((Write-Int (20 + [int]$index.Length)) + (Write-Int $res.Files.Count) + 'Software2000')
        $out.Write($h, 0, $h.Length)
        $index.WriteTo($out)
        $data.WriteTo($out)
    } finally { $out.Close() }
}

# The Polish release moved a few sentences. German text number -> Polish number.
function Get-PolishIndex([int]$i) {
    if ($i -eq 111) { return 29 }
    if ($i -eq 112) { return 30 }
    if ($i -ge 29 -and $i -le 110) { return $i + 2 }
    if ($i -ge 737 -and $i -le 825) { return $i + 2 }
    if ($i -ge 826 -and $i -le 1485) { return $i + 3 }
    if ($i -eq 1486) { return 828 }
    if ($i -eq 1487) { return 1501 }
    if ($i -ge 1488 -and $i -le 1499) { return $i + 1 }
    if ($i -eq 1500) { return 737 }
    if ($i -eq 1501) { return 738 }
    $i
}

# language.ldf: number of texts, then the texts, each ending with 0
function Join-Texts([string]$polish, [int]$count, [hashtable]$new) {
    $pl = $polish.Substring(4).Split([char]0)
    $out = New-Object Collections.ArrayList
    $base = 0
    for ($i = 0; $i -lt $count; $i++) {
        if ($new.ContainsKey("$i")) {
            [void]$out.Add($new["$i"])
            if ($i -eq 1564) { $base++ }          # replaces a text, the others are extra
        } else { [void]$out.Add($pl[(Get-PolishIndex $base)]); $base++ }
    }
    if ($base -ne 1506) { throw "The texts do not add up ($base). Is this another version of the game?" }
    (Write-Int $count) + ($out -join $zero) + $zero
}

# The recipe menu of the Mission CD has two more buttons. Put them into the Polish menu.
function Add-Buttons([string]$base, [string]$german, [string]$mission, [string[]]$t) {
    $help = 'N\x0c.\w+\x01\x00\x01\x00\x00\x00.\x00\x00\x00'
    $rx = [Text.RegularExpressions.RegexOptions]::Singleline
    $mStart = $mission.IndexOf('N' + [char]15 + [char]17 + 'ICON_Rezept_Laden')
    $mEnd = $mission.IndexOf('N' + [char]15 + [char]18 + 'ICON_Slideranzeige')
    $bAt = $base.IndexOf('N' + [char]15 + [char]18 + 'ICON_Slideranzeige')
    if ($mStart -lt 0 -or $mEnd -lt 0 -or $bAt -lt 0) { throw 'The recipe menu looks different.' }
    $records = $mission.Substring($mStart, $mEnd - $mStart)
    # texts are addressed from the start of the help texts
    $first = [regex]::Match($records, $help, $rx)
    $from = Read-Int $records ($first.Index + $first.Length)
    $gm = [regex]::Matches($german, $help, $rx); $bm = [regex]::Matches($base, $help, $rx)
    $pos = -1
    for ($i = 0; $i -lt $gm.Count; $i++) {
        if ((Read-Int $german ($gm[$i].Index + $gm[$i].Length)) -eq $from) { $pos = Read-Int $base ($bm[$i].Index + $bm[$i].Length) }
    }
    if ($gm.Count -ne $bm.Count -or $pos -lt 0) { throw 'The recipe menu looks different.' }
    $a = $t[0] + $zero + $t[1] + $zero
    $a2 = $zero + $zero + $t[2] + $zero
    $b = $t[3] + $zero + $t[4] + $zero
    $b2 = $zero + $zero + $t[5] + $zero
    $texts = $a + $a2 + $b + $b2
    $o = @($pos, ($pos + $t[0].Length + 1), ($pos + $a.Length))
    $p2 = $pos + $a.Length + $a2.Length
    $o += @($p2, ($p2 + $t[3].Length + 1), ($p2 + $b.Length))
    $k = 0
    $sb = New-Object Text.StringBuilder $records
    foreach ($m in [regex]::Matches($records, $help, $rx)) {
        for ($j = 0; $j -lt 3; $j++) {
            [void]$sb.Remove($m.Index + $m.Length + 4 * $j, 4).Insert($m.Index + $m.Length + 4 * $j, (Write-Int $o[$k])); $k++
        }
    }
    $records = $sb.ToString()
    # later texts move back
    $sb = New-Object Text.StringBuilder $base
    foreach ($m in $bm) {
        for ($j = 0; $j -lt 4; $j++) {
            $at = $m.Index + $m.Length + 4 * $j
            $v = Read-Int $base $at
            if ($v -ge $pos) { [void]$sb.Remove($at, 4).Insert($at, (Write-Int ($v + $texts.Length))) }
            elseif ($v -lt 0) { break }
        }
    }
    # the counters in the header change by the same amount as in the German menu
    for ($at = 20; $at -lt 104; $at += 4) {
        $d = (Read-Int $mission $at) - (Read-Int $german $at)
        if ($d) { [void]$sb.Remove($at, 4).Insert($at, (Write-Int ((Read-Int $base $at) + $d))) }
    }
    # the last of the zeros between two records belongs to the next one
    [void]$sb.Insert($bAt - 1, $records.Substring(0, $records.Length - 1))
    # the help texts follow the header, the first block of texts and their own length
    $textAt = 108 + (Read-Int $base 100)
    [void]$sb.Remove($textAt - 4, 4).Insert($textAt - 4, (Write-Int ((Read-Int $base ($textAt - 4)) + $texts.Length)))
    [void]$sb.Insert($textAt + $pos, $texts)
    $sb.ToString()
}

function Read-Texts([string]$path) {
    $new = @{}
    foreach ($l in [IO.File]::ReadAllLines($path, [Text.Encoding]::UTF8)) {
        if ($l -match '^([^#|]+)\|(.*)$') { $new[$Matches[1]] = To-Game $Matches[2].Replace('\n', "`n") }
    }
    $new
}

function Find-Game([string]$folder, [string]$what, [string]$file) {
    while (-not $folder -or -not (Test-Path -LiteralPath (Join-Path $folder $file))) {
        if ($folder) { Write-Host "$file was not found in $folder" }
        $folder = (Read-Host "Folder of the $what").Trim('"', ' ')
    }
    $folder
}

function Main {
    $German = Find-Game $German 'German game with the Mission CD' 'Resource\mission.res'
    $names = 'Resource\language.res', 'Resource\mission.res', 'Resource\speech.res', 'name.txt'
    if ($Undo) {
        foreach ($n in $names) {
            $f = Join-Path $German $n
            if (Test-Path -LiteralPath "$f.german") { Move-Item -LiteralPath "$f.german" $f -Force }
        }
        Write-Host 'The German version is back.'
        return
    }
    $Polish = Find-Game $Polish 'Polish game' 'Resource\language.res'
    foreach ($n in $names) {                      # always start from the originals
        $f = Join-Path $German $n
        if ((Test-Path -LiteralPath $f) -and -not (Test-Path -LiteralPath "$f.german")) { Copy-Item -LiteralPath $f "$f.german" }
    }
    Write-Host 'Reading ...'
    $new = Read-Texts (Join-Path $PSScriptRoot 'texts.txt')
    $pl = Read-Res (Join-Path $Polish 'Resource\language.res')
    $de = Read-Res (Join-Path $German 'Resource\language.res.german')
    $mi = Read-Res (Join-Path $German 'Resource\mission.res.german')
    $plTexts = Get-File $pl 'language.ldf'
    if ((Read-Int $plTexts 0) -ne 1506 -or $plTexts.Substring(4).Split([char]0)[29] -ne 'Zniszcz tu wszystko!') {
        throw 'The first folder does not hold the Polish version 1.02.'
    }

    Write-Host 'Building ...'
    foreach ($f in $mi.Files) {
        $p = Get-File $pl $f.Key
        $g = Get-File $de $f.Key
        $code = ($f.Key -replace '\\citydata\.cif$|\.cof$', '' -split '\\')[-1]
        if ($f.Key -eq 'language.ldf') {
            $f.New = Join-Texts $plTexts (Read-Int (Get-File $mi $f.Key) 0) $new
        } elseif ($f.Key -like '*g_s018_1.rec') {
            $f.New = Add-Buttons $p $g (Get-File $mi $f.Key) (1..6 | ForEach-Object { $new["menu $_"] })
        } elseif ($f.Key -like 'world\*' -and ($null -ne $p -or $new.ContainsKey("name $code"))) {
            $s = New-Object Text.StringBuilder (Get-File $mi $f.Key)
            if ($null -ne $p) {                   # keep what the Mission CD changed
                for ($i = 0; $i -lt $s.Length; $i++) { if ($p[$i] -ne $g[$i]) { $s[$i] = $p[$i] } }
            } else {
                $t = $new["name $code"]
                for ($i = 0; $i -lt 26; $i++) { $s[$i] = if ($i -lt $t.Length) { $t[$i] } else { [char]0 } }
            }
            $f.New = $s.ToString()
        }
    }
    foreach ($f in $de.Files) {
        $p = Get-File $pl $f.Key
        if ($null -ne $p) { $f.New = $p }
    }
    Write-Res $de (Join-Path $German 'Resource\language.res')
    Write-Res $mi (Join-Path $German 'Resource\mission.res')
    Copy-Item -LiteralPath (Join-Path $Polish 'Resource\speech.res') (Join-Path $German 'Resource\speech.res') -Force
    $list = Join-Path $Polish 'name.txt'          # names of guests and staff
    if (Test-Path -LiteralPath $list) { Copy-Item -LiteralPath $list (Join-Path $German 'name.txt') -Force }
    Write-Host 'Done. Start Pizza_Mission.exe; it still needs the Mission CD in the drive.'
}

if ($MyInvocation.InvocationName -ne '.') { Main }
