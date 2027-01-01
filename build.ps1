# Baut alles in eine einzige Datei: AladdinCore.exe (die Fix-DLL steckt darin).
# Braucht LLVM-MinGW (winget install MartinStorsjo.LLVM-MinGW.UCRT); der C#-Compiler gehoert zu Windows.
param([string]$Out = "$PSScriptRoot\bau", [string]$Define = "", [string]$Clang = "")
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path; $tmp = "$PSScriptRoot\bau"
New-Item -ItemType Directory -Force $tmp | Out-Null
if (-not $Clang) { $Clang = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\*LLVM-MinGW*\*\bin\i686-w64-mingw32-clang.exe" | Select-Object -First 1).FullName }
if (-not $Clang) { throw "LLVM-MinGW fehlt" }
Push-Location "$PSScriptRoot\fix"
& $Clang -shared -O2 -Wall -static -s -o "$tmp\aal.dll" fix.c aal.def -ladvapi32 -luser32 -lole32 -lgdi32 -lgdiplus
$bad = $LASTEXITCODE; Pop-Location
if ($bad) { throw "Fix-DLL: Build fehlgeschlagen" }

# Programmsymbol selbst zeichnen: Mondsichel ueber Duenen
Add-Type -AssemblyName System.Drawing
$sizes = 256, 64, 48, 32, 24, 16; $png = @()
foreach ($s in $sizes) {
    $b = New-Object Drawing.Bitmap $s, $s; $g = [Drawing.Graphics]::FromImage($b); $g.SmoothingMode = 'AntiAlias'; $k = $s / 256
    $all = New-Object Drawing.RectangleF 0, 0, $s, $s
    $round = New-Object Drawing.Drawing2D.GraphicsPath; $r = 112 * $k; $e = $s - $r - 1
    $round.AddArc(0, 0, $r, $r, 180, 90); $round.AddArc($e, 0, $r, $r, 270, 90); $round.AddArc($e, $e, $r, $r, 0, 90); $round.AddArc(0, $e, $r, $r, 90, 90); $round.CloseFigure()
    $sky = New-Object Drawing.Drawing2D.LinearGradientBrush $all, ([Drawing.Color]::FromArgb(36, 20, 78)), ([Drawing.Color]::FromArgb(214, 96, 84)), 90
    $g.FillPath($sky, $round)
    $moon = New-Object Drawing.Drawing2D.GraphicsPath; $moon.AddEllipse([single](92 * $k), [single](34 * $k), [single](116 * $k), [single](116 * $k))
    $cut = New-Object Drawing.Drawing2D.GraphicsPath; $cut.AddEllipse([single](66 * $k), [single](20 * $k), [single](112 * $k), [single](112 * $k))
    $g.SetClip($cut, 'Exclude'); $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 224, 138))), $moon)
    $g.SetClip($round)
    foreach ($d in @(@(176, 60, 210, 112, 46, 72), @(212, 170, 190, 62, 22, 52))) {
        $p = New-Object Drawing.Drawing2D.GraphicsPath
        $p.AddBezier([single]0, [single]($d[0] * $k), [single](90 * $k), [single](($d[0] - 52 + $d[1] / 6) * $k), [single](170 * $k), [single](($d[0] + 46) * $k), [single]$s, [single](($d[0] - 8) * $k))
        $p.AddLine([single]$s, [single]$s, [single]0, [single]$s); $p.CloseFigure()
        $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb($d[3], $d[4], $d[5]))), $p)
    }
    $m = New-Object IO.MemoryStream; $b.Save($m, 'Png'); $png += , $m.ToArray()
}
$w = New-Object IO.BinaryWriter ([IO.File]::Create("$tmp\app.ico")); $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count); $off = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) { $d = [byte]($sizes[$i] % 256); $w.Write($d); $w.Write($d); $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$png[$i].Length); $w.Write([uint32]$off); $off += $png[$i].Length }
foreach ($p in $png) { $w.Write([byte[]]$p) }; $w.Close()

$fw = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
$extra = @(); if ($Define) { $extra += "/define:$Define" }
& "$fw\csc.exe" /nologo /target:winexe /platform:anycpu /optimize+ /codepage:65001 /out:"$Out\AladdinCore.exe" /win32icon:"$tmp\app.ico" /res:"$tmp\aal.dll,aal.dll" $extra `
    /lib:"$fw\WPF" /r:PresentationFramework.dll /r:PresentationCore.dll /r:WindowsBase.dll /r:System.Xaml.dll /r:System.Web.Extensions.dll `
    /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll "$PSScriptRoot\launcher\Launcher.cs" "$PSScriptRoot\launcher\Window.cs" "$PSScriptRoot\launcher\Update.cs"
if ($LASTEXITCODE) { throw "Launcher: Build fehlgeschlagen" }
