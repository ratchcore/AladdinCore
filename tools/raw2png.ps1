<#
Macht aus den .raw-Dateien der Testbefehle "sprite" und "dump" ansehbare PNGs (BGRA, Groesse steht im Namen).
  tools\raw2png.ps1 test\Spiel\spr_1b_32x32.raw      auch mit Platzhalter: test\Spiel\spr_*.raw
Die Bilder stammen aus dem Spiel und gehoeren nicht ins Repo.
#>
param([Parameter(Mandatory)][string]$Datei, [int]$Zoom = 4)
Add-Type -AssemblyName System.Drawing
foreach ($f in Get-ChildItem $Datei) {
    if ($f.BaseName -notmatch '_(\d+)x(\d+)$') { continue }
    $w = [int]$matches[1]; $h = [int]$matches[2]; $px = [IO.File]::ReadAllBytes($f.FullName)
    $b = New-Object Drawing.Bitmap $w, $h; $l = $b.LockBits((New-Object Drawing.Rectangle 0, 0, $w, $h), 'WriteOnly', 'Format32bppArgb')
    [Runtime.InteropServices.Marshal]::Copy($px, 0, $l.Scan0, $w * $h * 4); $b.UnlockBits($l)
    $o = New-Object Drawing.Bitmap ($w * $Zoom), ($h * $Zoom); $g = [Drawing.Graphics]::FromImage($o); $g.Clear([Drawing.Color]::Gray)
    $g.InterpolationMode = 'NearestNeighbor'; $g.PixelOffsetMode = 'Half'; $g.DrawImage($b, 0, 0, $w * $Zoom, $h * $Zoom)
    $o.Save([IO.Path]::ChangeExtension($f.FullName, 'png')); "$($f.BaseName).png"
}
